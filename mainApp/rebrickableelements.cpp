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

#include "rebrickableelements.h"

#include <QColor>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStringList>

#include <functional>
#include <zlib.h>

#include "lpub.h"
#include "color.h"
#include "lpub_preferences.h"
#include "lc_application.h"
#include "lc_library.h"
#include "lc_file.h"
#include "pieceinf.h"

namespace
{
const int UPDATE_DAYS = 7;

const QStringList listNames = { "elements", "colors", "part_relationships" };

struct Element
{
    qint64 number = 0;
    bool hasDesign = false;
};

struct Lists
{
    QHash<QString, Element> elements;       // part number + ':' + Rebrickable color
    QHash<QString, QString> colorByName;    // simplified name, Rebrickable color
    QHash<QString, QColor>  colorValue;     // Rebrickable color, value
    QHash<QString, QSet<QString>> molds;    // part number, the same part from another mold

    bool isValid() const
    {
        return !elements.isEmpty() && !colorByName.isEmpty() && !molds.isEmpty();
    }
};

Lists lists;
bool listsLoaded = false;
bool updateStarted = false;

QString suppliedFile(const QString &name)
{
    return QString("%1/extras/rebrickable-%2.csv.gz").arg(Preferences::lpubDataPath, name);
}

QString downloadedFile(const QString &name)
{
    return QString("%1/rebrickable/%2.csv.gz").arg(Preferences::lpubDataPath, name);
}

QByteArray gunzip(const QByteArray &data)
{
    z_stream stream = {};
    if (inflateInit2(&stream, 16 + MAX_WBITS) != Z_OK)
        return QByteArray();

    QByteArray result;
    QByteArray buffer(1 << 18, Qt::Uninitialized);
    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(data.constData()));
    stream.avail_in = uInt(data.size());
    int rc = Z_OK;
    while (rc == Z_OK) {
        stream.next_out = reinterpret_cast<Bytef *>(buffer.data());
        stream.avail_out = uInt(buffer.size());
        rc = inflate(&stream, Z_NO_FLUSH);
        if (rc == Z_OK || rc == Z_STREAM_END)
            result.append(buffer.constData(), buffer.size() - int(stream.avail_out));
    }
    inflateEnd(&stream);
    return rc == Z_STREAM_END ? result : QByteArray();
}

QStringList splitCsv(const QString &line)
{
    if (!line.contains('"'))
        return line.split(',');

    QStringList fields;
    QString field;
    bool quoted = false;
    for (int i = 0; i < line.size(); i++) {
        const QChar c = line.at(i);
        if (c == '"') {
            if (quoted && i + 1 < line.size() && line.at(i + 1) == '"') {
                field += c;
                i++;
            } else {
                quoted = !quoted;
            }
        } else if (c == ',' && !quoted) {
            fields << field;
            field.clear();
        } else {
            field += c;
        }
    }
    return fields << field;
}

// Calls row for every line, with the values of the given columns. False if the list is not usable.
bool readCsv(const QByteArray &zipped, const QStringList &columns, const std::function<void(const QStringList &)> &row)
{
    const QList<QByteArray> lines = gunzip(zipped).split('\n');
    if (lines.size() < 2)
        return false;

    const QStringList header = splitCsv(QString::fromUtf8(lines.first()).trimmed());
    QList<int> indexes;
    int last = 0;
    for (const QString &column : columns) {
        const int index = int(header.indexOf(column));
        if (index < 0)
            return false;
        indexes << index;
        last = qMax(last, index);
    }

    for (int i = 1; i < lines.size(); i++) {
        const QStringList fields = splitCsv(QString::fromUtf8(lines.at(i)).trimmed());
        if (fields.size() <= last)
            continue;
        QStringList values;
        for (int index : indexes)
            values << fields.at(index);
        row(values);
    }
    return true;
}

QString simplifiedColorName(QString name)
{
    static const QRegularExpression otherRx("[^a-z0-9]");
    return name.toLower().replace("gray", "grey").remove(otherRx);
}

Lists parseLists(const QHash<QString, QByteArray> &files)
{
    Lists result;

    bool ok = readCsv(files.value("elements"), { "element_id", "part_num", "color_id", "design_id" },
                      [&result](const QStringList &v) {
        Element element;
        element.number = v.at(0).toLongLong();
        element.hasDesign = !v.at(3).isEmpty();
        if (!element.number)
            return;
        // The newest number, preferably one with a design number
        Element &known = result.elements[v.at(1).toLower() + ':' + v.at(2)];
        if (!known.number ||
            (element.hasDesign != known.hasDesign ? element.hasDesign : element.number > known.number))
            known = element;
    });

    ok &= readCsv(files.value("colors"), { "id", "name", "rgb" }, [&result](const QStringList &v) {
        if (v.at(0).toInt() < 0)
            return;
        result.colorByName.insert(simplifiedColorName(v.at(1)), v.at(0));
        result.colorValue.insert(v.at(0), QColor('#' + v.at(2)));
    });

    ok &= readCsv(files.value("part_relationships"), { "rel_type", "child_part_num", "parent_part_num" },
                  [&result](const QStringList &v) {
        // M = other mold, A = alternate
        if (v.at(0) == "M" || v.at(0) == "A") {
            result.molds[v.at(1).toLower()].insert(v.at(2).toLower());
            result.molds[v.at(2).toLower()].insert(v.at(1).toLower());
        }
    });

    return ok ? result : Lists();
}

Lists readLists(QString (*fileName)(const QString &))
{
    QHash<QString, QByteArray> files;
    for (const QString &name : listNames) {
        QFile file(fileName(name));
        if (!file.open(QIODevice::ReadOnly))
            return Lists();
        files.insert(name, file.readAll());
    }
    return parseLists(files);
}

void loadLists()
{
    if (listsLoaded)
        return;
    listsLoaded = true;

    lists = readLists(downloadedFile);
    if (!lists.isValid())
        lists = readLists(suppliedFile);
    if (!lists.isValid())
        emit gui->messageSig(LOG_WARNING, QObject::tr("The Rebrickable lists were not found. "
                                                      "The bill of materials has no LEGO element numbers."));
}

void downloadNext(QNetworkAccessManager *manager, QHash<QString, QByteArray> files)
{
    const QString name = listNames.at(int(files.size()));
    QNetworkRequest request(QUrl(QString("https://cdn.rebrickable.com/media/downloads/%1.csv.gz").arg(name)));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    // Without this Qt unpacks a reply that is sent with Content-Encoding: gzip
    request.setRawHeader("Accept-Encoding", "identity");

    QNetworkReply *reply = manager->get(request);
    QObject::connect(reply, &QNetworkReply::finished, manager, [manager, reply, name, files]() mutable {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            emit gui->messageSig(LOG_INFO, QObject::tr("The Rebrickable lists were not updated: %1").arg(reply->errorString()));
            manager->deleteLater();
            return;
        }
        files.insert(name, reply->readAll());
        if (files.size() < listNames.size()) {
            downloadNext(manager, files);
            return;
        }
        manager->deleteLater();

        // Replace the lists only by a complete and readable set
        if (!parseLists(files).isValid()) {
            emit gui->messageSig(LOG_INFO, QObject::tr("The Rebrickable lists were not updated: the download is not usable."));
            return;
        }
        QDir().mkpath(QFileInfo(downloadedFile(name)).absolutePath());
        for (const QString &listName : listNames) {
            QSaveFile file(downloadedFile(listName));
            if (!file.open(QIODevice::WriteOnly) || file.write(files.value(listName)) < 0 || !file.commit()) {
                emit gui->messageSig(LOG_INFO, QObject::tr("The Rebrickable lists were not updated: %1").arg(file.errorString()));
                return;
            }
        }
        listsLoaded = false; // used from the next time that a bill of materials is drawn
        emit gui->messageSig(LOG_INFO, QObject::tr("The Rebrickable lists with LEGO element numbers were updated."));
    });
}

void updateLists()
{
    if (updateStarted || !Preferences::modeGUI)
        return;
    updateStarted = true;

    const QFileInfo info(downloadedFile(listNames.last()));
    if (info.exists() && info.lastModified().daysTo(QDateTime::currentDateTime()) < UPDATE_DAYS)
        return;

    downloadNext(new QNetworkAccessManager(gui), QHash<QString, QByteArray>());
}

// The Rebrickable color for an LDraw color code, or empty if it is not certain
QString rebrickableColor(const QString &colorCode)
{
    static const QSet<QString> uncertain = { "87", "125" };
    static const QHash<QString, QString> exceptions = {
        { "39",  "43"   }, { "44",  "236"  }, { "89",  "89"   }, { "112", "112"  },
        { "123", "1068" }, { "147", "178"  }, { "176", "1083" }, { "178", "1084" },
        { "180", "1066" }, { "184", "1069" }, { "185", "1070" }, { "186", "1071" },
        { "231", "1004" }, { "316", "1103" }, { "368", "1062" }, { "371", "1089" }
    };

    if (uncertain.contains(colorCode))
        return QString();
    if (exceptions.contains(colorCode))
        return exceptions.value(colorCode);

    // Rebrickable has no separate rubber colors: Rubber_Black is Black
    QString name = LDrawColor::name(colorCode);
    if (name.startsWith("Rubber_", Qt::CaseInsensitive))
        name = name.mid(7);
    const QString byName = lists.colorByName.value(simplifiedColorName(name));
    if (!byName.isEmpty())
        return byName;

    // The same number, if the color looks the same
    const QColor value = lists.colorValue.value(colorCode);
    const QColor color = LDrawColor::color(colorCode);
    if (value.isValid() && color.isValid() &&
        qAbs(value.red()   - color.red())   <= 24 &&
        qAbs(value.green() - color.green()) <= 24 &&
        qAbs(value.blue()  - color.blue())  <= 24)
        return colorCode;

    return QString();
}

// Part numbers to look for: "Rebrickable x" in the keywords of the LDraw file, the LDraw number,
// the number it moved to or is an alias of
QStringList partNumbers(const QString &type)
{
    static const QRegularExpression keywordRx("\\bRebrickable\\s+([\\w.-]+)", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression movedRx("^0\\s+(?:~Moved to|//\\s*Alias of)\\s+(\\S+)", QRegularExpression::CaseInsensitiveOption);

    QStringList numbers;
    QString moved;
    lcPiecesLibrary *library = lcGetPiecesLibrary();
    if (library && library->FindPiece(type.toUpper().toLatin1().constData(), nullptr, false, false)) {
        library->GetPieceFile(type.toUpper().toLatin1().constData(), [&](lcFile &file) {
            file.Seek(0, SEEK_SET);
            char line[1024];
            for (int i = 0; i < 100 && file.ReadLine(line, sizeof(line)); i++) {
                const QString text = QString::fromUtf8(line).trimmed();
                if (!text.isEmpty() && !text.startsWith('0'))
                    break; // end of the header
                if (text.contains(QLatin1String("!KEYWORDS"))) {
                    QRegularExpressionMatchIterator it = keywordRx.globalMatch(text);
                    while (it.hasNext())
                        numbers << it.next().captured(1).toLower();
                }
                const QRegularExpressionMatch match = movedRx.match(text);
                if (match.hasMatch())
                    moved = QFileInfo(match.captured(1)).completeBaseName().toLower();
            }
        });
    }
    numbers << QFileInfo(type).completeBaseName().toLower();
    if (!moved.isEmpty())
        numbers << moved;
    return numbers;
}
} // namespace

QString RebrickableElements::element(const QString &type, const QString &colorCode)
{
    loadLists();
    updateLists();

    const QString color = rebrickableColor(colorCode);
    if (color.isEmpty())
        return QString();

    const QStringList numbers = partNumbers(type);
    for (const QString &number : numbers) {
        const Element element = lists.elements.value(number + ':' + color);
        if (element.number)
            return QString::number(element.number);
    }
    for (const QString &number : numbers) {
        QStringList molds = lists.molds.value(number).values();
        molds.sort();
        for (const QString &mold : molds) {
            const Element element = lists.elements.value(mold + ':' + color);
            if (element.number)
                return QString::number(element.number);
        }
    }
    return QString();
}
