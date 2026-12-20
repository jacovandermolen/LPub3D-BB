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

#include "workingcopydialog.h"

#include <QCheckBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTextStream>
#include <QVBoxLayout>

#include "declarations.h"
#include "version.h"

const QString WorkingCopyDialog::markerFileName = QStringLiteral("lpub3d-bb-workfolder.ini");

namespace {

const QString enabledKey    = QStringLiteral("%1/WorkingCopyEnabled").arg(SETTINGS);
const QString rootFolderKey = QStringLiteral("%1/WorkingCopyRootFolder").arg(SETTINGS);

QString defaultRootFolder()
{
  QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
  if (documents.isEmpty())
    documents = QDir::homePath();
  return QDir(documents).filePath(QStringLiteral("%1 Projects").arg(QStringLiteral(VER_PRODUCTNAME_STR)));
}

/*
 * Find a file relative to dir. LDraw files are often written on Windows,
 * where case does not matter, so fall back to a case-insensitive search.
 */
QString findFile(const QDir &dir, QString relPath)
{
  relPath.replace('\\', '/');
  relPath = relPath.trimmed();
  if (relPath.isEmpty())
    return QString();

  QFileInfo direct(dir.filePath(relPath));
  if (direct.isFile())
    return direct.absoluteFilePath();

  QDir current(dir);
  const QStringList parts = relPath.split('/', Qt::SkipEmptyParts);
  for (int i = 0; i < parts.size(); i++) {
    const bool last = i == parts.size() - 1;
    const QStringList entries = current.entryList(
          last ? QDir::Files : (QDir::Dirs | QDir::NoDotAndDotDot));
    QString match;
    for (const QString &entry : entries) {
      if (entry.compare(parts.at(i), Qt::CaseInsensitive) == 0) {
        match = entry;
        break;
      }
    }
    if (match.isEmpty())
      return QString();
    if (last)
      return current.absoluteFilePath(match);
    if (!current.cd(match))
      return QString();
  }
  return QString();
}

bool isLDrawFile(const QString &fileName)
{
  const QString suffix = QFileInfo(fileName).suffix().toLower();
  return suffix == QLatin1String("ldr") ||
         suffix == QLatin1String("mpd") ||
         suffix == QLatin1String("dat");
}

} // namespace

WorkingCopyDialog::WorkingCopyDialog(const QString &fileName, QWidget *parent)
  : QDialog(parent), m_fileName(QFileInfo(fileName).absoluteFilePath())
{
  setWindowTitle(tr("Open Model"));

  QSettings Settings;
  const bool copyEnabled = Settings.value(enabledKey, true).toBool();
  const QString root = Settings.value(rootFolderKey, defaultRootFolder()).toString();
  const QString proposed = QDir(root).filePath(QFileInfo(m_fileName).completeBaseName());

  QVBoxLayout *layout = new QVBoxLayout(this);

  QLabel *intro = new QLabel(
        tr("<b>%1</b><br><br>"
           "It is recommended to work on a copy of this model. The original "
           "file is then never changed, and all images and exports are "
           "stored in the working folder of the copy.")
        .arg(QFileInfo(m_fileName).fileName().toHtmlEscaped()), this);
  intro->setWordWrap(true);
  layout->addWidget(intro);

  m_copyBox = new QCheckBox(tr("Make a copy and work in a working folder"), this);
  m_copyBox->setChecked(copyEnabled);
  layout->addWidget(m_copyBox);

  m_folderLabel = new QLabel(tr("Working folder:"), this);
  layout->addWidget(m_folderLabel);

  QHBoxLayout *folderLayout = new QHBoxLayout;
  m_folderEdit = new QLineEdit(QDir::toNativeSeparators(proposed), this);
  m_folderEdit->setMinimumWidth(420);
  m_browseButton = new QPushButton(tr("Browse..."), this);
  folderLayout->addWidget(m_folderEdit);
  folderLayout->addWidget(m_browseButton);
  layout->addLayout(folderLayout);

  QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Open | QDialogButtonBox::Cancel, this);
  layout->addWidget(buttons);

  connect(m_browseButton, &QPushButton::clicked, this, &WorkingCopyDialog::browse);
  connect(m_copyBox,      &QCheckBox::toggled,   this, &WorkingCopyDialog::copyToggled);
  connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

  copyToggled(copyEnabled);
}

void WorkingCopyDialog::copyToggled(bool checked)
{
  m_folderLabel->setEnabled(checked);
  m_folderEdit->setEnabled(checked);
  m_browseButton->setEnabled(checked);
}

void WorkingCopyDialog::browse()
{
  QString start = QDir::fromNativeSeparators(m_folderEdit->text().trimmed());
  while (!start.isEmpty() && !QFileInfo(start).isDir())
    start = QFileInfo(start).path() == start ? QString() : QFileInfo(start).path();

  const QString folder = QFileDialog::getExistingDirectory(this, tr("Choose Working Folder"), start);
  if (!folder.isEmpty())
    m_folderEdit->setText(QDir::toNativeSeparators(folder));
}

bool WorkingCopyDialog::isInWorkingFolder(const QString &fileName)
{
  return QFileInfo(QFileInfo(fileName).absoluteDir().filePath(markerFileName)).exists();
}

/*
 * Collect the local files a model uses: subfiles referenced by type 1
 * lines and pictures referenced by meta commands, as long as they live
 * in (or below) the folder of the model. Library parts are not copied.
 */
void WorkingCopyDialog::collectReferencedFiles(const QString &absFilePath,
                                               QSet<QString> &files) const
{
  if (files.contains(absFilePath))
    return;
  files.insert(absFilePath);

  if (!isLDrawFile(absFilePath))
    return;

  QFile file(absFilePath);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    return;

  const QDir sourceDir = QFileInfo(m_fileName).absoluteDir();
  const QDir fileDir   = QFileInfo(absFilePath).absoluteDir();
  const QString sourceRoot = sourceDir.absolutePath() + '/';

  static const QRegularExpression typeOneRx(
        QStringLiteral("^\\s*1\\s+(?:\\S+\\s+){13}(.+?)\\s*$"));
  static const QRegularExpression fileRx(
        QStringLiteral("^\\s*0\\s+(?:FILE|!DATA)\\s+(.+?)\\s*$"),
        QRegularExpression::CaseInsensitiveOption);
  static const QRegularExpression pictureRx(
        QStringLiteral("\"([^\"]+\\.(?:png|jpg|jpeg|bmp|gif))\""),
        QRegularExpression::CaseInsensitiveOption);

  QSet<QString> embedded;
  QStringList references;
  QStringList pictures;

  QTextStream in(&file);
  while (!in.atEnd()) {
    const QString line = in.readLine();
    QRegularExpressionMatch match = fileRx.match(line);
    if (match.hasMatch()) {
      embedded.insert(match.captured(1).toLower());
      continue;
    }
    match = typeOneRx.match(line);
    if (match.hasMatch()) {
      references << match.captured(1);
      continue;
    }
    QRegularExpressionMatchIterator it = pictureRx.globalMatch(line);
    while (it.hasNext())
      pictures << it.next().captured(1);
  }
  file.close();

  auto addLocal = [&](const QString &ref) {
    // Try next to the referencing file first, then next to the main model.
    QString found = findFile(fileDir, ref);
    if (found.isEmpty())
      found = findFile(sourceDir, ref);
    if (found.isEmpty() || !found.startsWith(sourceRoot))
      return;
    collectReferencedFiles(found, files);
  };

  for (const QString &ref : std::as_const(references)) {
    if (embedded.contains(ref.toLower()))
      continue;
    addLocal(ref);
  }
  for (const QString &ref : std::as_const(pictures)) {
    if (QFileInfo(ref).isAbsolute())
      continue;
    addLocal(ref);
  }
}

bool WorkingCopyDialog::makeCopy(QString &copiedFileName)
{
  const QString folder = QDir::fromNativeSeparators(m_folderEdit->text().trimmed());
  if (folder.isEmpty()) {
    QMessageBox::warning(this, windowTitle(), tr("Please choose a working folder."));
    return false;
  }

  QDir targetDir(folder);
  const QDir sourceDir = QFileInfo(m_fileName).absoluteDir();

  if (QDir::cleanPath(targetDir.absolutePath()) == QDir::cleanPath(sourceDir.absolutePath())) {
    QMessageBox::warning(this, windowTitle(),
                         tr("The working folder must be different from the folder of the original model."));
    return false;
  }

  if (!targetDir.mkpath(QStringLiteral("."))) {
    QMessageBox::warning(this, windowTitle(),
                         tr("Unable to create the working folder\n%1")
                         .arg(QDir::toNativeSeparators(folder)));
    return false;
  }

  const QString targetModel = targetDir.filePath(QFileInfo(m_fileName).fileName());
  if (QFileInfo::exists(targetModel)) {
    QMessageBox box(QMessageBox::Question, windowTitle(),
                    tr("This working folder already contains a copy of the model:\n%1\n\n"
                       "Do you want to continue with the existing copy, or replace it "
                       "with a fresh copy of the original?")
                    .arg(QDir::toNativeSeparators(targetModel)),
                    QMessageBox::NoButton, this);
    QPushButton *useExisting = box.addButton(tr("Use Existing Copy"), QMessageBox::AcceptRole);
    QPushButton *replace     = box.addButton(tr("Replace"), QMessageBox::DestructiveRole);
    box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(useExisting);
    box.exec();
    if (box.clickedButton() == useExisting) {
      copiedFileName = targetModel;
      return true;
    }
    if (box.clickedButton() != replace)
      return false;
  }

  QSet<QString> files;
  collectReferencedFiles(m_fileName, files);

  QStringList failed;
  for (const QString &source : std::as_const(files)) {
    const QString relative = sourceDir.relativeFilePath(source);
    const QString target   = targetDir.filePath(relative);
    QDir().mkpath(QFileInfo(target).absolutePath());
    if (QFileInfo::exists(target))
      QFile::remove(target);
    if (!QFile::copy(source, target)) {
      failed << QDir::toNativeSeparators(relative);
      continue;
    }
    // Copies of read-only originals must stay editable.
    QFile::setPermissions(target, QFile::permissions(target) | QFileDevice::WriteOwner | QFileDevice::WriteUser);
  }

  if (failed.contains(QDir::toNativeSeparators(QFileInfo(m_fileName).fileName()))) {
    QMessageBox::warning(this, windowTitle(),
                         tr("Unable to copy the model to\n%1")
                         .arg(QDir::toNativeSeparators(targetModel)));
    return false;
  }
  if (!failed.isEmpty()) {
    QMessageBox::warning(this, windowTitle(),
                         tr("The following files could not be copied:\n%1")
                         .arg(failed.join('\n')));
  }

  QSettings marker(targetDir.filePath(markerFileName), QSettings::IniFormat);
  marker.setValue(QStringLiteral("WorkingFolder/Original"), QDir::toNativeSeparators(m_fileName));
  marker.setValue(QStringLiteral("WorkingFolder/Created"), QDateTime::currentDateTime().toString(Qt::ISODate));
  marker.setValue(QStringLiteral("WorkingFolder/FilesCopied"), files.size() - failed.size());
  marker.sync();

  copiedFileName = targetModel;
  return true;
}

bool WorkingCopyDialog::prepare(QWidget *parent, QString &fileName)
{
  // Already working on a copy: open it as is.
  if (isInWorkingFolder(fileName))
    return true;

  WorkingCopyDialog dialog(fileName, parent);
  for (;;) {
    if (dialog.exec() != QDialog::Accepted)
      return false;

    QSettings Settings;
    Settings.setValue(enabledKey, dialog.m_copyBox->isChecked());

    if (!dialog.m_copyBox->isChecked())
      return true;

    QString copied;
    if (dialog.makeCopy(copied)) {
      const QString folder = QDir::fromNativeSeparators(dialog.m_folderEdit->text().trimmed());
      Settings.setValue(rootFolderKey, QFileInfo(QDir::cleanPath(folder)).absolutePath());
      fileName = copied;
      return true;
    }
    // Copy failed or was cancelled: show the dialog again.
  }
}
