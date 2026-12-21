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
const QString defaultsKey   = QStringLiteral("%1/WorkingCopyAddDefaults").arg(SETTINGS);
const QString frontCoverKey = QStringLiteral("%1/WorkingCopyAddFrontCover").arg(SETTINGS);
const QString backCoverKey  = QStringLiteral("%1/WorkingCopyAddBackCover").arg(SETTINGS);

/*
 * Default settings written into a fresh copy of a model as LPub meta
 * commands, so the model keeps them wherever it is opened. Each entry is
 * the meta line and a pattern that tells whether the model already sets it.
 */
struct DefaultMeta {
  const char *line;
  const char *existing;
};

const DefaultMeta defaultMetas[] = {
  { "0 !LPUB PAGE SIZE GLOBAL A4",                           "^\\s*0\\s+!?LPUB\\s+PAGE\\s+SIZE\\b" },
  { "0 !LPUB PAGE ORIENTATION GLOBAL LANDSCAPE",             "^\\s*0\\s+!?LPUB\\s+PAGE\\s+ORIENTATION\\b" },
  { "0 !LPUB STUD_STYLE GLOBAL HIGH_CONTRAST",               "^\\s*0\\s+!?LPUB\\s+STUD_STYLE\\b" },
  { "0 !LPUB ASSEM CAMERA_ORTHOGRAPHIC GLOBAL TRUE",            "^\\s*0\\s+!?LPUB\\s+ASSEM\\s+CAMERA_ORTHOGRAPHIC\\b" },
  // BOM and SUBMODEL_DISPLAY have no CAMERA_ORTHOGRAPHIC meta; their default
  // camera follows the orthographic projection preference.
  { "0 !LPUB PLI CAMERA_ORTHOGRAPHIC GLOBAL TRUE",              "^\\s*0\\s+!?LPUB\\s+PLI\\s+CAMERA_ORTHOGRAPHIC\\b" },
};

/* True for lines that belong to the LDraw header of a model. */
bool isHeaderLine(const QByteArray &rawLine, int index)
{
  const QByteArray line = rawLine.trimmed();
  if (line.isEmpty())
    return true;
  if (!line.startsWith('0'))
    return false;
  const QByteArray rest = line.mid(1).trimmed();
  if (rest.isEmpty())
    return true;
  static const char *headerKeys[] = {
    "FILE ", "Name:", "Author:", "!LDRAW_ORG", "LDRAW_ORG", "!LICENSE",
    "!HISTORY", "!HELP", "!KEYWORDS", "!CATEGORY", "!CMDLINE", "!THEME",
    "!PREVIEW", "BFC", "Un-official", "Unofficial", "Original LDraw"
  };
  for (const char *key : headerKeys)
    if (rest.startsWith(key))
      return true;
  // The first comment line (or the one after 0 FILE) is the model title.
  const QByteArray upper = rest.toUpper();
  const bool isCommand = upper.startsWith("STEP") || upper.startsWith("ROTSTEP") ||
                         upper.startsWith("!LPUB") || upper.startsWith("LPUB") ||
                         upper.startsWith("!LEOCAD") || upper.startsWith("GHOST") ||
                         upper.startsWith("!") || upper.startsWith("NOFILE");
  return index <= 1 && !isCommand;
}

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

  m_defaultsBox = new QCheckBox(tr("Add default settings to the copy "
                                   "(A4 landscape, high contrast studs, orthographic view)"), this);
  m_defaultsBox->setToolTip(tr("Settings the model already contains are left unchanged."));
  m_defaultsBox->setChecked(Settings.value(defaultsKey, true).toBool());
  layout->addWidget(m_defaultsBox);

  m_frontCoverBox = new QCheckBox(tr("Add a front cover page with an image of the finished model"), this);
  m_frontCoverBox->setToolTip(tr("Skipped when the model already has a front cover page."));
  m_frontCoverBox->setChecked(Settings.value(frontCoverKey, true).toBool());
  layout->addWidget(m_frontCoverBox);

  m_backCoverBox = new QCheckBox(tr("Add a back cover page"), this);
  m_backCoverBox->setToolTip(tr("Skipped when the model already has a back cover page."));
  m_backCoverBox->setChecked(Settings.value(backCoverKey, true).toBool());
  layout->addWidget(m_backCoverBox);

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
  m_defaultsBox->setEnabled(checked);
  m_frontCoverBox->setEnabled(checked);
  m_backCoverBox->setEnabled(checked);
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

  if (m_defaultsBox->isChecked() && !addDefaultSettings(targetModel)) {
    QMessageBox::warning(this, windowTitle(),
                         tr("The default settings could not be added to\n%1")
                         .arg(QDir::toNativeSeparators(targetModel)));
  }

  if ((m_frontCoverBox->isChecked() || m_backCoverBox->isChecked()) &&
      !addCoverPages(targetModel, m_frontCoverBox->isChecked(), m_backCoverBox->isChecked())) {
    QMessageBox::warning(this, windowTitle(),
                         tr("The cover pages could not be added to\n%1")
                         .arg(QDir::toNativeSeparators(targetModel)));
  }

  QSettings marker(targetDir.filePath(markerFileName), QSettings::IniFormat);
  marker.setValue(QStringLiteral("WorkingFolder/Original"), QDir::toNativeSeparators(m_fileName));
  marker.setValue(QStringLiteral("WorkingFolder/Created"), QDateTime::currentDateTime().toString(Qt::ISODate));
  marker.setValue(QStringLiteral("WorkingFolder/FilesCopied"), files.size() - failed.size());
  marker.sync();

  copiedFileName = targetModel;
  return true;
}

/*
 * Insert the default LPub meta commands right after the header of the
 * first model in modelFile. Settings the model already has are skipped.
 */
bool WorkingCopyDialog::addDefaultSettings(const QString &modelFile)
{
  QFile file(modelFile);
  if (!file.open(QIODevice::ReadOnly))
    return false;
  const QByteArray content = file.readAll();
  file.close();

  const QByteArray eol = content.contains("\r\n") ? QByteArray("\r\n") : QByteArray("\n");
  QList<QByteArray> lines = content.split('\n');
  for (QByteArray &line : lines)
    if (line.endsWith('\r'))
      line.chop(1);
  const bool endsWithNewline = !lines.isEmpty() && lines.last().isEmpty();
  if (endsWithNewline)
    lines.removeLast();

  QStringList textLines;
  for (const QByteArray &line : std::as_const(lines))
    textLines << QString::fromUtf8(line);

  QList<QByteArray> toInsert;
  for (const DefaultMeta &meta : defaultMetas) {
    const QRegularExpression rx(QString::fromLatin1(meta.existing), QRegularExpression::CaseInsensitiveOption);
    bool found = false;
    for (const QString &line : std::as_const(textLines)) {
      if (rx.match(line).hasMatch()) {
        found = true;
        break;
      }
    }
    if (!found)
      toInsert << QByteArray(meta.line);
  }
  if (toInsert.isEmpty())
    return true;

  int insertAt = 0;
  while (insertAt < lines.size() && isHeaderLine(lines.at(insertAt), insertAt))
    insertAt++;
  // Keep the blank lines that separate the header from the model together.
  while (insertAt > 0 && lines.at(insertAt - 1).trimmed().isEmpty())
    insertAt--;

  for (int i = 0; i < toInsert.size(); i++)
    lines.insert(insertAt + i, toInsert.at(i));

  QByteArray result = lines.join(eol);
  if (endsWithNewline)
    result += eol;

  if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    return false;
  const bool ok = file.write(result) == result.size();
  file.close();
  return ok;
}

/*
 * Add a front cover page at the start and a back cover page at the end of
 * the first (top level) model in modelFile, like Edit > Insert Front Cover
 * Page and Append Back Cover Page do. The front cover page shows an image of
 * the finished model. Cover pages the model already has are kept.
 */
bool WorkingCopyDialog::addCoverPages(const QString &modelFile, bool front, bool back)
{
  QFile file(modelFile);
  if (!file.open(QIODevice::ReadOnly))
    return false;
  const QByteArray content = file.readAll();
  file.close();

  const QByteArray eol = content.contains("\r\n") ? QByteArray("\r\n") : QByteArray("\n");
  QList<QByteArray> lines = content.split('\n');
  for (QByteArray &line : lines)
    if (line.endsWith('\r'))
      line.chop(1);
  const bool endsWithNewline = !lines.isEmpty() && lines.last().isEmpty();
  if (endsWithNewline)
    lines.removeLast();

  static const QRegularExpression fileRx(QStringLiteral("^\\s*0\\s+(?:FILE|NOFILE)\\b"), QRegularExpression::CaseInsensitiveOption);
  static const QRegularExpression stepRx(QStringLiteral("^\\s*0\\s+(?:STEP|ROTSTEP)\\b"), QRegularExpression::CaseInsensitiveOption);
  static const QRegularExpression globalRx(QStringLiteral("^\\s*0\\s+!?LPUB\\s+.*\\bGLOBAL\\b"), QRegularExpression::CaseInsensitiveOption);
  static const QRegularExpression frontRx(QStringLiteral("^\\s*0\\s+!?LPUB\\s+INSERT\\s+COVER_PAGE(?:\\s+FRONT)?\\s*$"), QRegularExpression::CaseInsensitiveOption);
  static const QRegularExpression backRx(QStringLiteral("^\\s*0\\s+!?LPUB\\s+INSERT\\s+COVER_PAGE\\s+BACK\\s*$"), QRegularExpression::CaseInsensitiveOption);

  // The top level model runs from the first line to the next 0 FILE or 0 NOFILE.
  int modelEnd = lines.size();
  bool seenFile = false;
  for (int i = 0; i < lines.size(); i++) {
    const QString line = QString::fromUtf8(lines.at(i));
    if (fileRx.match(line).hasMatch()) {
      if (line.trimmed().mid(1).trimmed().startsWith(QLatin1String("NOFILE"), Qt::CaseInsensitive)) {
        modelEnd = i;
        break;
      }
      if (seenFile) {
        modelEnd = i;
        break;
      }
      seenFile = true;
    } else if (!seenFile && !line.trimmed().isEmpty()) {
      seenFile = true;                  // plain LDR file without 0 FILE
    }
  }

  bool hasFront = false, hasBack = false;
  for (int i = 0; i < modelEnd; i++) {
    const QString line = QString::fromUtf8(lines.at(i));
    hasFront |= frontRx.match(line).hasMatch();
    hasBack  |= backRx.match(line).hasMatch();
  }

  bool changed = false;

  if (back && !hasBack) {
    // Last non-empty line of the top level model
    int last = modelEnd - 1;
    while (last >= 0 && lines.at(last).trimmed().isEmpty())
      last--;
    QList<QByteArray> backLines;
    if (last < 0 || !stepRx.match(QString::fromUtf8(lines.at(last))).hasMatch())
      backLines << QByteArray("0 STEP");
    backLines << QByteArray("0 !LPUB INSERT COVER_PAGE BACK");
    for (int i = 0; i < backLines.size(); i++)
      lines.insert(last + 1 + i, backLines.at(i));
    changed = true;
  }

  if (front && !hasFront) {
    // After the header and the GLOBAL settings, before the first step content.
    int insertAt = 0;
    while (insertAt < modelEnd && isHeaderLine(lines.at(insertAt), insertAt))
      insertAt++;
    while (insertAt < modelEnd) {
      const QByteArray trimmed = lines.at(insertAt).trimmed();
      if (trimmed.isEmpty() || globalRx.match(QString::fromUtf8(trimmed)).hasMatch())
        insertAt++;
      else
        break;
    }
    while (insertAt > 0 && lines.at(insertAt - 1).trimmed().isEmpty())
      insertAt--;
    lines.insert(insertAt, QByteArray("0 !LPUB INSERT COVER_PAGE FRONT"));
    lines.insert(insertAt + 1, QByteArray("0 STEP"));
    changed = true;
  }

  if (!changed)
    return true;

  QByteArray result = lines.join(eol);
  if (endsWithNewline)
    result += eol;

  if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    return false;
  const bool ok = file.write(result) == result.size();
  file.close();
  return ok;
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
    Settings.setValue(defaultsKey, dialog.m_defaultsBox->isChecked());
    Settings.setValue(frontCoverKey, dialog.m_frontCoverBox->isChecked());
    Settings.setValue(backCoverKey, dialog.m_backCoverBox->isChecked());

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
