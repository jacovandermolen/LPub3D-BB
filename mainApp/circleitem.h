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

#ifndef CIRCLEITEM_H
#define CIRCLEITEM_H

#include <QGraphicsItem>
#include <QRectF>

#include "metaitem.h"

/*
 * A circle or oval around a place in the assembly image:
 *
 *   0 !LPUB INSERT CIRCLE COLOR <"#RRGGBB"> THICKNESS <decimal> SIZE <decimal width> <decimal height>
 *                         ROTATION <decimal degrees> OFFSET <decimal X> <decimal Y>
 *
 * THICKNESS and SIZE are in inches. OFFSET is the centre of the circle as a fraction of the
 * assembly image of the step that holds the line.
 *
 * A selected circle has handles: the corners keep the proportions, the sides make an oval and
 * the round handle above the circle turns it.
 */
class CircleItem : public QGraphicsItem, public MetaItem
{
public:
    CircleItem(const InsertMeta &meta, const QRectF &assemblyRect, QGraphicsItem *parent);

    QRectF boundingRect() const override;
    QPainterPath shape() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

protected:
    void contextMenuEvent(QGraphicsSceneContextMenuEvent *event) override;
    void hoverMoveEvent(QGraphicsSceneHoverEvent *event) override;
    void mousePressEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override;
    QVariant itemChange(GraphicsItemChange change, const QVariant &value) override;

private:
    enum { NoHandle = -1, TurnHandle = 8, HandleCount = 9 };

    QPointF handlePosition(int handle) const;
    int     handleAt(const QPointF &position) const;
    void    dragHandle(const QPointF &scenePosition, bool snap);
    bool    editProperties(InsertData &data);
    void    save();

    InsertMeta meta;
    QRectF     assemblyRect;
    QSizeF     extent;     // width and height of the circle in pixels
    qreal      thickness;  // pixels
    qreal      handleSize; // pixels
    int        dragged = NoHandle;

    // at the start of a drag
    QPointF    startPosition;
    QSizeF     startExtent;
};

#endif // CIRCLEITEM_H
