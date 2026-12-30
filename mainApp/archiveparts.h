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

#ifndef ARCHIVEPARTS_H
#define ARCHIVEPARTS_H

#include <QObject>
#include <QHash>
#include <QSet>

class QDir;
struct QuaZipFileInfo64;

class ArchiveParts : public QObject
{
    Q_OBJECT

public:
  explicit ArchiveParts(QObject *parent = 0);
  ~ArchiveParts() {}
  static bool Archive(
      const QString &zipArchive,
      const QDir &dir,
            QString &result,
            int &resultSeverity, /* 1=error,2=warning */
      const QString &comment = QString(),
            bool overwriteCustomPart = false,
            QSet<QString> *processedPaths = nullptr); // archive paths handled in this run

    static void RecurseAddDir(
      const QDir &dir,
      QStringList &list);

    static int ProcessedParts(const QString &dir);

    static QString ArchivePath(
      const QString &searchDir,
      const QString &filePath);

private:
    static bool GetArchiveContent(
      const QString &zipArchive,
      QHash<QString, QuaZipFileInfo64> &content,
      QString &result);

    static bool SameContent(
      const QString &filePath,
      const QuaZipFileInfo64 &archived);

public slots:

signals:
};

#endif // ARCHIVEPARTS_H
