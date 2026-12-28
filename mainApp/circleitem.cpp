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

#include "circleitem.h"

#include <QColorDialog>
#include <QCursor>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGraphicsSceneContextMenuEvent>
#include <QGraphicsSceneHoverEvent>
#include <QGraphicsSceneMouseEvent>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QPushButton>
#include <QtMath>

#include "commonmenus.h"
#include "declarations.h"
#include "lpub.h"
#include "resolution.h"

namespace {

const qreal kZValue     = GRABBER_ZVALUE_DEFAULT - 1.8; // above the callouts, below the icons
const qreal kMinInches  = 0.08;
const qreal kMaxInches  = 40.0;
const qreal kMmPerInch  = 25.4;

// Direction of the corner and side handles from the centre, clockwise from the top left
const int kDirections[8][2] = { {-1,-1}, {0,-1}, {1,-1}, {1,0}, {1,1}, {0,1}, {-1,1}, {-1,0} };

qreal pixels(qreal inches)
{
    return qreal(toPixels(float(inches), DPI));
}

qreal inches(qreal pixelCount)
{
    return pixelCount / pixels(1.0);
}

QPointF rotated(const QPointF &point, qreal degrees)
{
    return QTransform().rotate(degrees).map(point);
}

} // namespace

CircleItem::CircleItem(const InsertMeta &insertMeta, const QRectF &assemblyRect, QGraphicsItem *parent)
    : QGraphicsItem(parent)
    , meta(insertMeta)
    , assemblyRect(assemblyRect)
    , handleSize(pixels(0.1))
{
    const InsertData data = meta.value();
    extent    = QSizeF(pixels(qBound(kMinInches, qreal(data.circleSize[0]), kMaxInches)),
                       pixels(qBound(kMinInches, qreal(data.circleSize[1]), kMaxInches)));
    thickness = qMax(1.0, pixels(data.circleThickness));

    setPos(assemblyRect.x() + assemblyRect.width()  * qreal(data.offsets[0]),
           assemblyRect.y() + assemblyRect.height() * qreal(data.offsets[1]));
    setRotation(data.circleRotation);
    setFlag(QGraphicsItem::ItemIsSelectable, true);
    setFlag(QGraphicsItem::ItemIsMovable, true);
    setAcceptHoverEvents(true);
    setData(ObjectId, InsertPixmapObj);
    setZValue(kZValue);
    setToolTip(QObject::tr("Drag the line to move. Drag a side to make an oval, a corner to resize,\n"
                           "the round handle to turn. Right click for colour and thickness."));
}

QPointF CircleItem::handlePosition(int handle) const
{
    if (handle == TurnHandle)
        return QPointF(0.0, -(extent.height() + thickness) / 2.0 - handleSize * 2.5);
    return QPointF(kDirections[handle][0] * extent.width() / 2.0, kDirections[handle][1] * extent.height() / 2.0);
}

int CircleItem::handleAt(const QPointF &position) const
{
    if (! isSelected())
        return NoHandle;
    // the turn handle last: it is the only one that never overlaps the others
    for (int handle = 0; handle < HandleCount; ++handle) {
        const QPointF distance = position - handlePosition(handle);
        if (qAbs(distance.x()) <= handleSize * 0.7 && qAbs(distance.y()) <= handleSize * 0.7)
            return handle;
    }
    return NoHandle;
}

QRectF CircleItem::boundingRect() const
{
    // always with the handles, so that selecting does not change the size of the item
    const qreal margin = qMax(thickness, handleSize) / 2.0 + handleSize;
    QRectF rect(-extent.width() / 2.0, -extent.height() / 2.0, extent.width(), extent.height());
    rect.adjust(-margin, -margin, margin, margin);
    rect.setTop(qMin(rect.top(), handlePosition(TurnHandle).y() - handleSize));
    return rect;
}

QPainterPath CircleItem::shape() const
{
    // only the line: the parts inside the circle can still be clicked
    QPainterPath ellipse;
    ellipse.addEllipse(QPointF(0.0, 0.0), extent.width() / 2.0, extent.height() / 2.0);
    QPainterPathStroker stroker;
    stroker.setWidth(qMax(thickness, handleSize));
    QPainterPath path = stroker.createStroke(ellipse);
    path.setFillRule(Qt::WindingFill);
    if (isSelected()) {
        for (int handle = 0; handle < HandleCount; ++handle) {
            const QPointF position = handlePosition(handle);
            path.addRect(QRectF(position.x() - handleSize * 0.7, position.y() - handleSize * 0.7, handleSize * 1.4, handleSize * 1.4));
        }
    }
    return path;
}

void CircleItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(QPen(QColor(meta.value().circleColor), thickness));
    painter->setBrush(Qt::NoBrush);
    painter->drawEllipse(QPointF(0.0, 0.0), extent.width() / 2.0, extent.height() / 2.0);

    if (! isSelected())
        return;

    painter->setPen(QPen(Qt::black, 0, Qt::DashLine));
    painter->drawRect(QRectF(-extent.width() / 2.0, -extent.height() / 2.0, extent.width(), extent.height()));
    painter->drawLine(QPointF(0.0, -extent.height() / 2.0), handlePosition(TurnHandle));
    painter->setPen(QPen(Qt::white, 0));
    painter->setBrush(Qt::black);
    for (int handle = 0; handle < TurnHandle; ++handle) {
        const QPointF position = handlePosition(handle);
        painter->drawRect(QRectF(position.x() - handleSize / 2.0, position.y() - handleSize / 2.0, handleSize, handleSize));
    }
    painter->drawEllipse(handlePosition(TurnHandle), handleSize * 0.6, handleSize * 0.6);
}

void CircleItem::hoverMoveEvent(QGraphicsSceneHoverEvent *event)
{
    const int handle = handleAt(event->pos());
    if (handle == NoHandle) {
        setCursor(Qt::SizeAllCursor);
    } else if (handle == TurnHandle) {
        setCursor(Qt::PointingHandCursor);
    } else {
        // the arrow that is closest to the direction of the handle on the page
        const QPointF direction = rotated(QPointF(kDirections[handle][0], kDirections[handle][1]), rotation());
        const int octant = (qRound(qRadiansToDegrees(qAtan2(direction.y(), direction.x())) / 45.0) + 8) % 4;
        const Qt::CursorShape shapes[4] = { Qt::SizeHorCursor, Qt::SizeFDiagCursor, Qt::SizeVerCursor, Qt::SizeBDiagCursor };
        setCursor(shapes[octant]);
    }
    QGraphicsItem::hoverMoveEvent(event);
}

void CircleItem::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
    startPosition = pos();
    startExtent   = extent;
    dragged = event->button() == Qt::LeftButton ? handleAt(event->pos()) : int(NoHandle);
    if (dragged == NoHandle)
        QGraphicsItem::mousePressEvent(event);
    else
        event->accept();
}

void CircleItem::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
{
    if (dragged == NoHandle)
        QGraphicsItem::mouseMoveEvent(event);
    else
        dragHandle(event->scenePos(), event->modifiers() & Qt::ShiftModifier);
}

void CircleItem::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
    const bool resized = dragged != NoHandle;
    dragged = NoHandle;
    if (! resized)
        QGraphicsItem::mouseReleaseEvent(event);

    const InsertData data = meta.value();
    if (event->button() == Qt::LeftButton &&
        (pos() != startPosition || extent != startExtent || ! qFuzzyCompare(rotation() + 1.0, data.circleRotation + 1.0)))
        save(); // draws the page again, which deletes this item
}

void CircleItem::dragHandle(const QPointF &scenePosition, bool snap)
{
    if (dragged == TurnHandle) {
        const QPointF direction = scenePosition - startPosition;
        qreal degrees = qRadiansToDegrees(qAtan2(direction.y(), direction.x())) + 90.0;
        const qreal quarter = qRound(degrees / 90.0) * 90.0;
        if (snap)
            degrees = qRound(degrees / 15.0) * 15.0;
        else if (qAbs(degrees - quarter) < 3.0)
            degrees = quarter;
        setRotation(degrees < 0.0 ? degrees + 360.0 : degrees);
        return;
    }

    // The opposite side stays where it is
    const int     dx      = kDirections[dragged][0];
    const int     dy      = kDirections[dragged][1];
    const QPointF local   = rotated(scenePosition - startPosition, -rotation());
    const qreal   minimum = pixels(kMinInches);
    const qreal   maximum = pixels(kMaxInches);
    qreal width  = dx ? qBound(minimum, dx * local.x() + startExtent.width()  / 2.0, maximum) : startExtent.width();
    qreal height = dy ? qBound(minimum, dy * local.y() + startExtent.height() / 2.0, maximum) : startExtent.height();
    if (dx && dy) {
        const qreal scale = qMax(width / startExtent.width(), height / startExtent.height());
        width  = startExtent.width()  * scale;
        height = startExtent.height() * scale;
    }

    prepareGeometryChange();
    extent = QSizeF(width, height);
    setPos(startPosition + rotated(QPointF(dx * (width  - startExtent.width())  / 2.0,
                                           dy * (height - startExtent.height()) / 2.0), rotation()));
}

QVariant CircleItem::itemChange(GraphicsItemChange change, const QVariant &value)
{
    // keep the handles of the selected circle above the icons
    if (change == ItemSelectedHasChanged)
        setZValue(value.toBool() ? GRABBER_ZVALUE_DEFAULT : kZValue);
    return QGraphicsItem::itemChange(change, value);
}

void CircleItem::save()
{
    InsertData data     = meta.value();
    data.offsets[0]     = float((pos().x() - assemblyRect.x()) / assemblyRect.width());
    data.offsets[1]     = float((pos().y() - assemblyRect.y()) / assemblyRect.height());
    data.circleSize[0]  = float(inches(extent.width()));
    data.circleSize[1]  = float(inches(extent.height()));
    data.circleRotation = rotation();
    meta.setValue(data);
    changeInsertOffset(&meta);
}

bool CircleItem::editProperties(InsertData &data)
{
    QDialog dialog(gui);
    dialog.setWindowTitle(QObject::tr("Circle"));
    QFormLayout *layout = new QFormLayout(&dialog);

    QColor color(data.circleColor);
    QPushButton *colorButton = new QPushButton(&dialog);
    auto showColor = [&]() {
        QPixmap pixmap(48, 16);
        pixmap.fill(color);
        colorButton->setIcon(QIcon(pixmap));
        colorButton->setIconSize(pixmap.size());
        colorButton->setText(color.name());
    };
    showColor();
    QObject::connect(colorButton, &QPushButton::clicked, &dialog, [&]() {
        const QColor chosen = QColorDialog::getColor(color, &dialog, QObject::tr("Circle Colour"));
        if (chosen.isValid()) {
            color = chosen;
            showColor();
        }
    });
    layout->addRow(QObject::tr("Colour:"), colorButton);

    auto addSpin = [&](const QString &label, const QString &suffix, qreal minimum, qreal maximum, qreal step, qreal value) {
        QDoubleSpinBox *spin = new QDoubleSpinBox(&dialog);
        spin->setDecimals(1);
        spin->setRange(minimum, maximum);
        spin->setSingleStep(step);
        spin->setSuffix(suffix);
        spin->setValue(value);
        layout->addRow(label, spin);
        return spin;
    };
    const QString mm = QObject::tr(" mm");
    const qreal minimum = kMinInches * kMmPerInch;
    const qreal maximum = kMaxInches * kMmPerInch;
    QDoubleSpinBox *thicknessSpin = addSpin(QObject::tr("Line thickness:"), mm, 0.1, 25.0, 0.1, data.circleThickness * kMmPerInch);
    QDoubleSpinBox *widthSpin     = addSpin(QObject::tr("Width:"),  mm, minimum, maximum, 1.0, qreal(data.circleSize[0]) * kMmPerInch);
    QDoubleSpinBox *heightSpin    = addSpin(QObject::tr("Height:"), mm, minimum, maximum, 1.0, qreal(data.circleSize[1]) * kMmPerInch);
    QDoubleSpinBox *rotationSpin  = addSpin(QObject::tr("Rotation:"), QStringLiteral("\u00b0"), 0.0, 360.0, 5.0, data.circleRotation);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addRow(buttons);

    if (dialog.exec() != QDialog::Accepted)
        return false;

    data.circleColor     = color.name();
    data.circleThickness = thicknessSpin->value() / kMmPerInch;
    data.circleSize[0]   = float(widthSpin->value() / kMmPerInch);
    data.circleSize[1]   = float(heightSpin->value() / kMmPerInch);
    data.circleRotation  = rotationSpin->value();
    return true;
}

void CircleItem::contextMenuEvent(QGraphicsSceneContextMenuEvent *event)
{
    QMenu menu;
    QAction *editAction   = menu.addAction(QIcon(":/resources/circleicon.png"), QObject::tr("Change Circle Colour, Thickness And Size..."));
    QAction *deleteAction = lpub->getAct("deleteImageAction.1");
    commonMenus.addAction(deleteAction, menu, QObject::tr("Circle"));

    QAction *selectedAction = menu.exec(event->screenPos());
    if (! selectedAction)
        return;

    if (selectedAction == deleteAction) {
        deleteMeta(meta.here());
    } else if (selectedAction == editAction) {
        InsertData data = meta.value();
        if (editProperties(data)) {
            meta.setValue(data);
            changeInsertOffset(&meta);
        }
    }
}
