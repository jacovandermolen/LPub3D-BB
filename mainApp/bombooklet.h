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
 * Bill of materials in the style of the last pages of a LEGO booklet:
 *
 *   0 !LPUB BOM BOOKLET DISPLAY GLOBAL TRUE
 *
 * Every part has its picture, the count, the LEGO element number and the LDraw
 * number. The parts are sorted by color and then size, fill the page from top to
 * bottom and continue on the next bill of materials page. Pages are added when
 * the list needs them.
 */

#ifndef BOMBOOKLET_H
#define BOMBOOKLET_H

#include <QRectF>
#include "pli.h"

class Meta;
class Where;
class PageBackgroundItem;

// The count, the element number or the LDraw number below a part
class BookletTextItem : public PGraphicsTextItem
{
public:
  BookletTextItem(Pli *pli, PliPart *part, QString text, FontMeta *font, const QColor &color, const QString &description);
protected:
  void contextMenuEvent(QGraphicsSceneContextMenuEvent *event) override;
private:
  FontMeta *font;
  QString   description;
};

namespace BomBooklet
{
  // True if this bill of materials must be drawn in the booklet style. All pages use the
  // settings of the first bill of materials page, which are copied to meta.
  bool prepare(Meta &meta, const Where &insertBom);

  // The part of the page between the header text and the page number and progress bar
  QRectF contentArea(Meta &meta, PageBackgroundItem *page, int pageWidth, int pageHeight);

  // Add bill of materials pages when the current page is drawn
  void addPages(int pages);
}

#endif // BOMBOOKLET_H
