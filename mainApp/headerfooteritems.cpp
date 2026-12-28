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

#include "headerfooteritems.h"

#include <QGraphicsSceneContextMenuEvent>
#include <QGraphicsPixmapItem>
#include <QDialogButtonBox>
#include <QVBoxLayout>
#include <QGroupBox>
#include <QMenu>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QTextStream>
#include <QPainterPath>
#include <QBrush>
#include <QPen>
#include <QDate>
#include <QLocale>

#include "lpub.h"
#include "lpub_object.h"
#include "ranges.h"
#include "step.h"
#include "meta.h"
#include "metagui.h"
#include "metaitem.h"
#include "color.h"
#include "paths.h"
#include "render.h"
#include "resolution.h"
#include "numberitem.h"
#include "pagebackgrounditem.h"
#include "declarations.h"
#include "lc_application.h"
#include "ldrawfiles.h"
#include "lpub_preferences.h"
#include "version.h"

namespace
{
  int sFirstStepPage = -1;
  int sLastStepPage  = -1;
  int sTotalPages    = -1;

  const QString settingsText()
  {
    return QObject::tr("Header, Footer and Progress Bar...");
  }

  bool runSettingsMenu(QGraphicsSceneContextMenuEvent *event, Page *page)
  {
    QMenu menu;
    QAction *settingsAction = menu.addAction(settingsText());
    QAction *selectedAction = menu.exec(event->screenPos());
    if (selectedAction == settingsAction && page) {
      HeaderFooterDialog::getHeaderFooter(page->meta);
      return true;
    }
    return false;
  }
}

/*
 * Header / footer text
 */

HeaderFooterTextItem::HeaderFooterTextItem(Page *_page, bool _header, QGraphicsItem *parent)
  : QGraphicsTextItem(parent), page(_page), header(_header)
{
  PageHeaderFooterTextMeta &meta = header ? page->meta.LPub.page.headerText : page->meta.LPub.page.footerText;
  QFont font;
  font.fromString(meta.font.valueFoo());
  setFont(font);
  setDefaultTextColor(LDrawColor::color(meta.color.value()));
  setPlainText(HeaderFooter::expandText(meta.content.value(), Gui::stepPageNum));
  setToolTip(header ? QObject::tr("Header text - right-click to modify")
                    : QObject::tr("Footer text - right-click to modify"));
  setFlag(QGraphicsItem::ItemIsSelectable, false);
  setFlag(QGraphicsItem::ItemIsMovable, false);
  setData(ObjectId, PageBackgroundObj);
  setZValue(PAGEATTRIBUTETEXT_ZVALUE_DEFAULT);
}

void HeaderFooterTextItem::contextMenuEvent(QGraphicsSceneContextMenuEvent *event)
{
  runSettingsMenu(event, page);
}

/*
 * Progress bar
 */

ProgressBarItem::ProgressBarItem(Page *_page, const QRectF &rect, QGraphicsItem *parent)
  : QGraphicsRectItem(rect, parent), page(_page)
{
  setPen(Qt::NoPen);
  setBrush(Qt::NoBrush);
  setToolTip(QObject::tr("Build progress bar - right-click to modify"));
  setFlag(QGraphicsItem::ItemIsSelectable, false);
  setFlag(QGraphicsItem::ItemIsMovable, false);
  setData(ObjectId, PageBackgroundObj);
  setZValue(PAGEATTRIBUTETEXT_ZVALUE_DEFAULT);
}

void ProgressBarItem::contextMenuEvent(QGraphicsSceneContextMenuEvent *event)
{
  runSettingsMenu(event, page);
}

/*
 * Settings dialog
 */

HeaderFooterDialog::HeaderFooterDialog(Meta &_meta, QWidget *parent)
  : QDialog(parent)
{
  meta = new Meta;
  *meta = _meta;

  setWindowTitle(tr("Header, Footer and Progress Bar"));

  QVBoxLayout *layout = new QVBoxLayout(this);
  setLayout(layout);

  QGroupBox *box = new QGroupBox(tr("Header Text"));
  layout->addWidget(box);
  children.append(new PageHeaderFooterTextGui(&meta->LPub.page.headerText, box));

  box = new QGroupBox(tr("Footer Text"));
  layout->addWidget(box);
  children.append(new PageHeaderFooterTextGui(&meta->LPub.page.footerText, box));

  box = new QGroupBox(tr("Progress Bar"));
  layout->addWidget(box);
  children.append(new ProgressBarGui(&meta->LPub.page.progressBar, box));

  QDialogButtonBox *buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
  connect(buttonBox, SIGNAL(accepted()), this, SLOT(accept()));
  connect(buttonBox, SIGNAL(rejected()), this, SLOT(reject()));
  layout->addWidget(buttonBox);

  setModal(true);
  setMinimumWidth(520);
}

HeaderFooterDialog::~HeaderFooterDialog()
{
  delete meta;
}

void HeaderFooterDialog::getHeaderFooter(Meta &meta)
{
  HeaderFooterDialog dialog(meta, gui);
  dialog.exec();
}

void HeaderFooterDialog::accept()
{
  MetaItem mi;
  QString topLevelFile = lpub->ldrawFile.topLevelFile();
  bool modified = false;
  for (MetaGui *child : children)
    modified |= child->modified;
  if (modified) {
    mi.beginMacro("HeaderFooter");
    for (MetaGui *child : children)
      child->apply(topLevelFile);
    mi.setSuspendFileDisplayFlag(false);
    mi.endMacro();
  }
  QDialog::accept();
}

/*
 * Page items
 */

void HeaderFooter::setStepPageRange(int firstStepPage, int lastStepPage, int totalPages)
{
  if (totalPages > 0)
    sTotalPages = totalPages;
  if (firstStepPage > 0 && lastStepPage >= firstStepPage) {
    sFirstStepPage = firstStepPage;
    sLastStepPage  = lastStepPage;
  }
}

qreal HeaderFooter::pageProgress(int pageNumber)
{
  // The step page range is counted in pages of the document (cover pages
  // included), like Gui::displayPageNum, the page being drawn.
  if (sFirstStepPage > 0 && sLastStepPage > sFirstStepPage && Gui::displayPageNum > 0)
    return qBound(0.0, qreal(Gui::displayPageNum - sFirstStepPage) / qreal(sLastStepPage - sFirstStepPage), 1.0);

  const int first = 1 + Gui::pa;
  const int last  = Gui::maxPages;
  if (last <= first)
    return 0.0;
  return qBound(0.0, qreal(pageNumber - first) / qreal(last - first), 1.0);
}

QString HeaderFooter::expandText(const QString &text, int pageNumber)
{
  // {pages}: the number printed on the last instruction page
  int pages = qMax(sTotalPages, Gui::maxPages);
  if (sLastStepPage > 0 && Gui::displayPageNum > 0)
    pages = sLastStepPage - (Gui::displayPageNum - Gui::stepPageNum);

  QString result = text;
  result.replace(QLatin1String("\\n"), QLatin1String("\n"));
  if (result.contains(QLatin1String("{model}"))) {
    // The model title: the first line of the main model, as typed (with capitals)
    QString model = lpub->ldrawFile.description(lpub->ldrawFile.topLevelFile()).trimmed();
    if (model.isEmpty())
      model = QFileInfo(Gui::getCurFile()).completeBaseName();
    result.replace(QLatin1String("{model}"), model);
  }
  if (result.contains(QLatin1String("{file}")))
    result.replace(QLatin1String("{file}"), QFileInfo(Gui::getCurFile()).completeBaseName());
  if (result.contains(QLatin1String("{author}"))) {
    QString author = LDrawFile::_author.trimmed();
    if (author.isEmpty() || author == QLatin1String(VER_PRODUCTNAME_STR))
      author = Preferences::defaultAuthor;
    result.replace(QLatin1String("{author}"), author);
  }
  if (result.contains(QLatin1String("{date}")))
    result.replace(QLatin1String("{date}"), QLocale().toString(QDate::currentDate(), QLocale::ShortFormat));
  result.replace(QLatin1String("{year}"), QString::number(QDate::currentDate().year()));
  result.replace(QLatin1String("{page}"), QString::number(pageNumber));
  result.replace(QLatin1String("{pages}"), QString::number(qMax(pages, pageNumber)));
  return result;
}

QString HeaderFooter::progressSymbolImage(Meta &meta)
{
  ProgressBarMeta &pb = meta.LPub.page.progressBar;
  if (pb.symbol.value().compare(QLatin1String("IMAGE"), Qt::CaseInsensitive) == 0) {
    QString file = pb.image.value().trimmed();
    if (!file.isEmpty()) {
      // A relative path is relative to the model folder
      QFileInfo info(file);
      if (info.isRelative())
        info = QFileInfo(QFileInfo(Gui::getCurFile()).absolutePath() + QDir::separator() + file);
      if (info.isFile())
        return info.absoluteFilePath();
      emit gui->messageSig(LOG_ERROR, QObject::tr("Progress bar image %1 not found; the part is shown instead.").arg(file));
    }
  }
  return progressPartImage(meta);
}

QString HeaderFooter::progressPartImage(Meta &meta)
{
  ProgressBarMeta &pb = meta.LPub.page.progressBar;

  QString part = pb.part.value().trimmed();
  if (part.isEmpty())
    return QString();
  if (QFileInfo(part).suffix().isEmpty())
    part += QLatin1String(".dat");

  PliMeta &pliMeta = meta.LPub.pli;
  StudStyleMeta* ssm = meta.LPub.studStyle.value() ? &meta.LPub.studStyle : &pliMeta.studStyle;
  AutoEdgeColorMeta* aecm = meta.LPub.autoEdgeColor.enable.value() ? &meta.LPub.autoEdgeColor : &pliMeta.autoEdgeColor;
  HighContrastColorMeta* hccm = meta.LPub.studStyle.value() ? &meta.LPub.highContrast : &pliMeta.highContrast;

  const QString baseName = QFileInfo(part).completeBaseName();
  const QString key = QString("progressbar_%1_%2_%3_%4_%5")
                          .arg(baseName)
                          .arg(pb.partColor.value())
                          .arg(ssm->value())
                          .arg(double(pliMeta.cameraAngles.value(0)))
                          .arg(double(pliMeta.cameraAngles.value(1)));
  const QString partsDir = QDir::currentPath() + QDir::separator() + Paths::partsDir;
  const QString imageName = QDir::toNativeSeparators(partsDir + QDir::separator() + key + ".png");

  if (QFileInfo(imageName).isFile())
    return imageName;

  QDir().mkpath(partsDir);
  const QString tmpDir = QDir::currentPath() + QDir::separator() + Paths::tmpDir;
  QDir().mkpath(tmpDir);
  const QString ldrName = QDir::toNativeSeparators(tmpDir + QDir::separator() + "progressbar.ldr");

  QFile file(ldrName);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
    emit gui->messageSig(LOG_ERROR, QObject::tr("Cannot write progress bar part file %1.").arg(ldrName));
    return QString();
  }
  QTextStream out(&file);
  out << "0 Progress bar part" << lpub_endl;
  out << "0 Name: progressbar.ldr" << lpub_endl;
  out << QString("1 %1 0 0 0 1 0 0 0 1 0 0 0 1 %2").arg(pb.partColor.value()).arg(part) << lpub_endl;
  file.close();

  // Render large; the page item scales the image down to the part size
  const float modelScale = 8.0f;

  NativeOptions options;
  options.ViewerStepKey  = QLatin1String("progressbar");
  options.ImageType      = Options::PLI;
  options.InputFileName  = ldrName;
  options.OutputFileName = imageName;
  options.ImageFileName  = imageName;
  options.PageWidth      = 1200;
  options.PageHeight     = 1200;
  options.ImageWidth     = options.PageWidth;
  options.ImageHeight    = options.PageHeight;
  options.CameraDistance = Render::ViewerCameraDistance(meta, modelScale);
  options.ModelScale     = modelScale;
  options.FoV            = pliMeta.cameraFoV.value();
  options.ZNear          = pliMeta.cameraZNear.value();
  options.ZFar           = pliMeta.cameraZFar.value();
  options.Latitude       = pliMeta.cameraAngles.value(0);
  options.Longitude      = pliMeta.cameraAngles.value(1);
  options.IsOrtho        = pliMeta.isOrtho.value();
  options.LineWidth      = lcGetPreferences().mLineWidth;
  options.Resolution     = resolution();
  options.AutoEdgeColor  = aecm->enable.value();
  options.EdgeContrast   = aecm->contrast.value();
  options.EdgeSaturation = aecm->saturation.value();
  options.StudStyle      = ssm->value();
  options.LightDarkIndex = hccm->lightDarkIndex.value();
  options.StudCylinderColor = hccm->studCylinderColor.value();
  options.StudCylinderColorEnabled = hccm->studCylinderColorEnabled.value();
  options.PartEdgeColor  = hccm->partEdgeColor.value();
  options.PartEdgeColorEnabled = hccm->partEdgeColorEnabled.value();
  options.BlackEdgeColor = hccm->blackEdgeColor.value();
  options.BlackEdgeColorEnabled = hccm->blackEdgeColorEnabled.value();
  options.DarkEdgeColor  = hccm->darkEdgeColor.value();
  options.DarkEdgeColorEnabled = hccm->darkEdgeColorEnabled.value();
  options.DDF            = meta.LPub.cameraDDF.value();

  emit gui->messageSig(LOG_INFO_STATUS, QObject::tr("Render progress bar part %1...").arg(part));

  const bool rendered = Render::RenderNativeImage(&options);

  // Rendering replaced the Visual Editor project: load the current step again
  if (Preferences::modeGUI && !Gui::exporting() && lpub->currentStep && lpub->currentStep->viewerOptions)
    lpub->currentStep->loadTheViewer();

  if (!rendered || !QFileInfo(imageName).isFile()) {
    emit gui->messageSig(LOG_ERROR, QObject::tr("Could not render progress bar part %1.").arg(part));
    return QString();
  }

  return imageName;
}

void HeaderFooter::addPageItems(
  Page               *page,
  PageBackgroundItem *pageBkGrndItem,
  PageNumberItem     *pageNumber,
  int                 pW,
  int                 pH)
{
  if (!page || page->coverPage)
    return;

  PageMeta &pageMeta = page->meta.LPub.page;

  const int marginX = int(pageMeta.margin.valuePixels(XX));
  const int marginY = int(pageMeta.margin.valuePixels(YY));
  const int headerH = int(pageMeta.pageHeader.size.valuePixels(YY));
  const int footerH = int(pageMeta.pageFooter.size.valuePixels(YY));
  const qreal left  = marginX;
  const qreal right = pW - marginX;
  const qreal footerTop = pH - marginY - footerH;
  const qreal res   = qreal(resolution());

  auto placeText = [&](HeaderFooterTextItem *item, const QString &alignment, qreal centerY)
  {
    const QRectF bounds = item->boundingRect();
    qreal x = left + (right - left - bounds.width()) / 2;
    if (alignment.compare(QLatin1String("LEFT"), Qt::CaseInsensitive) == 0)
      x = left;
    else if (alignment.compare(QLatin1String("RIGHT"), Qt::CaseInsensitive) == 0)
      x = right - bounds.width();
    item->setPos(x, centerY - bounds.height() / 2);
  };

  // Header text
  if (pageMeta.headerText.display.value() && !pageMeta.headerText.content.value().isEmpty()) {
    HeaderFooterTextItem *item = new HeaderFooterTextItem(page, true, pageBkGrndItem);
    placeText(item, pageMeta.headerText.alignment.value(), marginY + headerH / 2.0);
  }

  // Progress bar
  ProgressBarMeta &pb = pageMeta.progressBar;
  qreal barCenterY = footerTop + footerH / 2.0;
  qreal barTop     = -1;
  if (pb.display.value()) {
    qreal barLeft  = left;
    qreal barRight = right;
    const qreal partSize  = qMax(qreal(4), qreal(pb.partSize.value()) * res);
    const qreal thickness = qMax(qreal(1), qreal(pb.thickness.value()) * res);
    const qreal gap       = qMax(partSize / 2, 0.1 * res);

    // Keep the bar on the same line as the page number, but clear of it
    if (pageNumber && pageNumber->isVisible()) {
      const QRectF pn(pageNumber->pos(), QSizeF(pageNumber->size[XX], pageNumber->size[YY]));
      if (pn.center().y() > pH / 2.0) {
        barCenterY = pn.center().y();
        if (pn.center().x() > pW / 2.0)
          barRight = qMin(barRight, pn.left() - gap);
        else
          barLeft  = qMax(barLeft, pn.right() + gap);
      }
    }

    if (barRight - barLeft > partSize * 2) {
      // Symbol: a rendered part, or an image file chosen by the user
      QPixmap partPixmap;
      const QString image = HeaderFooter::progressSymbolImage(page->meta);
      if (!image.isEmpty()) {
        QImage partImage(image);
        if (!partImage.isNull())
          partPixmap = QPixmap::fromImage(partImage.scaled(int(partSize * 4), int(partSize),
                                                           Qt::KeepAspectRatio, Qt::SmoothTransformation));
      }
      const qreal partW = partPixmap.isNull() ? partSize : partPixmap.width();
      const qreal partH = partPixmap.isNull() ? partSize : partPixmap.height();

      const qreal itemTop = barCenterY - qMax(partH, thickness) / 2;
      const QRectF itemRect(barLeft, itemTop, barRight - barLeft, qMax(partH, thickness));
      ProgressBarItem *bar = new ProgressBarItem(page, itemRect, pageBkGrndItem);
      barTop = itemTop;

      // The part centre moves from the start to the end of the bar
      const qreal progress = HeaderFooter::pageProgress(Gui::stepPageNum);
      const qreal x0 = barLeft + partW / 2;
      const qreal x1 = barRight - partW / 2;
      const qreal partX = x0 + (x1 - x0) * progress;

      const QRectF track(barLeft, barCenterY - thickness / 2, barRight - barLeft, thickness);
      QGraphicsPathItem *trackItem = new QGraphicsPathItem(bar);
      QPainterPath trackPath;
      trackPath.addRoundedRect(track, thickness / 2, thickness / 2);
      trackItem->setPath(trackPath);
      trackItem->setPen(Qt::NoPen);
      trackItem->setBrush(LDrawColor::color(pb.barColor.value()));

      const QRectF filled(barLeft, track.top(), qMax(thickness, partX - barLeft), thickness);
      QGraphicsPathItem *fillItem = new QGraphicsPathItem(bar);
      QPainterPath fillPath;
      fillPath.addRoundedRect(filled, thickness / 2, thickness / 2);
      fillItem->setPath(fillPath);
      fillItem->setPen(Qt::NoPen);
      fillItem->setBrush(LDrawColor::color(pb.fillColor.value()));

      if (!partPixmap.isNull()) {
        QGraphicsPixmapItem *partItem = new QGraphicsPixmapItem(partPixmap, bar);
        partItem->setTransformationMode(Qt::SmoothTransformation);
        partItem->setPos(partX - partW / 2, barCenterY - partH / 2);
      } else {
        // No part image: draw a simple round marker
        QGraphicsEllipseItem *marker = new QGraphicsEllipseItem(partX - partW / 2, barCenterY - partH / 2, partW, partH, bar);
        marker->setPen(QPen(LDrawColor::color(pb.fillColor.value()).darker(150), qMax(qreal(1), thickness / 3)));
        marker->setBrush(LDrawColor::color(QString::number(pb.partColor.value())));
      }
    }
  }

  // Footer text: above the progress bar, or in the middle of the footer band
  if (pageMeta.footerText.display.value() && !pageMeta.footerText.content.value().isEmpty()) {
    HeaderFooterTextItem *item = new HeaderFooterTextItem(page, false, pageBkGrndItem);
    qreal centerY = footerTop + footerH / 2.0;
    if (barTop >= 0)
      centerY = barTop - item->boundingRect().height() / 2;
    placeText(item, pageMeta.footerText.alignment.value(), centerY);
  }
}
