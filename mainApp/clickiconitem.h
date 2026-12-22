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

#ifndef CLICKICONITEM_H
#define CLICKICONITEM_H

#include <QRectF>

#include "resize.h"

class CsiItem;
class Page;

// The click icon (INSERT CLICK_ICON) on the page. The user can drag and resize it.
class ClickIconItem : public InsertPixmapItem
{
public:
    ClickIconItem(QPixmap &pixmap, const InsertMeta &meta, const QRectF &assemblyRect, QGraphicsItem *parent);

    void change() override;

    // Adds the click icons of all steps on the page. Call it after the steps are placed.
    static void addToPage(Page *page, QGraphicsItem *parent);

    // Adds a click icon to the step of the assembly image. The position is in item coordinates.
    static void insert(CsiItem *csiItem, const QPointF &position);

protected:
    void contextMenuEvent(QGraphicsSceneContextMenuEvent *event) override;

private:
    QRectF assemblyRect; // assembly image that the offsets refer to, in scene coordinates
};

#endif // CLICKICONITEM_H
