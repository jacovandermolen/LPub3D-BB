/****************************************************************************
**
** Copyright (C) 2019 - 2025 Trevor SANDY. All rights reserved.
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

/****************************************************************************
 *
 * This file implements a dialog displays an LDraw part selector.
 *
 * Please see lpub.h for an overall description of how the files in LPub3D
 * make up the LPub3D program.
 *
 ***************************************************************************/

#include <QScreen>
#include <QScopedPointer>
#include <QSettings>

#include "ldrawpartdialog.h"
#include "ui_ldrawpartdialog.h"
#include "lc_global.h"
#include "lc_mesh.h"
#include "pieceinf.h"
#include "lc_category.h"
#include "lc_library.h"
#include "lc_application.h"
#include "lc_partselectionwidget.h"

static const char *const SelectorSettings = "LDrawPartSelector";

LDrawPartDialog::LDrawPartDialog(
    const QString partKey,
    QWidget *parent) :
    QDialog(parent),
    ui(new Ui::LDrawPartDialog)
{
     ui->setupUi(this);

     setWindowTitle("LDraw Part Selector");

     int color = partKey.split(";").last().toInt();
     QString partType = partKey.split(";").first();

     QGridLayout* PartSelectorLayout = new QGridLayout(ui->colorFrame);
     PartSelectorLayout->setContentsMargins(0, 0, 0, 0);

     mPartSelectionWidget = new lcPartSelectionWidget(this);
     mPartSelectionWidget->SetColorIndex(lcGetColorIndex(color));
     PartSelectorLayout->addWidget(mPartSelectionWidget);

     PieceInfo* Info = mInitialPart = lcGetPiecesLibrary()->FindPiece(partType.toLatin1().constData(), nullptr, false, false);
     if (Info) {
         lcPiecesLibrary* Library = lcGetPiecesLibrary();
         size_t numCategories = gCategories.size();
         for (size_t categoryIndex = 0; categoryIndex < numCategories; categoryIndex++)
         {
             if (Library->PieceInCategory(Info, gCategories[categoryIndex].Keywords.constData())) {
                 mPartSelectionWidget->SetCategory(categoryIndex);
                 break;
             }
         }
     }

     setMinimumSize(40, 40);

     // Size, position and the split between categories and parts are kept between uses
     QSettings Settings;
     Settings.beginGroup(SelectorSettings);
     if (!restoreGeometry(Settings.value("Geometry").toByteArray())) {
         const QSize available = QGuiApplication::primaryScreen()->availableGeometry().size();
         resize(qMin(800, available.width() * 9 / 10), qMin(850, available.height() * 9 / 10));
     }
     if (!Settings.contains("PartSelectionSplitter"))
         Settings.setValue("PartSelectionSplitter", QVariant::fromValue(QList<int>({ height() / 4, height() * 3 / 4 })));
     mPartSelectionWidget->LoadState(Settings);
     Settings.endGroup();
}

LDrawPartDialog::~LDrawPartDialog()
{
  delete ui;
  delete mPartSelectionWidget;
}

PieceInfo* LDrawPartDialog::getLDrawPart(
        const QString partKey,
        QWidget *parent) {

    QScopedPointer<LDrawPartDialog> dialog(new LDrawPartDialog(partKey,parent));
    if (dialog->exec() == QDialog::Accepted)
      return dialog->mLDrawPart;
    return nullptr;
}

void LDrawPartDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    // Start at the part being replaced, so OK without a choice does not pick another part
    if (mInitialPart) {
        mPartSelectionWidget->SetCurrentPart(mInitialPart);
        mPartSelectionWidget->FocusPartFilterWidget();
    }
}

void LDrawPartDialog::done(int result)
{
    // OK, Cancel, Esc and the close button all end here
    QSettings Settings;
    Settings.beginGroup(SelectorSettings);
    Settings.setValue("Geometry", saveGeometry());
    mPartSelectionWidget->SaveState(Settings);
    Settings.endGroup();
    QDialog::done(result);
}

void LDrawPartDialog::accept()
{
   mLDrawPart = mPartSelectionWidget->GetCurrentPart();

  if (mLDrawPart) {
    QDialog::accept();
  } else {
      QDialog::reject();
    }
}

void LDrawPartDialog::cancel()
{
    QDialog::reject();
}
