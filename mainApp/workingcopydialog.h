/****************************************************************************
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

/****************************************************************************
 *
 * This file implements the dialog that is shown when the user opens a
 * model. It offers to copy the model (and the local files it uses) into
 * a working folder, so the original model is never changed. All files
 * the application generates (images, PDFs, ...) then end up in that
 * working folder as well.
 *
 ***************************************************************************/

#ifndef WORKINGCOPYDIALOG_H
#define WORKINGCOPYDIALOG_H

#include <QDialog>
#include <QSet>
#include <QString>

class QCheckBox;
class QLineEdit;
class QPushButton;
class QLabel;

class WorkingCopyDialog : public QDialog
{
  Q_OBJECT

public:
  /*
   * Ask the user whether to work on a copy of fileName.
   * Returns false when the user cancelled (do not open anything).
   * When a copy was made, fileName is changed to the path of the copy.
   */
  static bool prepare(QWidget *parent, QString &fileName);

  /* True when fileName already lives in a working folder made by us. */
  static bool isInWorkingFolder(const QString &fileName);

  /* Name of the marker file written into every working folder. */
  static const QString markerFileName;

private slots:
  void browse();
  void copyToggled(bool checked);

private:
  explicit WorkingCopyDialog(const QString &fileName, QWidget *parent = nullptr);

  bool makeCopy(QString &copiedFileName);
  void collectReferencedFiles(const QString &absFilePath,
                              QSet<QString> &files) const;
  static bool addDefaultSettings(const QString &modelFile);
  static bool addCoverPages(const QString &modelFile, bool front, bool back);

  QString      m_fileName;
  QCheckBox   *m_copyBox;
  QCheckBox   *m_defaultsBox;
  QCheckBox   *m_frontCoverBox;
  QCheckBox   *m_backCoverBox;
  QLineEdit   *m_folderEdit;
  QPushButton *m_browseButton;
  QLabel      *m_folderLabel;
};

#endif // WORKINGCOPYDIALOG_H
