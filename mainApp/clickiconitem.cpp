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

#include "clickiconitem.h"

#include <QAction>
#include <QActionGroup>
#include <QGraphicsSceneContextMenuEvent>
#include <QMenu>

#include "clickicon.h"
#include "commonmenus.h"
#include "csiitem.h"
#include "lpub.h"
#include "ranges.h"
#include "range.h"
#include "resolution.h"
#include "step.h"

namespace {

// Without the half pixel that boundingRect() adds to selectable items
QRectF pixmapSceneRect(const QGraphicsPixmapItem *item)
{
    return item->mapRectToScene(QRectF(item->pixmap().rect()));
}

// The step that holds the line: the last step in the same model that starts at or before it
CsiItem *assemblyAt(Page *page, const Where &here)
{
    Step *found = nullptr;
    for (AbstractStepsElement *element : page->list) {
        Range *range = dynamic_cast<Range *>(element);
        if (! range)
            continue;
        for (AbstractRangeElement *rangeElement : range->list) {
            Step *step = dynamic_cast<Step *>(rangeElement);
            if (! step || ! step->csiItem)
                continue;
            const Where top = step->topOfStep();
            if (top.modelName != here.modelName || top.lineNumber > here.lineNumber)
                continue;
            if (! found || top.lineNumber > found->topOfStep().lineNumber)
                found = step;
        }
    }
    return found ? found->csiItem : nullptr;
}

} // namespace

ClickIconItem::ClickIconItem(QPixmap &pixmap, const InsertMeta &meta, const QRectF &assemblyRect, QGraphicsItem *parent)
    : InsertPixmapItem(pixmap, meta, parent)
    , assemblyRect(assemblyRect)
{
    // the pixmap is drawn at its final size, so that it is always sharp
    size[0] = pixmap.width();
    size[1] = pixmap.height();
    setToolTip(QObject::tr("Click icon - drag to move, drag a corner to resize, right click for more"));
}

void ClickIconItem::addToPage(Page *page, QGraphicsItem *parent)
{
    for (InsertMeta &meta : page->inserts) {
        const InsertData data = meta.value();
        if (data.type != InsertData::InsertClickIcon)
            continue;
        CsiItem *csiItem = assemblyAt(page, meta.here());
        if (! csiItem)
            continue;
        const QRectF assembly = pixmapSceneRect(csiItem);
        if (assembly.isEmpty())
            continue;

        const ClickIcon::Style style = ClickIcon::Style(data.clickIconStyle);
        const qreal inches = ClickIcon::widthInches(style) * qBound(0.1, data.picScale, 10.0);
        QPixmap pixmap = ClickIcon::pixmap(style, qRound(toPixels(float(inches), DPI)));

        ClickIconItem *item = new ClickIconItem(pixmap, meta, assembly, parent);
        item->setPos(assembly.x() + assembly.width()  * qreal(data.offsets[0]) - pixmap.width()  / 2.0,
                     assembly.y() + assembly.height() * qreal(data.offsets[1]) - pixmap.height() / 2.0);
        page->addInsertPixmap(item);
    }
}

void ClickIconItem::insert(CsiItem *csiItem, const QPointF &position)
{
    const QSize size = csiItem->pixmap().size();
    if (size.isEmpty())
        return;

    InsertData data;
    data.type       = InsertData::InsertClickIcon;
    data.offsets[0] = float(position.x() / size.width());
    data.offsets[1] = float(position.y() / size.height());

    InsertMeta meta;
    meta.preamble = QStringLiteral("0 !LPUB INSERT ");
    meta.setValue(data);

    Where top = csiItem->step->topOfStep();
    if (top.lineNumber == 0)
        csiItem->scanPastGlobal(top);
    csiItem->appendMeta(top, meta.format(false, false));
}

void ClickIconItem::change()
{
    if (! isSelected() || ! (flags() & QGraphicsItem::ItemIsMovable) || ! (positionChanged || sizeChanged))
        return;

    InsertData data      = meta.value();
    const QPointF centre = pixmapSceneRect(this).center();
    data.offsets[0]      = float((centre.x() - assemblyRect.x()) / assemblyRect.width());
    data.offsets[1]      = float((centre.y() - assemblyRect.y()) / assemblyRect.height());
    if (sizeChanged)
        data.picScale = qBound(0.1, data.picScale * oldScale, 10.0);

    meta.setValue(data);
    changeInsertOffset(&meta);
}

void ClickIconItem::contextMenuEvent(QGraphicsSceneContextMenuEvent *event)
{
    QMenu menu;

    QMenu *styleMenu = menu.addMenu(QIcon(":/resources/clickicon.png"), QObject::tr("Click Icon Style"));
    QActionGroup group(styleMenu);
    const QList<QPair<ClickIcon::Style, QString>> styles = {
        { ClickIcon::Burst, QObject::tr("Star With Word") },
        { ClickIcon::Text,  QObject::tr("Word With Lines") },
        { ClickIcon::Rays,  QObject::tr("Lines Only") }
    };
    InsertData data = meta.value();
    for (const auto &style : styles) {
        QAction *action = styleMenu->addAction(QIcon(ClickIcon::pixmap(style.first, 64)), style.second);
        action->setCheckable(true);
        action->setChecked(style.first == data.clickIconStyle);
        action->setData(int(style.first));
        group.addAction(action);
    }

    QAction *deleteAction = lpub->getAct("deleteImageAction.1");
    commonMenus.addAction(deleteAction, menu, QObject::tr("Click Icon"));

    QAction *selectedAction = menu.exec(event->screenPos());
    if (! selectedAction)
        return;

    if (selectedAction == deleteAction) {
        deleteMeta(meta.here());
    } else if (selectedAction->actionGroup() == &group) {
        data.clickIconStyle = selectedAction->data().toInt();
        meta.setValue(data);
        changeInsertOffset(&meta);
    }
}
