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
 * Header and footer text and the build progress bar on content pages.
 *
 * The header text is drawn in the page header band and the footer text in
 * the page footer band (the bands LPub3D already keeps free of steps, see
 * PAGE PAGE_HEADER SIZE and PAGE PAGE_FOOTER SIZE).
 *
 * The progress bar runs along the footer, next to the page number. A part
 * (default 4073 plate 1x1 round), rendered in 3D by the native renderer,
 * slides along the bar: on the first step page it is at the start, on the
 * last step page at the end. The rendered part image is cached in the
 * parts folder.
 *
 * Settings: right click the header/footer text, the progress bar or the
 * page, or Configuration > Build Instructions Setup > Page Setup > Header/Footer.
 */

#ifndef HEADERFOOTERITEMS_H
#define HEADERFOOTERITEMS_H

#include <QGraphicsTextItem>
#include <QGraphicsRectItem>
#include <QDialog>

class Page;
class Meta;
class MetaGui;
class PageBackgroundItem;
class PageNumberItem;
class PageHeaderFooterTextMeta;
class ProgressBarMeta;

class HeaderFooterTextItem : public QGraphicsTextItem
{
public:
  HeaderFooterTextItem(Page *page, bool header, QGraphicsItem *parent);
protected:
  void contextMenuEvent(QGraphicsSceneContextMenuEvent *event) override;
private:
  Page *page;
  bool  header;
};

class ProgressBarItem : public QGraphicsRectItem
{
public:
  ProgressBarItem(Page *page, const QRectF &rect, QGraphicsItem *parent);
protected:
  void contextMenuEvent(QGraphicsSceneContextMenuEvent *event) override;
private:
  Page *page;
};

class HeaderFooterDialog : public QDialog
{
  Q_OBJECT
public:
  HeaderFooterDialog(Meta &meta, QWidget *parent = nullptr);
  ~HeaderFooterDialog();
  static void getHeaderFooter(Meta &meta);
public slots:
  void accept() override;
private:
  Meta *meta;
  QList<MetaGui *> children;
};

namespace HeaderFooter
{
  // Add the header text, footer text and progress bar of a content page
  void addPageItems(Page *page,
                    PageBackgroundItem *pageBkGrndItem,
                    PageNumberItem *pageNumber,
                    int pageWidth,
                    int pageHeight);

  // Pages of the first and last step and the page count, known once all pages are counted
  void setStepPageRange(int firstStepPage, int lastStepPage, int totalPages);

  // Progress (0..1) of the given page number
  qreal pageProgress(int pageNumber);

  // Replace {model}, {page} and {pages} in a header or footer text
  QString expandText(const QString &text, int pageNumber);

  // Render (or take from the cache) the progress bar part image
  QString progressPartImage(Meta &meta);

  // The progress bar symbol: the image file (SYMBOL IMAGE) or the rendered part
  QString progressSymbolImage(Meta &meta);
}

#endif // HEADERFOOTERITEMS_H
