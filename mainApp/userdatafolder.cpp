/****************************************************************************
**
** Copyright (C) 2026 LPub3D-BB contributors.
**
** This file may be used under the terms of the GNU General Public
** License version 3.0 as published by the Free Software Foundation
** and appearing in the file LICENSE.GPL included in the packaging of
** this file.
**
** This file is provided AS IS with NO WARRANTY OF ANY KIND, INCLUDING THE
** WARRANTY OF DESIGN, MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE.
**
****************************************************************************/

#include "userdatafolder.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStringList>

namespace
{
// Earlier versions of supplied files, from before their checksum was stored
const char * const earlierSupplied[] = {
    "27dc8550b737528d7c2e5f32340a502e479d6d35", // pli.mpd
    "c211af991de50448acc636a379aa30f793af5a70", // LPub3D_Npp_UDL.xml
    "cde462cedd29b5c76959e27c52f3d58f51456244", // LPub3D_Npp_UDL.xml
    "2b44ab52844dbab1d5c8f3e6e2eca3ad40a1d7c7", // LPub3D_Npp_UDL.xml
};

// Checksum of a file, the same for Windows and Unix line endings
QString checksum(const QString &fileName)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly))
        return QString();
    const QByteArray content = file.readAll().replace("\r\n", "\n");
    return QString::fromLatin1(QCryptographicHash::hash(content, QCryptographicHash::Sha1).toHex());
}

bool isEarlierSupplied(const QString &sum)
{
    for (const char *earlier : earlierSupplied)
        if (sum == QLatin1String(earlier))
            return true;
    return false;
}

// Copy by way of a temporary name, so an interrupted copy leaves no half file
bool copyFile(const QString &from, const QString &to)
{
    const QString part = to + QLatin1String(".part");
    QDir().mkpath(QFileInfo(to).absolutePath());
    QFile::remove(part);
    if (!QFile::copy(from, part))
        return false;
    // a file from a zip or a read only folder can be read only
    QFile::setPermissions(part, QFile::permissions(part) | QFile::WriteOwner | QFile::WriteUser);
    if (QFile::exists(to) && !QFile::remove(to)) {
        QFile::remove(part);
        return false;
    }
    return QFile::rename(part, to);
}

void copyMissingFiles(const QString &from, const QString &to)
{
    const QDir source(from);
    QDirIterator it(from, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString file = it.next();
        const QString target = to + QLatin1Char('/') + source.relativeFilePath(file);
        if (!QFile::exists(target))
            copyFile(file, target);
    }
}

// The same path in the new folder, when the file or folder is there
QString movedPath(const QString &value, const QString &from, const QString &to)
{
    const QString path = QDir::fromNativeSeparators(value);
    if (!path.startsWith(from + QLatin1Char('/'), Qt::CaseInsensitive))
        return value;
    const QString moved = to + path.mid(from.size());
    return QFileInfo::exists(moved) ? QDir::toNativeSeparators(moved) : value;
}

void takeOver(const QString &oldPath, const QString &programPath, const QString &dataPath)
{
    // Parameter files: those that differ from the supplied ones are the user's
    const QDir extras(oldPath + QLatin1String("/extras"));
    const QStringList names = extras.entryList(QDir::Files | QDir::Hidden);
    for (const QString &name : names) {
        const QString target = QString("%1/extras/%2").arg(dataPath, name);
        const QString sum = checksum(extras.filePath(name));
        if (!QFile::exists(target) && !isEarlierSupplied(sum) &&
            sum != checksum(QString("%1/extras/%2").arg(programPath, name)))
            copyFile(extras.filePath(name), target);
    }

    // Parts archives and custom parts. An extracted LDraw library stays where
    // it is: it is large, and the settings refer to it.
    QStringList folders = QDir(oldPath).entryList(QStringList() << "*custom", QDir::Dirs | QDir::NoDotAndDotDot);
    folders << QLatin1String("libraries");
    for (const QString &folder : folders)
        copyMissingFiles(oldPath + QLatin1Char('/') + folder, dataPath + QLatin1Char('/') + folder);

    // The settings can refer to supplied parameter files, so these must be there
    UserDataFolder::updateExtras(programPath, dataPath);

    // Settings last: from then on nothing is taken over any more
    const QString target = dataPath + QLatin1Char('/') + UserDataFolder::settingsFile();
    const QString prepared = target + QLatin1String(".new");
    if (!copyFile(oldPath + QLatin1Char('/') + UserDataFolder::settingsFile(), prepared))
        return;
    {
        QSettings settings(prepared, QSettings::IniFormat);
        const QStringList keys = settings.allKeys();
        for (const QString &key : keys) {
            const QVariant value = settings.value(key);
            if (value.userType() != QMetaType::QString && value.userType() != QMetaType::QStringList)
                continue;
            const QStringList before = value.toStringList();
            QStringList after;
            for (const QString &item : before)
                after << movedPath(item, oldPath, dataPath);
            if (after == before)
                continue;
            if (value.userType() == QMetaType::QString)
                settings.setValue(key, after.first());
            else
                settings.setValue(key, after);
        }
    }
    QFile::rename(prepared, target);
}

// The folder with the settings of the version that was used before
QString previousFolder(const QString &programPath, const QString &dataPath)
{
    const QString settingsFile = QLatin1Char('/') + UserDataFolder::settingsFile();
    if (QFile::exists(programPath + settingsFile)) {
        // settings that were copied from another version use the data of that version
        const QSettings settings(programPath + settingsFile, QSettings::IniFormat);
        const QString used = QDir::cleanPath(QDir::fromNativeSeparators(
                                 settings.value("Settings/LPub3DDataPath").toString()));
        if (QDir::isAbsolutePath(used) && QFile::exists(used + settingsFile))
            return used;
        return programPath;
    }

    QString found;
    QDateTime newest;
    const QDir parent(QFileInfo(programPath).absolutePath());
    const QFileInfoList folders = parent.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo &folder : folders) {
        const QFileInfo settings(folder.absoluteFilePath() + settingsFile);
        if (settings.exists() && (found.isEmpty() || settings.lastModified() > newest)) {
            found = folder.absoluteFilePath();
            newest = settings.lastModified();
        }
    }
    if (!found.isEmpty())
        return found;

    // The default for a program in Program Files
    const QString programFilesData = dataPath + QLatin1Char('/') + QCoreApplication::applicationName();
    return QFile::exists(programFilesData + settingsFile) ? programFilesData : QString();
}
} // namespace

QString UserDataFolder::settingsFile()
{
    // where QSettings puts the file below the path that is set for IniFormat
    return QString("config/%1/%2.ini").arg(QCoreApplication::organizationName(),
                                           QCoreApplication::applicationName());
}

QString UserDataFolder::prepare(const QString &programPath, const QString &dataPath)
{
    const QString program = QDir::cleanPath(QDir::fromNativeSeparators(programPath));
    const QString data = QDir::cleanPath(QDir::fromNativeSeparators(dataPath));
    QDir().mkpath(data + QLatin1String("/config"));

    QString previous;
    if (!QFile::exists(data + QLatin1Char('/') + settingsFile())) {
        previous = previousFolder(program, data);
        if (!previous.isEmpty())
            takeOver(previous, program, data);
    }
    updateExtras(program, data);
    return previous;
}

void UserDataFolder::updateExtras(const QString &programPath, const QString &dataPath)
{
    // The checksum of each supplied file when it was copied tells later
    // whether the user has changed the copy
    QSettings supplied(dataPath + QLatin1String("/config/suppliedExtras.ini"), QSettings::IniFormat);

    const QDir source(programPath + QLatin1String("/extras"));
    const QStringList names = source.entryList(QDir::Files);
    for (const QString &name : names) {
        const QString target = QString("%1/extras/%2").arg(dataPath, name);
        const QString newSum = checksum(source.filePath(name));
        if (QFile::exists(target)) {
            const QString sum = checksum(target);
            if (sum != newSum) {
                if (sum != supplied.value(name).toString() && !isEarlierSupplied(sum))
                    continue; // changed by the user
                if (!copyFile(source.filePath(name), target))
                    continue;
            }
        } else if (!copyFile(source.filePath(name), target)) {
            continue;
        }
        if (supplied.value(name).toString() != newSum)
            supplied.setValue(name, newSum);
    }
}
