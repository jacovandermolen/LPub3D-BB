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

/*
 * Part callouts ("single brick callouts")
 *
 * In the visual editor the user selects one or more parts of the current
 * step and chooses Piece > Create Callout From Selected Parts. The selected
 * part lines are moved into a new, generated submodel and the original lines
 * are replaced by one reference to that submodel, wrapped in a callout:
 *
 *   0 !LPUB CALLOUT BEGIN
 *   0 !LPUB CALLOUT PLI PER_STEP FALSE
 *   1 16 0 0 0 1 0 0 0 1 0 0 0 1 3001-callout.ldr
 *   0 !LPUB CALLOUT POINTER CENTER 0 x y 0 0 0 0 0 0 1
 *   0 !LPUB CALLOUT END
 *
 * The part lines keep their own position, colour and orientation, so the
 * model is unchanged; LPub3D just shows those parts in a callout box with a
 * pointer to where they go.
 *
 * The callout is a normal (unassembled) callout, so the submodel gets no
 * pages of its own. (An ASSEMBLED callout would also give the submodel its
 * own instruction page, which is not wanted here.) CALLOUT PLI PER_STEP
 * FALSE drops the callout's own parts list and lists the called out parts
 * in the parts list of the step instead, where the builder looks for them.
 *
 * The new submodel is added to the loaded model and the lines are changed
 * with undoable edits, so only the displayed page is redrawn (no save and
 * reload, which would process every page again). The pointer is added
 * afterwards, because computing its default tip needs the rendered step.
 */

#include <QButtonGroup>
#include <QCheckBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QLabel>
#include <QMessageBox>
#include <QVBoxLayout>

#include "lpub.h"
#include "step.h"
#include "ranges.h"
#include "metaitem.h"
#include "buildmodarrow.h"
#include "lpub_preferences.h"
#include "version.h"

#include "lc_mainwindow.h"
#include "lc_model.h"
#include "lc_view.h"
#include "piece.h"
#include "pieceinf.h"
#include "project.h"

namespace {

class PartCalloutDialog : public QDialog
{
public:
    PartCalloutDialog(int partCount, QWidget *parent)
        : QDialog(parent)
    {
        setWindowTitle(QObject::tr("Create Part Callout"));

        QVBoxLayout *layout = new QVBoxLayout(this);

        QLabel *label = new QLabel(partCount == 1
            ? QObject::tr("Show the selected part in a callout in this step.")
            : QObject::tr("Show the %1 selected parts together in one callout in this step.").arg(partCount), this);
        label->setWordWrap(true);
        layout->addWidget(label);

        pointerBox = new QCheckBox(QObject::tr("Add a pointer to where the part goes"), this);
        pointerBox->setChecked(true);
        layout->addWidget(pointerBox);

        QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        layout->addWidget(buttons);
    }

    bool pointer() const
    {
        return pointerBox->isChecked();
    }

private:
    QCheckBox    *pointerBox;
};

bool isLPubMeta(const QStringList &argv)
{
    return argv.size() >= 3 && argv[0] == "0" && (argv[1] == "!LPUB" || argv[1] == "LPUB");
}

} // namespace

/*
 * Return a submodel name that is not used yet, e.g. "3001-callout.ldr",
 * "3001-callout-2.ldr", ...
 */
static QString uniquePartCalloutName(const QString &partType)
{
    QString base = QFileInfo(partType).completeBaseName();
    base.replace(QRegularExpression("[^A-Za-z0-9_\\-]"), "_");
    if (base.isEmpty())
        base = QLatin1String("part");
    QString name = QString("%1-callout.ldr").arg(base);
    for (int i = 2; lpub->ldrawFile.contains(name); ++i)
        name = QString("%1-callout-%2.ldr").arg(base).arg(i);
    return name;
}

/*
 * Check that the part line at lineNumber is not inside a block that the
 * callout would break (build modification, existing callout, ignored part,
 * buffer exchange substitute...). Scans from the top of the step.
 */
static bool partLineCanBeCalledOut(const Where &top, int lineNumber, QString &reason)
{
    bool inBuildMod = false, inCallout = false, inIgnore = false;
    for (Where walk = top; walk.lineNumber < lineNumber; ++walk) {
        QStringList argv;
        split(lpub->ldrawFile.readLine(walk.modelName, walk.lineNumber), argv);
        if (!isLPubMeta(argv))
            continue;
        if (argv[2] == "BUILD_MOD" && argv.size() >= 4) {
            if (argv[3] == "BEGIN")
                inBuildMod = true;
            else if (argv[3] == "END")
                inBuildMod = false;
        } else if (argv[2] == "CALLOUT" && argv.size() >= 4) {
            if (argv[3] == "BEGIN")
                inCallout = true;
            else if (argv[3] == "END")
                inCallout = false;
        } else if (argv[2] == "PART" && argv.size() >= 4) {
            if (argv[3] == "BEGIN")
                inIgnore = true;
            else if (argv[3] == "END")
                inIgnore = false;
        }
    }
    if (inBuildMod)
        reason = QObject::tr("The part is part of a build modification.");
    else if (inCallout)
        reason = QObject::tr("The part is already in a callout.");
    else if (inIgnore)
        reason = QObject::tr("The part is inside a PART BEGIN IGN/END block.");
    return reason.isEmpty();
}

void Gui::createPartCallout()
{
    Step *currentStep = lpub->currentStep;
    const QString title = tr("Create Part Callout");

    if (Gui::getCurFile().isEmpty() || !currentStep || Gui::exporting())
        return;

    using namespace Options;
    if (static_cast<Mt>(lcGetActiveProject()->GetImageType()) != CSI) {
        QMessageBox::information(this, title, tr("Select parts in an assembly (step) image in the visual editor."));
        return;
    }

    if (currentStep->calledOut) {
        QMessageBox::information(this, title, tr("Parts in a callout cannot be called out again."));
        return;
    }

    lcView *ActiveView = GetActiveView();
    lcModel *ActiveModel = ActiveView ? ActiveView->GetActiveModel() : nullptr;
    if (!ActiveModel)
        return;

    const Where top    = currentStep->topOfStep();
    const Where bottom = currentStep->bottomOfStep();
    const QString modelName = top.modelName;
    const int modelIndex = getSubmodelIndex(modelName);

    /* Collect the model lines of the selected pieces */

    QList<int> lineNumbers;
    for (const std::unique_ptr<lcPiece> &Piece : ActiveModel->GetPieces()) {
        if (!Piece->IsSelected() || isBuildModArrowPiece(Piece->GetID()))
            continue;
        int lineNumber = 0;
        if (!getSelectedLine(modelIndex, Piece->GetLineTypeIndex(), VIEWER_SEL, lineNumber)) {
            QMessageBox::information(this, title, tr("Part %1 has no line in the model yet. Save the step changes first.")
                                                     .arg(Piece->mPieceInfo->mFileName));
            return;
        }
        if (!lineNumbers.contains(lineNumber))
            lineNumbers << lineNumber;
    }

    if (lineNumbers.isEmpty()) {
        QMessageBox::information(this, title, tr("Select the part (or parts) you want to show in a callout first."));
        return;
    }

    std::sort(lineNumbers.begin(), lineNumbers.end());

    QStringList partLines;
    QString firstType;
    for (int lineNumber : lineNumbers) {
        const QString line = lpub->ldrawFile.readLine(modelName, lineNumber);
        QStringList argv;
        split(line, argv);
        if (argv.size() != 15 || argv[0] != "1") {
            QMessageBox::information(this, title, tr("Line %1 is not a part line:<br>%2").arg(lineNumber + 1).arg(line));
            return;
        }
        if (lineNumber < top.lineNumber || (bottom.lineNumber > top.lineNumber && lineNumber >= bottom.lineNumber)) {
            QMessageBox::information(this, title, tr("Part %1 was added in an earlier step. "
                                                     "Only parts added in the current step can be shown in a callout.").arg(argv[14]));
            return;
        }
        if (lpub->ldrawFile.isSubmodel(argv[14])) {
            QMessageBox::information(this, title, tr("%1 is a submodel. Use the submodel page menu "
                                                     "'Convert to Callout' for submodels.").arg(argv[14]));
            return;
        }
        QString reason;
        if (!partLineCanBeCalledOut(top, lineNumber, reason)) {
            QMessageBox::information(this, title, tr("Part %1 cannot be shown in a callout. %2").arg(argv[14], reason));
            return;
        }
        if (firstType.isEmpty())
            firstType = argv[14];
        partLines << line;
    }

    PartCalloutDialog dialog(partLines.size(), this);
    if (dialog.exec() != QDialog::Accepted)
        return;

    const bool pointer   = dialog.pointer();

    /* Create the callout submodel */

    const QString calloutName = uniquePartCalloutName(firstType);
    const QString description = partLines.size() == 1
        ? tr("Callout %1").arg(QFileInfo(firstType).completeBaseName())
        : tr("Callout %1 and %2 more").arg(QFileInfo(firstType).completeBaseName()).arg(partLines.size() - 1);

    QStringList contents;
    contents << QString("0 %1").arg(description)
             << QString("0 Name: %1").arg(calloutName)
             << QString("0 Author: %1").arg(Preferences::defaultAuthor.isEmpty() ? QString(VER_PRODUCTNAME_STR) : Preferences::defaultAuthor)
             << QLatin1String("0 !LDRAW_ORG Unofficial_Model")
             << QLatin1String("0 BFC CERTIFY CCW");
    contents << partLines
             << QLatin1String("0 STEP");

    /* Add the callout submodel to the loaded model (no save and reload:
       reloading means processing all pages again to set the build mod
       states, which is slow on a large model). */

    // A single LDR file has to become a multi-part file to hold the new submodel.
    QString subFilePath;
    if (!lpub->ldrawFile.isMpd()) {
        if (lpub->ldrawFile.getSubFilePath(lpub->ldrawFile.topLevelFile()).isEmpty())
            lpub->ldrawFile.setMpd(true);
        else
            subFilePath = QDir::toNativeSeparators(QFileInfo(Gui::getCurFile()).absolutePath() + "/" + calloutName);
    }

    QDateTime now = QDateTime::currentDateTime();
    lpub->ldrawFile.insert(calloutName,
                           contents,
                           now,
                           UNOFFICIAL_SUBMODEL,
                           false/*displayModel*/,
                           false/*generated*/,
                           false/*includeFile*/,
                           false/*dataFile*/,
                           subFilePath,
                           description);

    /* Replace the part lines in the step by the callout reference (bottom up).
       These edits are undoable; the end of the macro redraws this page only,
       like any other edit on the displayed page. */

    const int refLine = lineNumbers.first();
    beginMacro("createPartCallout");
    for (int i = lineNumbers.size() - 1; i > 0; --i)
        deleteLine(Where(modelName, modelIndex, lineNumbers.at(i)));
    replaceLine(Where(modelName, modelIndex, refLine), QString("1 16 0 0 0 1 0 0 0 1 0 0 0 1 %1").arg(calloutName));
    insertLine(Where(modelName, modelIndex, refLine + 1), QLatin1String("0 !LPUB CALLOUT END"));
    insertLine(Where(modelName, modelIndex, refLine), QLatin1String("0 !LPUB CALLOUT PLI PER_STEP FALSE"));
    insertLine(Where(modelName, modelIndex, refLine), QLatin1String("0 !LPUB CALLOUT BEGIN"));
    endMacro();

    emit messageSig(LOG_INFO, tr("Part callout %1 created for %2 part(s) at %3 line %4.")
                                 .arg(calloutName).arg(partLines.size()).arg(modelName).arg(refLine + 1));

    /* Add the pointer - the default tip is found by rendering the step */

    if (!pointer)
        return;

    Where calloutRef(modelName, refLine + 2);
    QStringList argv;
    split(lpub->ldrawFile.readLine(calloutRef.modelName, calloutRef.lineNumber), argv);
    if (argv.size() != 15 || argv[14].toLower() != calloutName.toLower()) {
        emit messageSig(LOG_WARNING, tr("Part callout reference not found at %1 line %2 - no pointer added.")
                                        .arg(modelName).arg(calloutRef.lineNumber + 1));
        return;
    }

    Step *step = lpub->currentStep;
    Meta meta = step && step->grandparent() ? step->grandparent()->meta : lpub->meta;
    meta.submodelStack << SubmodelStack(modelName, calloutRef.lineNumber, step ? step->stepNumber.number : 0);

    MetaItem mi;
    QString parentModel = modelName;
    QPointF offset = mi.defaultPointerTip(meta, parentModel, calloutRef.lineNumber, calloutName, 0, false);
    mi.beginMacro("addPartCalloutPointer");
    mi.appendMeta(calloutRef, QString("0 !LPUB CALLOUT POINTER CENTER 0 %1 %2 0 0 0 0 0 0 1")
                                  .arg(offset.x()).arg(offset.y()));
    mi.endMacro();
}
