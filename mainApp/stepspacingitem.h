/****************************************************************************
**
** This file may be used under the terms of the GNU General Public
** License version 2.0 as published by the Free Software Foundation
** and appearing in the file LICENSE.GPL included in the packaging of
** this file.
**
** This file is provided AS IS with NO WARRANTY OF ANY KIND, INCLUDING THE
** WARRANTY OF DESIGN, MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE.
**
****************************************************************************/

#ifndef STEPSPACINGITEM_H
#define STEPSPACINGITEM_H

#include <QGraphicsItem>
#include <QList>

#include "metaitem.h"

class Step;
class Steps;

// The boundary between two steps, or two columns of steps, of a step group.
// The user drags it to change the space between them. That space is stored in
// MULTI_STEP STEP_SPACING of the step after the boundary.
class StepSpacingItem : public QGraphicsItem, public MetaItem
{
public:
    // before and after are the areas on both sides of the boundary, in the coordinates of parent.
    // axis is the direction to drag in: XX between columns, YY between rows.
    StepSpacingItem(Step *step, const QRectF &before, const QRectF &after, int axis, QGraphicsItem *parent);

    // Adds an item for every boundary of the step group. The offset is the position of the group.
    static void addToGroup(Steps *steps, int offsetX, int offsetY, QGraphicsItem *parent);

    QRectF boundingRect() const override;
    QPainterPath shape() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

protected:
    void contextMenuEvent(QGraphicsSceneContextMenuEvent *event) override;
    void hoverEnterEvent(QGraphicsSceneHoverEvent *event) override;
    void hoverLeaveEvent(QGraphicsSceneHoverEvent *event) override;
    void mousePressEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override;

private:
    qreal  dragDistance(const QGraphicsSceneMouseEvent *event) const;
    QRectF band(qreal position, qreal halfWidth) const;
    void   setSpacing(float inches);

    Step        *step;
    int          axis;
    qreal        beforeEdge; // end of the area before the boundary
    qreal        afterEdge;  // start of the area after the boundary
    qreal        lineStart;  // the ends of the line, along the other axis
    qreal        lineEnd;
    qreal        minDistance; // the step can not be dragged past the start of the area before it
    qreal        distance;
    bool         hovered;
    bool         dragging;
    QList<qreal> positions;  // where the item can be grabbed
};

#endif // STEPSPACINGITEM_H
