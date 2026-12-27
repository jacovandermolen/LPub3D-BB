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

#include "stepspacingitem.h"

#include <QCursor>
#include <QGraphicsScene>
#include <QGraphicsSceneContextMenuEvent>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>

#include "lpub.h"
#include "lpub_preferences.h"
#include "range.h"
#include "ranges.h"
#include "resolution.h"
#include "step.h"

namespace {

const qreal kGrabScreenPixels = 5.0;  // on both sides of the line, whatever the zoom
const float kMaxGrabInches    = 0.08f;
const qreal kMinDragPixels    = 2.0;  // so that a click changes nothing

// Above the dividers, so that a divider between two columns can be dragged too
const qreal kSpacingZValue    = DIVIDER_ZVALUE_DEFAULT + 0.5;

qreal maxGrabPixels()
{
    return qreal(kMaxGrabInches * resolution());
}

Step *firstStep(Range *range)
{
    for (AbstractRangeElement *element : range->list)
        if (Step *step = dynamic_cast<Step *>(element))
            return step;
    return nullptr;
}

QRectF rangeRect(const Range *range, int offsetX, int offsetY)
{
    return QRectF(offsetX + range->loc[XX], offsetY + range->loc[YY], range->size[XX], range->size[YY]);
}

} // namespace

StepSpacingItem::StepSpacingItem(Step *_step, const QRectF &before, const QRectF &after, int _axis, QGraphicsItem *parent)
    : QGraphicsItem(parent),
      step(_step),
      axis(_axis),
      distance(0.0),
      hovered(false),
      dragging(false)
{
    const QRectF both = before.united(after);
    if (axis == YY) {
        beforeEdge  = before.bottom();
        afterEdge   = after.top();
        lineStart   = both.left();
        lineEnd     = both.right();
        minDistance = before.top() - after.top();
    } else {
        beforeEdge  = before.right();
        afterEdge   = after.left();
        lineStart   = both.top();
        lineEnd     = both.bottom();
        minDistance = before.left() - after.left();
    }
    minDistance = qMin(minDistance, 0.0);

    positions << beforeEdge << afterEdge;
    if (axis == XX) // the divider line is between the columns
        positions << (beforeEdge + afterEdge) / 2.0;

    setData(ObjectId, UndefinedObj);
    setZValue(kSpacingZValue);
    setAcceptHoverEvents(true);
    setAcceptedMouseButtons(Qt::LeftButton);
    setCursor(axis == YY ? Qt::SplitVCursor : Qt::SplitHCursor);
    setToolTip(axis == YY ? QObject::tr("Drag to change the space between the steps - double-click to reset")
                          : QObject::tr("Drag to change the space between the columns - double-click to reset"));
}

void StepSpacingItem::addToGroup(Steps *steps, int offsetX, int offsetY, QGraphicsItem *parent)
{
    // Steps are placed along one axis, ranges (columns or rows of steps) along the other
    const int stepAxis  = steps->allocType() == Vertical ? YY : XX;
    const int rangeAxis = stepAxis == YY ? XX : YY;

    Range *previousRange = nullptr;
    for (AbstractStepsElement *rangeElement : steps->list) {
        Range *range = dynamic_cast<Range *>(rangeElement);
        if (!range)
            continue;

        const QRectF area = rangeRect(range, offsetX, offsetY);
        Step *first = firstStep(range);
        if (previousRange && first)
            new StepSpacingItem(first, rangeRect(previousRange, offsetX, offsetY), area, rangeAxis, parent);
        previousRange = range;

        QRectF before;
        for (AbstractRangeElement *element : range->list) {
            Step *step = dynamic_cast<Step *>(element);
            if (!step)
                continue;
            // the full width of the column, or height of the row
            QRectF stepArea = area;
            if (stepAxis == YY) {
                stepArea.setTop(area.top() + step->loc[YY]);
                stepArea.setHeight(step->size[YY]);
            } else {
                stepArea.setLeft(area.left() + step->loc[XX]);
                stepArea.setWidth(step->size[XX]);
            }
            if (step != first)
                new StepSpacingItem(step, before, stepArea, stepAxis, parent);
            before = stepArea;
        }
    }
}

QRectF StepSpacingItem::band(qreal position, qreal halfWidth) const
{
    return axis == YY ? QRectF(lineStart, position - halfWidth, lineEnd - lineStart, 2.0 * halfWidth)
                      : QRectF(position - halfWidth, lineStart, 2.0 * halfWidth, lineEnd - lineStart);
}

QRectF StepSpacingItem::boundingRect() const
{
    QRectF rect;
    for (const qreal position : positions)
        rect = rect.united(band(position, maxGrabPixels()));
    return dragging ? rect.united(band(afterEdge + distance, maxGrabPixels())) : rect;
}

QPainterPath StepSpacingItem::shape() const
{
    qreal scale = 1.0;
    if (scene() && !scene()->views().isEmpty())
        scale = scene()->views().first()->transform().m11();
    const qreal halfWidth = qMin(kGrabScreenPixels / qMax(scale, 0.01), maxGrabPixels());

    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    for (const qreal position : positions)
        path.addRect(band(position, halfWidth));
    return path;
}

void StepSpacingItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    if (!hovered && !dragging)
        return;

    const QColor lineColor(Preferences::sceneGuideColor);
    QPen pen(lineColor);
    pen.setCosmetic(true);
    pen.setWidth(dragging ? 2 : 1);
    pen.setStyle(Qt::DashLine);
    painter->setPen(pen);

    const qreal position = afterEdge + (dragging ? distance : 0.0);
    if (axis == YY)
        painter->drawLine(QPointF(lineStart, position), QPointF(lineEnd, position));
    else
        painter->drawLine(QPointF(position, lineStart), QPointF(position, lineEnd));
}

void StepSpacingItem::contextMenuEvent(QGraphicsSceneContextMenuEvent *event)
{
    event->ignore(); // the menu of the step or divider below this item
}

void StepSpacingItem::hoverEnterEvent(QGraphicsSceneHoverEvent *event)
{
    hovered = true;
    update();
    QGraphicsItem::hoverEnterEvent(event);
}

void StepSpacingItem::hoverLeaveEvent(QGraphicsSceneHoverEvent *event)
{
    hovered = false;
    update();
    QGraphicsItem::hoverLeaveEvent(event);
}

qreal StepSpacingItem::dragDistance(const QGraphicsSceneMouseEvent *event) const
{
    const QPointF moved = event->scenePos() - event->buttonDownScenePos(Qt::LeftButton);
    return qMax(axis == YY ? moved.y() : moved.x(), minDistance);
}

void StepSpacingItem::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
    prepareGeometryChange();
    distance = 0.0;
    dragging = true;
    event->accept();
}

void StepSpacingItem::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
{
    if (!dragging)
        return;
    prepareGeometryChange();
    distance = dragDistance(event);

    const bool  metric = resolutionType() == DPCM;
    const float inches = step->stepSpacing.valueInches(axis) + float(distance) / resolution();
    QToolTip::showText(event->screenPos(),
                       QObject::tr("Extra space: %1 %2")
                       .arg(double(metric ? inches2centimeters(inches) : inches), 0, 'f', 2)
                       .arg(metric ? QObject::tr("cm") : QObject::tr("in")));
}

void StepSpacingItem::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
    if (!dragging)
        return;
    prepareGeometryChange();
    distance = dragDistance(event);
    dragging = false;
    QToolTip::hideText();

    // This draws the page again, which deletes this item
    if (qAbs(distance) >= kMinDragPixels)
        setSpacing(step->stepSpacing.valueInches(axis) + float(distance) / resolution());
}

void StepSpacingItem::mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event)
{
    event->accept();
    if (!qFuzzyIsNull(step->stepSpacing.valueInches(axis)))
        setSpacing(0.0f);
}

void StepSpacingItem::setSpacing(float inches)
{
    UnitsMeta    spacing = step->stepSpacing;
    const Where &top     = step->topOfStep();
    const Where &bottom  = step->bottomOfStep();
    const Where  here    = spacing.here();
    spacing.setValueInches(axis, inches);

    const bool inStep = here.modelName == top.modelName &&
                        here.lineNumber >= top.lineNumber && here.lineNumber <= bottom.lineNumber;

    beginMacro("changeStepSpacing");
    if (inStep && qFuzzyIsNull(spacing.valueInches(XX)) && qFuzzyIsNull(spacing.valueInches(YY)))
        deleteMeta(here);
    else if (inStep)
        replaceMeta(here, spacing.format(spacing.pushed, spacing.global));
    else
        insertMeta(top + 1, spacing.format(true/*local*/, false/*global*/));
    endMacro();
}
