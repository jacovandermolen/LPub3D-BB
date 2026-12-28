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

#ifndef STEPICONITEM_H
#define STEPICONITEM_H

#include <QRectF>

#include "resize.h"
#include "symbolicon.h"

class CsiItem;
class Page;
class StickerLeaderItem;
class StickerPointItem;

// A click, sticker or symbol icon (INSERT CLICK_ICON, STICKER_ICON, WARNING_ICON, INFO_ICON) on the page.
// The user can drag and resize it.
class StepIconItem : public InsertPixmapItem
{
public:
    StepIconItem(QPixmap &pixmap, const InsertMeta &meta, const QRectF &assemblyRect, QGraphicsItem *parent);

    void change() override;

    // Adds the icons and circles of all steps on the page. Call it after the steps are placed.
    static void addToPage(Page *page, QGraphicsItem *parent);

    // Add an icon or circle to the step of the assembly image. The position is in item coordinates.
    static void insertClickIcon(CsiItem *csiItem, const QPointF &position);
    static void insertStickerIcon(CsiItem *csiItem, const QPointF &position);
    static void insertSymbolIcon(CsiItem *csiItem, const QPointF &position, SymbolIcon::Symbol symbol);
    static void insertCircle(CsiItem *csiItem, const QPointF &position);

protected:
    void contextMenuEvent(QGraphicsSceneContextMenuEvent *event) override;

    QPointF toFraction(const QPointF &scenePoint) const;
    QPointF toScene(const float fraction[2]) const;

private:
    QRectF assemblyRect; // assembly image that the offsets refer to, in scene coordinates
};

// The sticker icon has a line to a dot on the place of the sticker. The dot can be dragged too.
class StickerIconItem : public StepIconItem
{
public:
    StickerIconItem(QPixmap &pixmap, const InsertMeta &meta, const QRectF &assemblyRect, QGraphicsItem *parent);
    ~StickerIconItem() override;

    void setScale(qreal x, qreal y) override;
    void updateLeader();
    void pointMoved(); // the user dropped the dot

protected:
    void contextMenuEvent(QGraphicsSceneContextMenuEvent *event) override;
    void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override;

private:
    friend class StickerLeaderItem;
    friend class StickerPointItem;
    StickerLeaderItem *leader;
    StickerPointItem  *point;
};

#endif // STEPICONITEM_H
