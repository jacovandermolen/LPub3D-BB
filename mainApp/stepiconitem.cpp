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

#include "stepiconitem.h"

#include <QAction>
#include <QActionGroup>
#include <QCursor>
#include <QGraphicsEllipseItem>
#include <QGraphicsLineItem>
#include <QGraphicsSceneContextMenuEvent>
#include <QGraphicsSceneMouseEvent>
#include <QInputDialog>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>

#include "circleitem.h"
#include "clickicon.h"
#include "commonmenus.h"
#include "csiitem.h"
#include "lpub.h"
#include "ranges.h"
#include "range.h"
#include "resolution.h"
#include "step.h"
#include "stickericon.h"

namespace {

const QColor kInk(0x1b, 0x2a, 0x34);
const int    kMaxNumberLength = 6;

// Above the callouts, but below the grabbers so that all of a grabber can be used
const qreal kIconZValue = GRABBER_ZVALUE_DEFAULT - 1.0;

bool isStepIcon(const InsertData &data)
{
    return data.type == InsertData::InsertClickIcon  || data.type == InsertData::InsertStickerIcon ||
           data.type == InsertData::InsertSymbolIcon || data.type == InsertData::InsertCircle;
}

// Without the half pixel that boundingRect() adds to selectable items
QRectF pixmapSceneRect(const QGraphicsPixmapItem *item)
{
    return item->mapRectToScene(QRectF(item->pixmap().rect()));
}

QList<Step *> stepsOf(const Steps *steps)
{
    QList<Step *> result;
    for (AbstractStepsElement *element : steps->list) {
        if (Range *range = dynamic_cast<Range *>(element)) {
            for (AbstractRangeElement *rangeElement : range->list) {
                if (Step *step = dynamic_cast<Step *>(rangeElement))
                    result.append(step);
            }
        }
    }
    return result;
}

// The step that holds the line: the last step in the same model that starts at or before it
Step *stepAt(const QList<Step *> &steps, const Where &here)
{
    Step *found = nullptr;
    for (Step *step : steps) {
        const Where top = step->topOfStep();
        if (top.modelName != here.modelName || top.lineNumber > here.lineNumber)
            continue;
        if (! found || top.lineNumber > found->topOfStep().lineNumber)
            found = step;
    }
    return found;
}

void addIcon(Page *page, Step *step, const InsertMeta &insert, QGraphicsItem *parent)
{
    InsertMeta meta = insert;
    const InsertData data = meta.value();
    if (! step || ! step->csiItem || ! isStepIcon(data))
        return;
    const QRectF assembly = pixmapSceneRect(step->csiItem);
    if (assembly.isEmpty())
        return;

    if (data.type == InsertData::InsertCircle) {
        new CircleItem(meta, assembly, parent); // the parent owns it
        return;
    }

    // the pixmaps are drawn at their final size, so that they are always sharp
    auto pixelWidth = [&data](qreal inches) {
        return qRound(toPixels(float(inches * qBound(0.1, data.picScale, 10.0)), DPI));
    };
    QPixmap pixmap;
    if (data.type == InsertData::InsertStickerIcon) {
        pixmap = StickerIcon::pixmap(StickerIcon::Style(data.iconStyle), data.stickerNumber, pixelWidth(StickerIcon::widthInches));
        page->addInsertPixmap(new StickerIconItem(pixmap, meta, assembly, parent));
        return;
    }
    if (data.type == InsertData::InsertSymbolIcon) {
        pixmap = SymbolIcon::pixmap(SymbolIcon::Symbol(data.iconStyle), pixelWidth(SymbolIcon::widthInches));
    } else {
        const ClickIcon::Style style = ClickIcon::Style(data.iconStyle);
        pixmap = ClickIcon::pixmap(style, pixelWidth(ClickIcon::widthInches(style)));
    }
    page->addInsertPixmap(new StepIconItem(pixmap, meta, assembly, parent));
}

void addCalloutIcons(Page *page, const QList<Step *> &steps, QGraphicsItem *parent)
{
    for (Step *step : steps) {
        for (Callout *callout : step->list) {
            const QList<Step *> calloutSteps = stepsOf(callout);
            for (Step *calloutStep : calloutSteps) {
                for (const InsertMeta &meta : calloutStep->inserts) {
                    // a step can also hold the inserts of the steps before it
                    if (stepAt(calloutSteps, InsertMeta(meta).here()) == calloutStep)
                        addIcon(page, calloutStep, meta, parent);
                }
            }
            addCalloutIcons(page, calloutSteps, parent);
        }
    }
}

// One more than the highest sticker number in the model
QString nextStickerNumber()
{
    static const QRegularExpression numberRx(QStringLiteral("^\\s*0\\s+!?LPUB\\s+INSERT\\s+STICKER_ICON\\b.*\\bNUMBER\\s+\"?(\\d+)\"?"));
    int highest = 0;
    const QStringList files = lpub->ldrawFile.subFileOrder();
    for (const QString &file : files) {
        const QStringList lines = lpub->ldrawFile.contents(file);
        for (const QString &line : lines) {
            const QRegularExpressionMatch match = numberRx.match(line);
            if (match.hasMatch())
                highest = qMax(highest, match.captured(1).toInt());
        }
    }
    return QString::number(highest + 1);
}

void insertIcon(CsiItem *csiItem, InsertData &data)
{
    InsertMeta meta;
    meta.preamble = QStringLiteral("0 !LPUB INSERT ");
    meta.setValue(data);

    Where top = csiItem->step->topOfStep();
    if (top.lineNumber == 0)
        csiItem->scanPastGlobal(top);
    csiItem->appendMeta(top, meta.format(false, false));
}

// Centres the icon on the position in the assembly image
void insertAt(CsiItem *csiItem, const QPointF &position, InsertData &data)
{
    const QSize size = csiItem->pixmap().size();
    if (size.isEmpty())
        return;
    data.offsets[0] = float(position.x() / size.width());
    data.offsets[1] = float(position.y() / size.height());
    insertIcon(csiItem, data);
}

QAction *addStyleAction(QMenu *menu, QActionGroup &group, const QPixmap &pixmap, const QString &text, int style, int current)
{
    QAction *action = menu->addAction(QIcon(pixmap), text);
    action->setCheckable(true);
    action->setChecked(style == current);
    action->setData(style);
    group.addAction(action);
    return action;
}

} // namespace

// The line from the sticker icon to the dot
class StickerLeaderItem : public QGraphicsLineItem
{
public:
    StickerLeaderItem(StickerIconItem *icon, QGraphicsItem *parent)
        : QGraphicsLineItem(parent)
        , icon(icon)
    {
        setPen(QPen(Qt::white, toPixels(0.034f, DPI), Qt::SolidLine, Qt::FlatCap));
        setAcceptedMouseButtons(Qt::NoButton);
        setZValue(kIconZValue - 0.5);
    }
    ~StickerLeaderItem() override
    {
        if (icon)
            icon->leader = nullptr;
    }
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *) override
    {
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(pen());
        painter->drawLine(line());
        painter->setPen(QPen(kInk, toPixels(0.016f, DPI), Qt::SolidLine, Qt::FlatCap));
        painter->drawLine(line());
    }

    StickerIconItem *icon;
};

// The dot on the place of the sticker
class StickerPointItem : public QGraphicsEllipseItem
{
public:
    StickerPointItem(StickerIconItem *icon, QGraphicsItem *parent)
        : QGraphicsEllipseItem(parent)
        , icon(icon)
    {
        const qreal radius = toPixels(0.04f, DPI);
        setRect(-radius, -radius, radius * 2.0, radius * 2.0);
        setPen(QPen(Qt::white, toPixels(0.012f, DPI)));
        setBrush(kInk);
        setFlag(QGraphicsItem::ItemIsMovable, true);
        setCursor(Qt::SizeAllCursor);
        setToolTip(QObject::tr("Place of the sticker - drag to move"));
        setZValue(kIconZValue + 0.5);
    }
    ~StickerPointItem() override
    {
        if (icon)
            icon->point = nullptr;
    }
    // easier to grab than the small dot itself
    QPainterPath shape() const override
    {
        QPainterPath path;
        path.addEllipse(boundingRect());
        return path;
    }
    QRectF boundingRect() const override
    {
        const qreal margin = rect().width() / 2.0;
        return rect().adjusted(-margin, -margin, margin, margin);
    }
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *) override
    {
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(pen());
        painter->setBrush(brush());
        painter->drawEllipse(rect());
    }

    StickerIconItem *icon;

protected:
    void mousePressEvent(QGraphicsSceneMouseEvent *event) override
    {
        pressed = pos();
        QGraphicsEllipseItem::mousePressEvent(event);
    }
    void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override
    {
        QGraphicsEllipseItem::mouseMoveEvent(event);
        if (icon)
            icon->updateLeader();
    }
    void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override
    {
        QGraphicsEllipseItem::mouseReleaseEvent(event);
        if (icon && event->button() == Qt::LeftButton && pos() != pressed)
            icon->pointMoved();
    }

private:
    QPointF pressed;
};

StepIconItem::StepIconItem(QPixmap &pixmap, const InsertMeta &meta, const QRectF &assemblyRect, QGraphicsItem *parent)
    : InsertPixmapItem(pixmap, meta, parent)
    , assemblyRect(assemblyRect)
{
    size[0] = pixmap.width();
    size[1] = pixmap.height();
    setZValue(kIconZValue);
    setToolTip(QObject::tr("Drag to move, drag a corner to resize, right click for more"));

    const InsertData data = this->meta.value();
    setPos(toScene(data.offsets) - QPointF(pixmap.width() / 2.0, pixmap.height() / 2.0));
}

QPointF StepIconItem::toFraction(const QPointF &scenePoint) const
{
    return QPointF((scenePoint.x() - assemblyRect.x()) / assemblyRect.width(),
                   (scenePoint.y() - assemblyRect.y()) / assemblyRect.height());
}

QPointF StepIconItem::toScene(const float fraction[2]) const
{
    return QPointF(assemblyRect.x() + assemblyRect.width()  * qreal(fraction[0]),
                   assemblyRect.y() + assemblyRect.height() * qreal(fraction[1]));
}

void StepIconItem::addToPage(Page *page, QGraphicsItem *parent)
{
    const QList<Step *> steps = stepsOf(page);
    for (const InsertMeta &meta : page->inserts)
        addIcon(page, stepAt(steps, InsertMeta(meta).here()), meta, parent);
    addCalloutIcons(page, steps, parent);
}

void StepIconItem::insertClickIcon(CsiItem *csiItem, const QPointF &position)
{
    InsertData data;
    data.type = InsertData::InsertClickIcon;
    insertAt(csiItem, position, data);
}

void StepIconItem::insertSymbolIcon(CsiItem *csiItem, const QPointF &position, SymbolIcon::Symbol symbol)
{
    InsertData data;
    data.type      = InsertData::InsertSymbolIcon;
    data.iconStyle = symbol;
    insertAt(csiItem, position, data);
}

void StepIconItem::insertCircle(CsiItem *csiItem, const QPointF &position)
{
    InsertData data;
    data.type = InsertData::InsertCircle;
    insertAt(csiItem, position, data);
}

void StepIconItem::insertStickerIcon(CsiItem *csiItem, const QPointF &position)
{
    const QSize size = csiItem->pixmap().size();
    if (size.isEmpty())
        return;

    // the icon goes above the place of the sticker, or below it at the top of the page
    qreal distance = toPixels(0.75f, DPI);
    if (csiItem->mapToScene(position).y() < distance + toPixels(float(StickerIcon::widthInches / 2.0), DPI))
        distance = -distance;

    InsertData data;
    data.type          = InsertData::InsertStickerIcon;
    data.stickerNumber = nextStickerNumber();
    data.iconPoint[0]  = float(position.x() / size.width());
    data.iconPoint[1]  = float(position.y() / size.height());
    data.offsets[0]    = data.iconPoint[0];
    data.offsets[1]    = float((position.y() - distance) / size.height());
    insertIcon(csiItem, data);
}

void StepIconItem::change()
{
    if (! isSelected() || ! (flags() & QGraphicsItem::ItemIsMovable) || ! (positionChanged || sizeChanged))
        return;

    InsertData data      = meta.value();
    const QPointF centre = toFraction(pixmapSceneRect(this).center());
    data.offsets[0]      = float(centre.x());
    data.offsets[1]      = float(centre.y());
    if (sizeChanged)
        data.picScale = qBound(0.1, data.picScale * oldScale, 10.0);

    meta.setValue(data);
    changeInsertOffset(&meta);
}

void StepIconItem::contextMenuEvent(QGraphicsSceneContextMenuEvent *event)
{
    InsertData data = meta.value();

    QMenu menu;
    if (data.type == InsertData::InsertSymbolIcon) {
        QAction *deleteAction = lpub->getAct("deleteImageAction.1");
        commonMenus.addAction(deleteAction, menu, data.iconStyle == SymbolIcon::Warning ? QObject::tr("Warning Icon")
                                                                                         : QObject::tr("Information Icon"));
        if (menu.exec(event->screenPos()) == deleteAction)
            deleteMeta(meta.here());
        return;
    }

    QMenu *styleMenu = menu.addMenu(QIcon(":/resources/clickicon.png"), QObject::tr("Click Icon Style"));
    QActionGroup group(styleMenu);
    addStyleAction(styleMenu, group, ClickIcon::pixmap(ClickIcon::Burst, 64), QObject::tr("Star With Word"), ClickIcon::Burst, data.iconStyle);
    addStyleAction(styleMenu, group, ClickIcon::pixmap(ClickIcon::Text, 64), QObject::tr("Word With Lines"), ClickIcon::Text, data.iconStyle);
    addStyleAction(styleMenu, group, ClickIcon::pixmap(ClickIcon::Rays, 64), QObject::tr("Lines Only"), ClickIcon::Rays, data.iconStyle);

    QAction *deleteAction = lpub->getAct("deleteImageAction.1");
    commonMenus.addAction(deleteAction, menu, QObject::tr("Click Icon"));

    QAction *selectedAction = menu.exec(event->screenPos());
    if (! selectedAction)
        return;

    if (selectedAction == deleteAction) {
        deleteMeta(meta.here());
    } else if (selectedAction->actionGroup() == &group) {
        data.iconStyle = selectedAction->data().toInt();
        meta.setValue(data);
        changeInsertOffset(&meta);
    }
}

StickerIconItem::StickerIconItem(QPixmap &pixmap, const InsertMeta &meta, const QRectF &assemblyRect, QGraphicsItem *parent)
    : StepIconItem(pixmap, meta, assemblyRect, parent)
    , leader(new StickerLeaderItem(this, parent))
    , point(new StickerPointItem(this, parent))
{
    const InsertData data = this->meta.value();
    point->setPos(toScene(data.iconPoint));
    updateLeader();
}

StickerIconItem::~StickerIconItem()
{
    if (leader) {
        leader->icon = nullptr;
        delete leader;
    }
    if (point) {
        point->icon = nullptr;
        delete point;
    }
}

void StickerIconItem::updateLeader()
{
    // the icon covers the start of the line
    if (leader && point)
        leader->setLine(QLineF(pixmapSceneRect(this).center(), point->pos()));
}

void StickerIconItem::setScale(qreal x, qreal y)
{
    StepIconItem::setScale(x, y);
    updateLeader();
}

void StickerIconItem::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
{
    StepIconItem::mouseMoveEvent(event);
    updateLeader();
}

void StickerIconItem::pointMoved()
{
    InsertData data     = meta.value();
    const QPointF place = toFraction(point->pos());
    data.iconPoint[0]   = float(place.x());
    data.iconPoint[1]   = float(place.y());
    meta.setValue(data);
    changeInsertOffset(&meta);
}

void StickerIconItem::contextMenuEvent(QGraphicsSceneContextMenuEvent *event)
{
    InsertData data = meta.value();

    QMenu menu;
    QAction *numberAction = menu.addAction(QIcon(":/resources/stickericon.png"), QObject::tr("Change Sticker Number..."));

    QMenu *styleMenu = menu.addMenu(QObject::tr("Sticker Icon Style"));
    QActionGroup group(styleMenu);
    addStyleAction(styleMenu, group, StickerIcon::pixmap(StickerIcon::Sheet, data.stickerNumber, 64), QObject::tr("On A Sheet"), StickerIcon::Sheet, data.iconStyle);
    addStyleAction(styleMenu, group, StickerIcon::pixmap(StickerIcon::Square, data.stickerNumber, 64), QObject::tr("Square"), StickerIcon::Square, data.iconStyle);
    addStyleAction(styleMenu, group, StickerIcon::pixmap(StickerIcon::Round, data.stickerNumber, 64), QObject::tr("Round"), StickerIcon::Round, data.iconStyle);

    QAction *deleteAction = lpub->getAct("deleteImageAction.1");
    commonMenus.addAction(deleteAction, menu, QObject::tr("Sticker Icon"));

    QAction *selectedAction = menu.exec(event->screenPos());
    if (! selectedAction)
        return;

    if (selectedAction == deleteAction) {
        deleteMeta(meta.here());
        return;
    }
    if (selectedAction == numberAction) {
        bool ok = false;
        QString number = QInputDialog::getText(gui, QObject::tr("Sticker Number"),
                                               QObject::tr("Number on the sticker icon (leave empty for no number):"),
                                               QLineEdit::Normal, data.stickerNumber, &ok);
        number = number.remove(QLatin1Char('"')).remove(QLatin1Char('\\')).simplified().left(kMaxNumberLength);
        if (! ok || number == data.stickerNumber)
            return;
        data.stickerNumber = number;
    } else if (selectedAction->actionGroup() == &group) {
        data.iconStyle = selectedAction->data().toInt();
    } else {
        return;
    }
    meta.setValue(data);
    changeInsertOffset(&meta);
}
