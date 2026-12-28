/****************************************************************************
**
** Copyright (C) 2007-2009 Kevin Clague. All rights reserved.
** Copyright (C) 2018 - 2025 Trevor SANDY. All rights reserved.
**
** This file may be used under the terms of the GNU General Public
** License version 2.0 as published by the Free Software Foundation
** and appearing in the file LICENSE.GPL included in the packaging of
** this file.  Please review the following information to ensure GNU
** General Public Licensing requirements will be met:
** http://www.trolltech.com/products/qt/opensource.html
**
** This file is provided AS IS with NO WARRANTY OF ANY KIND, INCLUDING THE
** WARRANTY OF DESIGN, MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE.
**
****************************************************************************/

#include "lpub.h"
#include "commands.h"
#include "editwindow.h"
#include "pairdialog.h"

#include "lc_view.h"
#include "lc_model.h"

QString Gui::topLevelFile()
{
  return lpub->ldrawFile.topLevelFile();
}

// undo/redo of a command that adds, changes or removes BUILD_MOD commands (not arrows)
static bool isBuildModActionMacro(const QString &text)
{
  return text.contains(QLatin1String("BuildMod")) && !text.startsWith(QLatin1String("BuildModArrow"));
}

/*
 * With build modifications enabled, an edit normally only needs the
 * displayed page to be rebuilt. An edit in a step before the displayed
 * page can change line numbers and build mod states the displayed page
 * depends on, so then all pages are cycled from the first page again.
 */
void Gui::noteBuildModEdit(const Where &here, bool insert)
{
  if (!Preferences::buildModEnabled || buildModEditBeforeDisplayedPage)
    return;

  // adding, changing or removing a BUILD_MOD command changes the build mod states of
  // the steps after it: rebuild from the first page (see cyclePageDisplay)
  if (!insert && lpub->ldrawFile.readLine(here.modelName, here.lineNumber).contains(QLatin1String("BUILD_MOD"))) {
    buildModEditBeforeDisplayedPage = true;
    return;
  }

  const int pageIndex = Gui::displayPageNum - 1;
  if (pageIndex < 0 || pageIndex >= Gui::topOfPages.size()) {
    buildModEditBeforeDisplayedPage = true;
    return;
  }

  // an inserted line goes before 'here', so it belongs to the step of the line above
  const Where &topOfPage = Gui::topOfPages.at(pageIndex);
  const int editLine = insert && here.lineNumber > 0 ? here.lineNumber - 1 : here.lineNumber;
  const int pageStepIndex = lpub->ldrawFile.getStepIndex(topOfPage.modelName, topOfPage.lineNumber);
  const int editStepIndex = lpub->ldrawFile.getStepIndex(here.modelName, editLine);

  if (pageStepIndex < 0 || editStepIndex < 0 || editStepIndex < pageStepIndex)
    buildModEditBeforeDisplayedPage = true;
}

void Gui::insertLine(const Where &here, const QString &line, QUndoCommand *parent)
{
  if (lpub->ldrawFile.contains(here.modelName)) {
    noteBuildModEdit(here, true/*insert*/);
    if (Preferences::buildModEnabled && line.contains(QLatin1String("BUILD_MOD")))
      buildModEditBeforeDisplayedPage = true;
    undoStack->push(new InsertLineCommand(&lpub->ldrawFile,here,line,parent));
  }
}

void Gui::appendLine(const Where &here, const QString &line, QUndoCommand *parent)
{
  if (lpub->ldrawFile.contains(here.modelName)) {
    noteBuildModEdit(here);
    undoStack->push(new AppendLineCommand(&lpub->ldrawFile,here,line,parent));
  }
}
      
void Gui::replaceLine(const Where &here, const QString &line, QUndoCommand *parent)
{
  if (lpub->ldrawFile.contains(here.modelName) &&
      here.lineNumber < lpub->ldrawFile.size(here.modelName)) {

    noteBuildModEdit(here);
    if (Preferences::buildModEnabled && line.contains(QLatin1String("BUILD_MOD")))
      buildModEditBeforeDisplayedPage = true;
    undoStack->push(new ReplaceLineCommand(&lpub->ldrawFile,here,line,parent));
  }
}

void Gui::deleteLine(const Where &here, QUndoCommand *parent)
{
  if (lpub->ldrawFile.contains(here.modelName) &&
      here.lineNumber < lpub->ldrawFile.size(here.modelName)) {
    noteBuildModEdit(here);
    undoStack->push(new DeleteLineCommand(&lpub->ldrawFile,here,parent));
  }
}

QString Gui::readLine(const Where &here)
{
  return lpub->ldrawFile.readLine(here.modelName,here.lineNumber);
}

void Gui::beginMacro(QString name)
{
  ++macroNesting;
  undoStack->beginMacro(name);
}

void Gui::endMacro()
{
  undoStack->endMacro();
  --macroNesting;
  if (macroNesting == 0) {
    if (!suspendFileDisplay)
      cyclePageDisplay(Gui::displayPageNum);
  }
}

void Gui::contentsChange(
  const QString &fileName,
        bool     isUndo,
        bool     isRedo,
        int      position,
        int      _charsRemoved,
  const QString &charsAdded)
{
  // Undo or redo the last 'commandEdit' and quit.
  // Do not push undo or redo content to the stack (ldrawFile)
  // as this content is already in the undo or redo command on the stack.
  if (isUndo && undoStack->undoText() == "commandEdit") {
      undoStack->undo();
      return;
  } else if (isRedo && undoStack->redoText() == "commandEdit") {
      undoStack->redo();
      return;
  }

  QString  charsRemoved;

  /* Calculate the characters removed from the LDrawFile */

  if (_charsRemoved && lpub->ldrawFile.contains(fileName)) {

    QString contents = lpub->ldrawFile.contents(fileName).join("\n");

    charsRemoved = contents.mid(position,_charsRemoved);
  }
  
  undoStack->push(new ContentsChangeCommand(&lpub->ldrawFile,
                                            fileName,
                                            position,
                                            charsRemoved,
                                            charsAdded));
}

void Gui::setBuildModClearStepKey(const QString &text)
{
    if (text.startsWith("BuildMod")) {
        buildModClearStepKey = text.split("|").last();
#ifdef QT_DEBUG_MODE
        emit messageSig(LOG_DEBUG, QString("BuildMod - reset images trigger: %1").arg(text));
#endif
    }
}

void Gui::undo()
{
  if (undoStack->undoText() == "commandEdit" && editWindow->updateEnabled()) {
      emit editWindow->triggerUndoSig();
      return;
  }
  if (Preferences::buildModEnabled)
    setUndoRedoBuildModAction();
  if (visualEditUndo) {
    lcView* ActiveView = GetActiveView();
    lcModel* ActiveModel = ActiveView ? ActiveView->GetActiveModel() : nullptr;
    if (ActiveModel)
      ActiveModel->UndoAction();
    clearVisualEditUndoRedoText();
    enableVisualBuildModActions();
  } else {
    const bool buildModUndo = Preferences::buildModEnabled && isBuildModActionMacro(undoStack->undoText());
    setBuildModClearStepKey(undoStack->undoText());
    if (undoStack->undoText() == "commandEdit")
      clearEditedModelImages();
    macroNesting++;
    undoStack->undo();
    macroNesting--;
    if (buildModUndo)
      Gui::buildModRebuildToPage(Gui::displayPageNum, true/*clearImages*/); // build mod states after the undone command changed
    else
      Gui::displayPage();
  }
}

void Gui::redo()
{
  // the editor has nothing to redo when the edit was undone here, after the page was updated
  if (undoStack->redoText() == "commandEdit" && !editWindow->updateEnabled() &&
      editWindow->textEdit()->document()->isRedoAvailable()) {
      emit editWindow->triggerRedoSig();
      return;
  }
  if (Preferences::buildModEnabled)
    setUndoRedoBuildModAction(false/*Undo*/);
  if (visualEditRedo) {
      lcView* ActiveView = GetActiveView();
      lcModel* ActiveModel = ActiveView ? ActiveView->GetActiveModel() : nullptr;
      if (ActiveModel)
          ActiveModel->RedoAction();
      clearVisualEditUndoRedoText();
      enableVisualBuildModActions();
  } else {
    const bool buildModRedo = Preferences::buildModEnabled && isBuildModActionMacro(undoStack->redoText());
    setBuildModClearStepKey(undoStack->redoText());
    if (undoStack->redoText() == "commandEdit")
      clearEditedModelImages();
    macroNesting++;
    undoStack->redo();
    macroNesting--;
    if (buildModRedo)
      Gui::buildModRebuildToPage(Gui::displayPageNum, true/*clearImages*/); // build mod states after the redone command changed
    else
      Gui::displayPage();
  }
}

void Gui::canRedoChanged(bool enabled)
{
  redoAct->setEnabled(enabled);
  if (!undoStack->redoText().isEmpty())
  {
    redoAct->setText(QString(tr("&Redo %1")).arg(undoStack->redoText()));
#ifdef __APPLE__
    redoAct->setStatusTip(tr("Redo %1").arg(undoStack->redoText()));
#else
    redoAct->setStatusTip(tr("Redo %1").arg(undoStack->redoText()));
#endif
  }
  else
  {
    redoAct->setText(tr("&Redo"));
#ifdef __APPLE__
    redoAct->setStatusTip(tr("Redo last change"));
#else
    redoAct->setStatusTip(tr("Redo last change"));
#endif
  }
}

void Gui::canUndoChanged(bool enabled)
{
  undoAct->setEnabled(enabled);
  if (!undoStack->undoText().isEmpty())
  {
    undoAct->setText(QString(tr("&Undo %1")).arg(undoStack->undoText()));
    undoAct->setStatusTip(tr("Undo %1").arg(undoStack->undoText()));
  }
  else
  {
    undoAct->setText(tr("&Undo"));
    undoAct->setStatusTip(tr("Undo last change"));
  }
}

void Gui::cleanChanged(bool cleanState)
{
  getAct("saveAct.1")->setDisabled(cleanState);
  if (cleanState)
      visualEditUndoRedoText.clear();
}

void Gui::scanPast(Where &topOfStep, const QRegularExpression &lineRx)
{
  const bool isScanPastGlobal = lineRx.pattern() == QStringLiteral(GLOBAL_META_RX);
  const bool onStepMeta = lpub->ldrawFile.readLine(topOfStep.modelName,topOfStep.lineNumber) == QStringLiteral("0 STEP");
  static QRegularExpression endRx;
  endRx.setPattern("^[1-5] |^0 ROTATION|^0 STEP$|^0 ROTSTEP");
  if (isScanPastGlobal) {
    if (onStepMeta)
      return;
    else
      endRx.setPattern("^[1-5] |^0 ROTATION|^0 STEP|^0 ROTSTEP|^0 !?LPUB MULTI_STEP BEGIN|^0 !?LPUB CALLOUT BEGIN|^0 !?LPUB INSERT");
  }
  Where walk    = onStepMeta ? topOfStep + 1 : topOfStep;
  Where lastPos = topOfStep;
  int  numLines = lpub->ldrawFile.size(walk.modelName);
  bool foundHeaderLine = false;
  bool isHeaderLine = false;
  auto isDescriptionLine = [&]()
  {
    if (!isScanPastGlobal || foundHeaderLine)
      return false;
    QString nextLine = lpub->ldrawFile.readLine(walk.modelName,walk.lineNumber+1);
    foundHeaderLine = isHeader(nextLine);
    return foundHeaderLine;
  };
  if (walk < numLines) {
    QString line = lpub->ldrawFile.readLine(walk.modelName,walk.lineNumber);
    if (isScanPastGlobal && line.contains(endRx))
      return;
    for ( ++walk; walk < numLines; ++walk) {
      line = lpub->ldrawFile.readLine(walk.modelName,walk.lineNumber);
      if (isScanPastGlobal) {
          isHeaderLine = isHeader(line);
          if (isHeaderLine)
              foundHeaderLine = true;
      }
      lastPos = line.contains(lineRx) || isHeaderLine || isDescriptionLine() ? walk : lastPos;
      if ( ! line.contains(lineRx) && ! isHeaderLine) {
        topOfStep = lastPos;
        if (line.contains(endRx)) {
            if (! isScanPastGlobal)
              ++topOfStep;
          break;
        }
      }
    }
  }
}

// special case - return specified capture group in result
bool Gui::stepContains(Where &here, const QRegularExpression &lineRx, QString &result, int capGrp, bool displayModel) {
    QRegularExpression rx = lineRx;
    bool found = Gui::stepContains(here,rx,displayModel);
    if (found && capGrp) {
        LDrawFile &ldrawFile = lpub->ldrawFile;
        const QString line = ldrawFile.readLine(here.modelName,here.lineNumber);
        result = rx.match(line).captured(capGrp).trimmed();
    }
    return found;
}

// True if the step at 'here' holds a bill of materials but no parts and no other command that
// makes a page. Such a step needs its own page, also without 0 !LPUB INSERT PAGE.
bool Gui::isBomOnlyStep(const Where &here)
{
    static const QRegularExpression stepRx("^0\\s+(?:STEP\\s*$|ROTSTEP|NOFILE|FILE\\s)");
    static const QRegularExpression otherRx("^[1-5]\\s+|^0\\s+!?LPUB\\s+(?:INSERT\\s+(?:PAGE|MODEL|DISPLAY_MODEL|COVER_PAGE)|MULTI_STEP|CALLOUT|NOSTEP|BUILD_MOD|PLI\\s+BEGIN|PART\\s+BEGIN)|^0\\s+BUFEXCHG");
    const int numLines = lpub->ldrawFile.size(here.modelName);
    for (int direction : {-1, 1}) {
        for (int i = here.lineNumber + direction; i >= 0 && i < numLines; i += direction) {
            const QString line = lpub->ldrawFile.readLine(here.modelName, i).trimmed();
            if (line.contains(stepRx))
                break;
            if (line.contains(otherRx))
                return false;
        }
    }
    return true;
}

// general case string
bool Gui::stepContains(Where &topOfStep, const QString &value)
{
    static QRegularExpression lineRx;
    lineRx.setPatternOptions(QRegularExpression::CaseInsensitiveOption);
    lineRx.setPattern(value);
    return Gui::stepContains(topOfStep, lineRx);
}

// general case regex
bool Gui::stepContains(Where &topOfStep, QRegularExpression &lineRx, bool displayModel)
{
  bool found = false;
  Where walk = topOfStep;
  LDrawFile &ldrawFile = lpub->ldrawFile;
  int  numLines = ldrawFile.size(walk.modelName);
  static QRegularExpression endRx;
  QRegularExpressionMatch match;
  endRx.setPattern("^0\\s+STEP$|^0\\s+ROTSTEP|^0\\s+!DATA");
  for (; walk < numLines; ++walk) {
    const QString line = ldrawFile.readLine(walk.modelName,walk.lineNumber);
    match = lineRx.match(line);
    if (displayModel) {
      if (match.hasMatch()) {
        // Can consolidate multiple illegal displayModel commands in a single Rx
        if ((found = match.captured(1).contains("BEGIN SUB"))) {
          topOfStep = walk;
        }
      }
    } else if ((found = match.hasMatch())) {
      topOfStep = walk;
    }
    if (found || line.contains(endRx)) {
      break;
    }
  }
  if (topOfStep.modelIndex == BM_INVALID_INDEX) {
    topOfStep.setModelIndex(ldrawFile.getSubmodelIndex(topOfStep.modelName));
  }
  return found;
}
