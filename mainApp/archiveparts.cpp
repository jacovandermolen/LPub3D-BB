/****************************************************************************
**
** Copyright (C) 2015 - 2025 Trevor SANDY. All rights reserved.
**
** This file may be used under the terms of the
** GNU General Public Liceense (GPL) version 3.0
** which accompanies this distribution, and is
** available at http://www.gnu.org/licenses/gpl.html
**
** This file is provided AS IS with NO WARRANTY OF ANY KIND, INCLUDING THE
** WARRANTY OF DESIGN, MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE.
**
****************************************************************************/

#include <quazip.h>
#include <quazipfile.h>
#include <quazipfileinfo.h>
#include <zlib.h>
#include <QsLog.h>

#include "archiveparts.h"
#include "lpub_preferences.h"
#include "lpub.h"

ArchiveParts::ArchiveParts(QObject *parent) : QObject(parent)
{
}

/*
 * Path of a part file in the archive. The library only finds a part directly in 'parts',
 * a subpart in 'parts/s' and a primitive in 'p', so a 'parts' or 'p' folder somewhere
 * above the search directory (e.g. D:/Lego/Parts/Custom) must not end up in the path.
 */
QString ArchiveParts::ArchivePath(const QString &searchDir, const QString &filePath)
{
  const QFileInfo fileInfo(filePath);
  const QStringList dirs = QDir::fromNativeSeparators(fileInfo.absolutePath()).split('/', SkipEmptyParts);
  const int searchDirIndex = QDir::fromNativeSeparators(QDir(searchDir).absolutePath()).split('/', SkipEmptyParts).size() - 1;
  const QString fileName = fileInfo.fileName();

  for (int i = dirs.size() - 1; i >= 0; i--) {
      const QString root = dirs.at(i).toLower();
      const bool isParts = root == QLatin1String("parts");
      if (!isParts && root != QLatin1String("p"))
          continue;
      const QString subDir = QStringList(dirs.mid(i + 1)).join('/');
      const QString subDirLower = subDir.toLower();
      const bool isLibraryDir = isParts ? subDir.isEmpty() ||
                                          subDirLower == QLatin1String("s") ||
                                          subDirLower == QLatin1String("textures") ||
                                          subDirLower.startsWith(QLatin1String("textures/"))
                                        : subDir.isEmpty() ||
                                          subDirLower == QLatin1String("8") ||
                                          subDirLower == QLatin1String("48");
      if (isLibraryDir || i >= searchDirIndex)
          return subDir.isEmpty() ? QString("%1/%2").arg(root, fileName)
                                  : QString("%1/%2/%3").arg(root, subDir, fileName);
  }

  if (fileInfo.suffix().toLower() == QLatin1String("png"))
      return QString("parts/textures/%1").arg(fileName);

  const QString dirName = dirs.isEmpty() ? QString() : dirs.last().toLower();
  if (dirName == QLatin1String("s"))
      return QString("parts/s/%1").arg(fileName);
  if (dirName == QLatin1String("8") || dirName == QLatin1String("48"))
      return QString("p/%1/%2").arg(dirName, fileName);

  return QString("parts/%1").arg(fileName);
}

/*
 * Insert custom parts and static coloured fade parts into unofficial ldraw library
 *
 */
bool ArchiveParts::Archive(
        const QString &zipArchive,
        const QDir &dir,
        QString &result,
        int &resultSeverity,
        const QString &comment,
        bool overwriteCustomPart,
        QSet<QString> *processedPaths)
{
  resultSeverity = 1; // Error

  // Check if part directory exist
  if (!dir.exists()) {
      result = tr("Archive directory does not exist: %1").arg(dir.absolutePath());
      resultSeverity = 2; // Warning - LDraw/MODELS is a default search directory, also when it does not exist
      return false;
  }

  // We get the list of part directory files and folders recursively
  QStringList dirFileList;
  RecurseAddDir(dir, dirFileList);

  // Check if file list is empty
  if (dirFileList.isEmpty()) {
      result = tr("Directory is empty and will be ignored: %1").arg(dir.absolutePath());
      resultSeverity = 2; // Warning
      return false;
  }

  // Confirm archive exist or create new instance
  QFileInfo zipFileInfo(zipArchive);

  if (!zipFileInfo.exists()) {
      if (Preferences::usingDefaultLibrary) {
          if (!QFile::copy(QString("%1/%2").arg(Preferences::dataLocation, zipFileInfo.fileName()),zipFileInfo.absoluteFilePath())) {
              emit gui->messageSig(LOG_NOTICE, tr("Archive %1 not found and could not copy new instance.").arg(zipFileInfo.fileName()));
          } else {
              emit gui->messageSig(LOG_INFO, tr("Archive %1 not found. New instance will be created.").arg(zipFileInfo.fileName()));
          }
          zipFileInfo.refresh();
      } else {
          emit gui->messageSig(LOG_INFO, tr("Archive %1 not found. New instance created.").arg(zipFileInfo.fileName()));
      }
  }

  // Current archive content by lower case path. The last one counts when a part is in the
  // archive more than once, this is also the one the library uses.
  QHash<QString, QuaZipFileInfo64> archivedFiles;
  if (zipFileInfo.exists()) {
      QElapsedTimer t; t.start();
      if (!GetArchiveContent(zipArchive, archivedFiles, result))
          return false;
      emit gui->messageSig(LOG_DEBUG, tr("Get Existing Archive File List %1").arg(Gui::elapsedTime(t.elapsed())));
  }

  // Collect the parts that are not in the archive or are changed since they were archived
  struct NewPart { QString filePath, archivePath; bool replace; };
  QList<NewPart> newParts;

  Q_FOREACH (QString const &filePath, dirFileList) {
      const QFileInfo fileInfo(filePath);
      const QString archivePath = ArchivePath(dir.absolutePath(), filePath);
      const QString key = archivePath.toLower();

      // A part in more than one search directory: the first directory counts
      if (processedPaths) {
          if (processedPaths->contains(key))
              continue;
          processedPaths->insert(key);
      }

      bool replace = false;
      const QHash<QString, QuaZipFileInfo64>::const_iterator archived = archivedFiles.constFind(key);
      if (archived != archivedFiles.constEnd()) {
          const bool generatedPart = key.endsWith(QString("%1.dat").arg(QLatin1String(FADE_SFX)),Qt::CaseInsensitive) ||
                                     key.endsWith(QString("%1.dat").arg(QLatin1String(HIGHLIGHT_SFX)),Qt::CaseInsensitive);
          // zip time stamps have a resolution of 2 seconds
          const bool newer = fileInfo.lastModified() > archived->dateTime.addSecs(2);
          if (!newer && !(overwriteCustomPart && generatedPart))
              continue;
          if (SameContent(filePath, archived.value()))
              continue;
          replace = true;
      }
      newParts.append({filePath, archivePath, replace});
  }

  if (newParts.isEmpty()) {
      result = QString::number(0);
      return true;
  }

  // Add the parts
  QuaZip zip(zipArchive);
  zip.setFileNameCodec("IBM866");

  if (!zip.open(zipFileInfo.exists() ? QuaZip::mdAdd : QuaZip::mdCreate)) {
      result = tr("Could not open archive to add content. Return code %1.<br>"
                  "Archive file %2 may be open in another program or may be read only.")
                  .arg(zip.getZipError()).arg(zipFileInfo.absoluteFilePath());
      return false;
  }

  QuaZipFile outFile(&zip);
  int archivedPartCount = 0;

  for (const NewPart &part : newParts) {
      QFile inFile(part.filePath);
      if (!inFile.open(QIODevice::ReadOnly)) {
          // One unreadable file must not keep the other parts out of the archive
          emit gui->messageSig(LOG_WARNING, tr("Could not read part file %1: %2").arg(part.filePath, inFile.errorString()));
          continue;
      }
      const QByteArray content = inFile.readAll();
      inFile.close();

      emit gui->messageSig(LOG_INFO, QString("%1 part #%2 %3 to %4...")
                                             .arg(part.replace ? "Updating" : "Archiving").arg(archivedPartCount + 1)
                                             .arg(QFileInfo(part.filePath).fileName(), part.archivePath));

      if (!outFile.open(QIODevice::WriteOnly, QuaZipNewInfo(part.archivePath, part.filePath))) {
          result = tr("outFile open error. Return code %1.").arg(outFile.getZipError());
          return false;
      }

      if (outFile.write(content) != content.size() || outFile.getZipError() != UNZ_OK) {
          result = tr("outFile error. Return code %1.").arg(outFile.getZipError());
          return false;
      }

      outFile.close();

      if (outFile.getZipError() != UNZ_OK) {
          result = tr("outFile close error. Return code %1.").arg(outFile.getZipError());
          return false;
      }

      archivedPartCount++;
  }

  if (!comment.isEmpty())
    zip.setComment(comment);

  zip.close();

  if (zip.getZipError() != 0) {
      result = tr("Archive error. Return code %1.").arg(zip.getZipError());
      return false;
  }

  result = QString::number(archivedPartCount);
  return true;
}

/* Get the files in the archive by lower case path */
bool ArchiveParts::GetArchiveContent(
    const QString &zipArchive,
    QHash<QString, QuaZipFileInfo64> &content,
    QString &result)
{
  QuaZip zip(zipArchive);
  zip.setFileNameCodec("IBM866");

  if (!zip.open(QuaZip::mdUnzip)) {
      result = tr("Could not open archive to read its content. Return code %1.<br>"
                  "Archive file %2 may be open in another program.")
                  .arg(zip.getZipError()).arg(QFileInfo(zipArchive).absoluteFilePath());
      return false;
  }

  const QList<QuaZipFileInfo64> fileInfoList = zip.getFileInfoList64();
  content.reserve(fileInfoList.size());
  for (const QuaZipFileInfo64 &fileInfo : fileInfoList)
      content.insert(QString(fileInfo.name).replace('\\', '/').toLower(), fileInfo);

  zip.close();
  return true;
}

/* Check if the file on disk is the same as the one in the archive */
bool ArchiveParts::SameContent(const QString &filePath, const QuaZipFileInfo64 &archived)
{
  QFile file(filePath);
  if (quint64(file.size()) != archived.uncompressedSize)
      return false;
  if (!file.open(QIODevice::ReadOnly))
      return true; // unreadable: keep the one in the archive
  const QByteArray content = file.readAll();
  return quint32(crc32(crc32(0L, Z_NULL, 0), reinterpret_cast<const Bytef *>(content.constData()), uInt(content.size()))) == archived.crc;
}

/* Recursively searches for all files on the disk \ a, and adds to the list of \ b */
void ArchiveParts::RecurseAddDir(const QDir &dir, QStringList &list) {

  QStringList filters = QStringList() << "*";
  QStringList entryList = dir.entryList(filters, QDir::NoDotAndDotDot | QDir::Dirs | QDir::Files);
  QStringList excludedPaths = QStringList()
                              << QLatin1String("unofficial/parts")
                              << QLatin1String("unofficial/p")
                              << QLatin1String("parts")
                              << QLatin1String("p");

  Q_FOREACH (QString const &file, entryList) {
    QString filePath = QDir::toNativeSeparators(QString("%1/%2").arg(dir.absolutePath(), file));
    bool isExcludedPath = false;
    Q_FOREACH (QString const &excludedPath, excludedPaths) {
      QString excludedDir = QDir::toNativeSeparators(QString("%1/%2/").arg(Preferences::ldrawLibPath, excludedPath));
      if ((isExcludedPath = (filePath.indexOf(excludedDir,0,Qt::CaseInsensitive)) != -1)) {
        break;
      }
    }
    if (isExcludedPath) {
      emit gui->messageSig(LOG_NOTICE, tr("Specified path [%1] is excluded from archive.").arg(filePath));
      return;
    }

    QFileInfo finfo(filePath);
    if (finfo.isSymLink()) {
      emit gui->messageSig(LOG_NOTICE, tr("Encountered a symbolic link: %1").arg(finfo.absoluteFilePath()));
      continue;
    }

    if (finfo.isDir()) {
      //emit gui->messageSig(LOG_INFO, "FILE INFO DIR PATH: " << finfo.fileName());
      QDir subDir(finfo.filePath());
      RecurseAddDir(subDir, list);
    } else if (finfo.suffix().toLower() == "dat" ||
               finfo.suffix().toLower() == "ldr" ||
               finfo.suffix().toLower() == "png") {
      list << finfo.filePath();
    }
  }
}

int ArchiveParts::ProcessedParts(const QString &dir)
{
    QStringList processedParts;
    ArchiveParts::RecurseAddDir(dir, processedParts);
    return processedParts.count();
}
