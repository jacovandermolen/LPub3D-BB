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

#include "pliorientation.h"

#include <QApplication>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGridLayout>
#include <QHash>
#include <QLabel>
#include <QMutex>
#include <QPixmap>
#include <QPushButton>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTextStream>
#include <QVBoxLayout>
#include <QtMath>

#include "lpub.h"
#include "pli.h"
#include "step.h"
#include "lpub_preferences.h"
#include "paths.h"

namespace
{
typedef PliOrientation::Matrix Matrix;

struct ControlFile
{
    QString path;
    QDateTime modified;
    qint64 size = -1;
    QHash<QString, Matrix> parts;
};

// Pages can be processed on a worker thread
QMutex mutex;
ControlFile suppliedParts;
ControlFile userParts;
QString previewType;
Matrix previewMatrix;

// Read the type and matrix of a type 1 line
bool parseLine(const QString &line, QString &type, Matrix &matrix)
{
    QStringList tokens;
    split(line, tokens);
    if (tokens.size() != 15 || tokens.at(0) != QLatin1String("1"))
        return false;
    for (int i = 0; i < 9; i++) {
        bool ok = false;
        matrix[size_t(i)] = tokens.at(i + 5).toDouble(&ok);
        if (!ok)
            return false;
    }
    type = tokens.at(14).toLower();
    return true;
}

void readIfChanged(ControlFile &control, const QString &path)
{
    const QFileInfo info(path);
    const bool exists = !path.isEmpty() && info.isFile();
    const QDateTime modified = exists ? info.lastModified() : QDateTime();
    const qint64 size = exists ? info.size() : -1;
    if (control.path == path && control.modified == modified && control.size == size)
        return;

    control.path = path;
    control.modified = modified;
    control.size = size;
    control.parts.clear();
    if (!exists)
        return;

    QFile file(path);
    if (!file.open(QFile::ReadOnly | QFile::Text)) {
        emit gui->messageSig(LOG_ERROR, QObject::tr("Failed to open PLI control file: %1:<br>%2")
                                                    .arg(path, file.errorString()));
        return;
    }
    QTextStream in(&file);
    while (!in.atEnd()) {
        QString type;
        Matrix matrix;
        // the first entry of a part counts
        if (parseLine(in.readLine(), type, matrix) && !control.parts.contains(type))
            control.parts.insert(type, matrix);
    }
}

void setPreview(const QString &type, const Matrix &matrix)
{
    QMutexLocker lock(&mutex);
    previewType = type.toLower();
    previewMatrix = matrix;
}

Matrix rotation(int axis, double degrees)
{
    const double c = qCos(qDegreesToRadians(degrees));
    const double s = qSin(qDegreesToRadians(degrees));
    switch (axis) {
    case 0:  return Matrix{{ 1, 0, 0,  0, c, -s,  0, s, c }};
    case 1:  return Matrix{{ c, 0, s,  0, 1, 0,  -s, 0, c }};
    default: return Matrix{{ c, -s, 0,  s, c, 0,  0, 0, 1 }};
    }
}

// Replace, add or (without a matrix) remove the line of a part in the user's file.
// All other lines are kept as they are.
bool saveUserMatrix(const QString &type, const Matrix *matrix, QString &error)
{
    const QString path = PliOrientation::userFile();
    QStringList lines;
    QFile file(path);
    if (file.exists()) {
        if (!file.open(QFile::ReadOnly | QFile::Text)) {
            error = file.errorString();
            return false;
        }
        QTextStream in(&file);
        while (!in.atEnd())
            lines << in.readLine();
        file.close();
    } else {
        lines << QStringLiteral("0 LPub3D-BB part orientations for the parts list")
              << QStringLiteral("0 Name: pli.mpd")
              << QStringLiteral("0 // Written by Rotate Part in Parts List. Read before the supplied pli.mpd.");
    }

    int insertAt = lines.size();
    for (int i = lines.size() - 1; i >= 0; i--) {
        QString lineType;
        Matrix lineMatrix;
        if (parseLine(lines.at(i), lineType, lineMatrix) && lineType == type.toLower()) {
            lines.removeAt(i);
            insertAt = i;
        }
    }
    if (matrix)
        lines.insert(insertAt, QString("1 0 0 0 0 %1 %2").arg(PliOrientation::toString(*matrix), type));

    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        error = QObject::tr("The folder could not be created.");
        return false;
    }
    QSaveFile out(path);
    if (!out.open(QFile::WriteOnly | QFile::Text)) {
        error = out.errorString();
        return false;
    }
    out.write(lines.join("\n").toUtf8() + "\n");
    if (!out.commit()) {
        error = out.errorString();
        return false;
    }

    QMutexLocker lock(&mutex);
    userParts = ControlFile();
    return true;
}
} // namespace

PliOrientation::Matrix PliOrientation::multiply(const Matrix &a, const Matrix &b)
{
    Matrix result;
    for (size_t row = 0; row < 3; row++)
        for (size_t col = 0; col < 3; col++) {
            double value = 0.0;
            for (size_t i = 0; i < 3; i++)
                value += a[row * 3 + i] * b[i * 3 + col];
            // keep 90 degree turns exact
            const double whole = qRound(value);
            result[row * 3 + col] = qAbs(value - whole) < 1e-6 ? whole : value;
        }
    return result;
}

// The orientation without the changes made by the user
PliOrientation::Matrix PliOrientation::suppliedMatrix(const QString &type)
{
    QMutexLocker lock(&mutex);
    readIfChanged(suppliedParts, Preferences::pliControlFile);
    return suppliedParts.parts.value(type.toLower(), identity());
}

QStringList PliOrientation::userTypes()
{
    QMutexLocker lock(&mutex);
    readIfChanged(userParts, userFile());
    return userParts.parts.keys();
}

QStringList PliOrientation::suppliedTypes()
{
    QMutexLocker lock(&mutex);
    readIfChanged(suppliedParts, Preferences::pliControlFile);
    return suppliedParts.parts.keys();
}

bool PliOrientation::save(const QString &type, const Matrix &matrix)
{
    QString error;
    const bool supplied = toString(matrix) == toString(suppliedMatrix(type));
    if (saveUserMatrix(type, supplied ? nullptr : &matrix, error))
        return true;
    emit gui->messageSig(LOG_ERROR, QObject::tr("Could not save the part rotation in %1:<br>%2")
                                                .arg(QDir::toNativeSeparators(userFile()), error));
    return false;
}

void PliOrientation::addTurnButtons(QGridLayout *grid, const std::function<void(const Matrix &)> &turned)
{
    QWidget *parent = grid->parentWidget();
    QComboBox *angle = new QComboBox(parent);
    for (int degrees : { 90, 45, 30, 15, 5, 1 })
        angle->addItem(QObject::tr("%1 degrees").arg(degrees), degrees);

    struct Turn { QString label; int axis; };
    const QList<Turn> turns = {
        { QObject::tr("Turn around"), 1 },
        { QObject::tr("Tip sideways"), 2 },
        { QObject::tr("Tip over"), 0 }
    };
    int row = 0;
    for (const Turn &turn : turns) {
        grid->addWidget(new QLabel(turn.label, parent), row, 0);
        int column = 1;
        for (int direction : { -1, 1 }) {
            QPushButton *button = new QPushButton(direction < 0 ? QString(QChar(0x21BA)) : QString(QChar(0x21BB)), parent);
            button->setAutoDefault(false);
            button->setAccessibleName(turn.label);
            const int axis = turn.axis;
            QObject::connect(button, &QPushButton::clicked, parent, [turned, angle, axis, direction]() {
                turned(rotation(axis, direction * angle->currentData().toInt()));
            });
            grid->addWidget(button, row, column++);
        }
        row++;
    }
    grid->addWidget(new QLabel(QObject::tr("Step"), parent), row, 0);
    grid->addWidget(angle, row, 1, 1, 2);
}

PliOrientation::Matrix PliOrientation::identity()
{
    return Matrix{{ 1, 0, 0,  0, 1, 0,  0, 0, 1 }};
}

QString PliOrientation::userFile()
{
    // the last folder is the application name, which can hold a version number
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return QDir(QFileInfo(appData).absolutePath()).filePath("pli.mpd");
}

PliOrientation::Matrix PliOrientation::matrix(const QString &type)
{
    const QString key = type.toLower();
    QMutexLocker lock(&mutex);
    if (!previewType.isEmpty() && key == previewType)
        return previewMatrix;
    readIfChanged(userParts, userFile());
    const auto it = userParts.parts.constFind(key);
    if (it != userParts.parts.constEnd())
        return it.value();
    readIfChanged(suppliedParts, Preferences::pliControlFile);
    return suppliedParts.parts.value(key, identity());
}

QString PliOrientation::toString(const Matrix &matrix)
{
    QStringList values;
    for (double value : matrix)
        values << QString::number(qAbs(value) < 1e-6 ? 0.0 : value, 'g', 6);
    return values.join(" ");
}

QString PliOrientation::imageTag(const QString &type)
{
    const QString values = toString(matrix(type));
    if (values == toString(identity()))
        return QString();
    const QByteArray hash = QCryptographicHash::hash(values.toLatin1(), QCryptographicHash::Md5).toHex();
    return QString("~%1").arg(QString::fromLatin1(hash.left(8)));
}

bool PliOrientation::rotatePart(Pli *pli, PliPart *part)
{
    if (!pli || !part)
        return false;

    const QString type = part->type;
    const QString baseName = QFileInfo(type).completeBaseName();
    const QString currentTag = imageTag(type);
    const Matrix start = matrix(type);
    Matrix current = start;
    QStringList previewImages;

    // createPartImage is also used to draw the page: leave its state as it was
    const QString savedImageName = pli->imageName;
    Step *savedStep = lpub->currentStep;
    if (pli->step)
        lpub->currentStep = pli->step;

    QDialog dialog(gui);
    dialog.setWindowTitle(QObject::tr("Rotate Part in Parts List"));

    QVBoxLayout *layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel(QObject::tr("Turn %1 as it must be shown in the parts list.").arg(type), &dialog));

    QLabel *preview = new QLabel(&dialog);
    preview->setAlignment(Qt::AlignCenter);
    preview->setFixedSize(360, 280);
    preview->setStyleSheet(QStringLiteral("background-color: white; border: 1px solid gray;"));
    layout->addWidget(preview, 0, Qt::AlignCenter);

    QGridLayout *grid = new QGridLayout();
    layout->addLayout(grid);

    auto showPreview = [&]() {
        QApplication::setOverrideCursor(Qt::WaitCursor);
        setPreview(type, current);
        // same key as the image on the page, but with the previewed orientation
        QString nameKey = baseName + imageTag(type) + part->nameKey.mid(baseName.size() + currentTag.size());
        if (type.contains('_'))
            nameKey.replace(baseName, QString(baseName).replace("_", ";"));
        QString partType = type;
        QString partColor = part->color;
        QPixmap pixmap;
        const QString partsDir = pli->bom ? Paths::bomDir : Paths::partsDir;
        const QString image = QDir::toNativeSeparators(
                    QString("%1/%2/%3.png").arg(QDir::currentPath(), partsDir, QString(nameKey).replace(";", "_")));
        if (!QFileInfo::exists(image))
            previewImages << image;
        const int rc = pli->createPartImage(nameKey, partType, partColor, &pixmap, part->subType);
        if (rc != 0 || pixmap.isNull())
            preview->setText(QObject::tr("No preview available."));
        else if (pixmap.width() > preview->width() - 20 || pixmap.height() > preview->height() - 20)
            preview->setPixmap(pixmap.scaled(preview->size() - QSize(20, 20), Qt::KeepAspectRatio, Qt::SmoothTransformation));
        else
            preview->setPixmap(pixmap);
        QApplication::restoreOverrideCursor();
    };

    addTurnButtons(grid, [&](const Matrix &turn) {
        current = multiply(turn, current);
        showPreview();
    });

    QLabel *note = new QLabel(QObject::tr("This applies to every %1 in the parts lists and bill of materials "
                                          "of all your models. The model itself does not change.").arg(type), &dialog);
    note->setWordWrap(true);
    layout->addWidget(note);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    QPushButton *defaults = buttons->addButton(QDialogButtonBox::RestoreDefaults);
    defaults->setToolTip(QObject::tr("Remove your own rotation of this part"));
    defaults->setAutoDefault(false);
    layout->addWidget(buttons);
    QObject::connect(defaults, &QPushButton::clicked, &dialog, [&]() {
        current = suppliedMatrix(type);
        showPreview();
    });
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    showPreview();
    const bool accepted = dialog.exec() == QDialog::Accepted;

    setPreview(QString(), identity());
    lpub->currentStep = savedStep;
    pli->imageName = savedImageName;

    // the previews are drawn again by the page when they are needed
    for (const QString &image : previewImages)
        QFile::remove(image);
    // the Visual Editor must not keep a previewed or earlier orientation
    lpub->ldrawFile.deleteViewerPartSteps(baseName);

    return accepted && toString(current) != toString(start) && save(type, current);
}

void PliOrientation::restoreVisualEditor()
{
    Step *step = lpub->currentStep;
    if (step && step->viewerOptions && step->viewerOptions->ViewerStepKey == step->viewerStepKey)
        step->loadTheViewer();
    else // such as a cover page, which has no step to load
        gui->reloadCurrentPage();
}
