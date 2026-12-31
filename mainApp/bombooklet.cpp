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

#include "bombooklet.h"

#include <QFontDialog>
#include <QGraphicsSceneContextMenuEvent>
#include <QMenu>
#include <QRegularExpression>
#include <QTextDocument>
#include <QTimer>
#include <QUndoStack>

#include <algorithm>

#include "lpub.h"
#include "color.h"
#include "headerfooteritems.h"
#include "numberitem.h"
#include "pagebackgrounditem.h"
#include "pageattributetextitem.h"
#include "resolution.h"

namespace
{
// The list is made this much smaller before a page is added
const qreal SMALL_SHRINK = 1.15;

const QRegularExpression stepRx("^0\\s+(?:STEP\\s*$|ROTSTEP|NOFILE|FILE\\s)");

// The lines of the step that has the given line
void stepRange(const Where &here, int &first, int &last)
{
    const int numLines = lpub->ldrawFile.size(here.modelName);
    first = here.lineNumber;
    while (first > 0 && !lpub->ldrawFile.readLine(here.modelName, first - 1).trimmed().contains(stepRx))
        first--;
    last = here.lineNumber;
    while (last + 1 < numLines && !lpub->ldrawFile.readLine(here.modelName, last + 1).trimmed().contains(stepRx))
        last++;
}

// The style fills the page, so there must be no parts, model or step group on it
bool hasOwnPage(const Where &insertBom)
{
    static const QRegularExpression otherRx("^[1-5]\\s+|^0\\s+!?LPUB\\s+(?:INSERT\\s+(?:MODEL|DISPLAY_MODEL)|MULTI_STEP|CALLOUT)|^0\\s+BUFEXCHG");
    int first, last;
    stepRange(insertBom, first, last);
    for (int i = first; i <= last; i++)
        if (lpub->ldrawFile.readLine(insertBom.modelName, i).trimmed().contains(otherRx))
            return false;
    return true;
}
} // namespace

BookletTextItem::BookletTextItem(
    Pli           *_pli,
    PliPart       *_part,
    QString        text,
    FontMeta      *_font,
    const QColor  &color,
    const QString &_description)
    : font(_font),
      description(_description)
{
    QString fontString = font->valueFoo();
    QString toolTip = QObject::tr("%1 of %2 - right-click to modify").arg(description, _part->type);
    setText(_pli, _part, text, fontString, toolTip);
    document()->setDocumentMargin(0);
    setDefaultTextColor(color);
    setFlag(QGraphicsItem::ItemIsSelectable, true);
    setData(ObjectId, PartsListInstanceObj);
    setZValue(PARTSLISTINSTANCE_ZVALUE_DEFAULT);
}

void BookletTextItem::contextMenuEvent(QGraphicsSceneContextMenuEvent *event)
{
    QMenu menu;
    QAction *fontAction = menu.addAction(QIcon(":/resources/font.png"), QObject::tr("Change %1 Font...").arg(description));
    if (menu.exec(event->screenPos()) != fontAction)
        return;

    QFont current;
    current.fromString(font->valueFoo());
    bool ok;
    const QFont chosen = QFontDialog::getFont(&ok, current, gui);
    if (!ok)
        return;
    font->setValue(chosen.toString());
    beginMacro("BomBookletFont");
    QString topLevelFile = lpub->ldrawFile.topLevelFile();
    setGlobalMeta(topLevelFile, font);
    endMacro();
}

bool BomBooklet::prepare(Meta &meta, const Where &insertBom)
{
    if (!hasOwnPage(insertBom))
        return false;

    if (Gui::GetBOMs() > 1 && Gui::GetBOMOccurrence() > 1) {
        static const QRegularExpression displayRx("^0\\s+!?LPUB\\s+BOM\\s+BOOKLET\\s+DISPLAY\\s+(?:LOCAL\\s+|GLOBAL\\s+)?(TRUE|FALSE)");
        static const QRegularExpression bomRx("^0\\s+!?LPUB\\s+BOM\\s+(?!PART_GROUP)");
        int first, last;
        stepRange(Gui::GetFirstBOM(), first, last);

        bool display = meta.LPub.bom.booklet.display.value();
        for (int i = first; i <= last; i++) {
            const QRegularExpressionMatch match =
                    displayRx.match(lpub->ldrawFile.readLine(Gui::GetFirstBOM().modelName, i).trimmed());
            if (match.hasMatch())
                display = match.captured(1) == QLatin1String("TRUE");
        }
        if (!display)
            return false;
        for (int i = first; i <= last; i++) {
            QString line = lpub->ldrawFile.readLine(Gui::GetFirstBOM().modelName, i).trimmed();
            Where here(Gui::GetFirstBOM().modelName, i);
            if (line.contains(bomRx))
                meta.parse(line, here);
        }
    }

    if (!meta.LPub.bom.booklet.display.value())
        return false;

    // The renderer and the image names use the scale of the standard style
    meta.LPub.bom.modelScale.setValue(meta.LPub.bom.booklet.scale.value());
    return true;
}

QRectF BomBooklet::contentArea(Meta &meta, PageBackgroundItem *page, int pageWidth, int pageHeight)
{
    const qreal smallest = toPixels(0.2f, DPI);
    const qreal marginX = qMax(smallest, qreal(meta.LPub.page.margin.valuePixels(XX)));
    const qreal marginY = qMax(smallest, qreal(meta.LPub.page.margin.valuePixels(YY)));
    const qreal gap = toPixels(0.05f, DPI);
    qreal top = marginY;
    qreal bottom = pageHeight - marginY;

    const QList<QGraphicsItem *> items = page->childItems();
    for (QGraphicsItem *item : items) {
        if (!dynamic_cast<HeaderFooterTextItem *>(item) &&
            !dynamic_cast<ProgressBarItem *>(item) &&
            !dynamic_cast<PageNumberItem *>(item) &&
            !dynamic_cast<PageAttributeTextItem *>(item))
            continue;
        const QRectF rect = item->mapRectToParent(item->boundingRect());
        if (rect.center().y() < pageHeight / 4.0)
            top = qMax(top, rect.bottom() + gap);
        else if (rect.center().y() > pageHeight * 3 / 4.0)
            bottom = qMin(bottom, rect.top() - gap);
    }
    return QRectF(marginX, top, pageWidth - 2 * marginX, bottom - top);
}

void BomBooklet::addPages(int pages)
{
    if (!Preferences::modeGUI || Gui::exporting() || pages < 1)
        return;

    const Where lastBom = Gui::GetLastBOM();
    const int boms = Gui::GetBOMs();

    // Wait until the page is drawn. Not after an undo: adding lines would remove what can be redone.
    // Not again if the pages that were just added did not help.
    static int lastIndex = -1;
    static int lastBoms = -1;
    QTimer *timer = new QTimer(gui);
    QObject::connect(timer, &QTimer::timeout, gui, [timer, lastBom, boms, pages]() {
        if (Gui::pageProcessRunning != PROC_NONE)
            return;
        timer->stop();
        timer->deleteLater();

        QUndoStack *undoStack = gui->GetUndoStack();
        if (undoStack->canRedo() || (undoStack->index() == lastIndex && boms == lastBoms))
            return;
        if (lastBom.lineNumber >= lpub->ldrawFile.size(lastBom.modelName) ||
            !lpub->ldrawFile.readLine(lastBom.modelName, lastBom.lineNumber).contains("INSERT BOM"))
            return;

        int first, last;
        stepRange(lastBom, first, last);
        Where here(lastBom.modelName, last + 1);
        const bool closed = here.lineNumber < lpub->ldrawFile.size(here.modelName) &&
                            lpub->ldrawFile.readLine(here.modelName, here.lineNumber).contains("STEP");
        const QString insertBom = lpub->ldrawFile.readLine(lastBom.modelName, lastBom.lineNumber).trimmed();

        QStringList lines;
        if (!closed)
            lines << "0 STEP";
        else
            ++here;
        for (int i = 0; i < pages; i++)
            lines << insertBom << "0 STEP";

        emit gui->messageSig(LOG_INFO, QObject::tr("%n page(s) added for the bill of materials.", "", pages));
        gui->beginMacro("BomBookletPages");
        for (const QString &line : lines) {
            gui->insertLine(here, line, nullptr);
            ++here;
        }
        lastBoms = boms;
        lastIndex = undoStack->index() + 1; // after endMacro, which draws the page again
        gui->endMacro();
    });
    timer->start(100);
}

/*
 * Pli: size and place the parts of the booklet style
 */

void Pli::sizeBookletPart(PliPart *part)
{
    BomBookletMeta &booklet = pliMeta.booklet;
    part->bookletCount = new BookletTextItem(this, part, QString("%1x").arg(part->instances.size()),
                                             &booklet.countFont, Qt::black, QObject::tr("Part Count"));
    if (!part->element.isEmpty())
        part->bookletElement = new BookletTextItem(this, part, part->element,
                                                   &booklet.elementFont, Qt::black, QObject::tr("LEGO Element Number"));
    part->bookletDesign = new BookletTextItem(this, part, part->design,
                                              &booklet.designFont, QColor("#505050"), QObject::tr("LDraw Number"));

    part->width  = part->pixmapWidth;
    part->height = part->pixmapHeight + int(toPixels(0.015f, DPI));
    for (BookletTextItem *item : { part->bookletCount, part->bookletElement, part->bookletDesign }) {
        if (!item)
            continue;
        int width, height;
        item->size(width, height);
        part->width   = qMax(part->width, width);
        part->height += height;
    }
}

void Pli::removeBookletPart(const QString &key)
{
    PliPart *part = parts.take(key);
    if (!part)
        return;
    delete part->pixmap;
    delete part->bookletCount;
    delete part->bookletElement;
    delete part->bookletDesign;
    delete part;
}

int Pli::sizeBooklet(Meta *_meta, PlacementType _parentRelativeType, const QRectF &area, int pageIndex, int pages)
{
    if (parts.isEmpty())
        return 1;

    parentRelativeType = _parentRelativeType;
    perStep = false;
    meta = _meta;
    placement = pliMeta.placement;
    size[0] = int(area.width());
    size[1] = int(area.height());

    if (partSize())
        emit gui->messageSig(LOG_ERROR, QObject::tr("There was a problem sizing parts for this part list instance"));

    sortedKeys.clear();
    const QStringList keys = parts.keys();
    for (const QString &key : keys) {
        if (parts[key]->pixmap && parts[key]->bookletCount)
            sortedKeys << key;
        else
            removeBookletPart(key);
    }

    // By color, then size
    std::sort(sortedKeys.begin(), sortedKeys.end(), [this](const QString &a, const QString &b) {
        const PliPart *first = parts.value(a), *second = parts.value(b);
        const qlonglong firstColor  = first->color.toLongLong(nullptr, 0);
        const qlonglong secondColor = second->color.toLongLong(nullptr, 0);
        if (firstColor != secondColor)
            return firstColor < secondColor;
        const int firstSize  = first->pixmapWidth * first->pixmapHeight;
        const int secondSize = second->pixmapWidth * second->pixmapHeight;
        if (firstSize != secondSize)
            return firstSize < secondSize;
        return a < b;
    });

    struct Column
    {
        QStringList keys;
        int width = 0;
    };
    const int gapX = int(toPixels(0.16f, DPI));
    const int gapY = int(toPixels(0.09f, DPI));

    // Columns for every page. Each page has at least one column, also if it is too wide.
    auto layout = [&](qreal width, qreal height) {
        QList<QList<Column>> result;
        QList<Column> columns;
        int y = 0;
        for (const QString &key : sortedKeys) {
            const PliPart *part = parts.value(key);
            if (columns.isEmpty() || y + part->height > height) {
                columns << Column();
                y = 0;
            }
            columns.last().keys << key;
            columns.last().width = qMax(columns.last().width, part->width);
            y += part->height + gapY;
        }
        int x = 0;
        for (const Column &column : columns) {
            if (result.isEmpty() || x + column.width > width) {
                result << QList<Column>();
                x = 0;
            }
            result.last() << column;
            x += column.width + gapX;
        }
        return result;
    };

    bookletShrink = 1.0;
    QList<QList<Column>> pageColumns = layout(area.width(), area.height());
    // Slightly smaller parts are better than an extra page with only a few parts
    const int needed = qMin(int(pageColumns.size()),
                            qMax(pages, int(layout(area.width() * SMALL_SHRINK, area.height() * SMALL_SHRINK).size())));
    if (pageColumns.size() > pages) {
        // Make the list smaller, so that no part is missing if no pages are added
        while (pageColumns.size() > pages && bookletShrink < 20.0) {
            bookletShrink *= 1.02;
            pageColumns = layout(area.width() * bookletShrink, area.height() * bookletShrink);
        }
    } else if (pageColumns.size() < pages) {
        // Spread the list over the pages
        QList<Column> columns;
        for (const QList<Column> &page : pageColumns)
            columns << page;
        pageColumns.clear();
        int start = 0;
        for (int i = 0; i < pages; i++) {
            const int end = int((qint64(columns.size()) * (i + 1) + pages - 1) / pages);
            pageColumns << columns.mid(start, end - start);
            start = end;
        }
    }

    const QList<Column> columns = pageColumns.value(pageIndex);
    int used = 0;
    for (const Column &column : columns)
        used += column.width;
    qreal gap = gapX;
    if (columns.size() > 1)
        gap = qBound(qreal(gapX), (area.width() * bookletShrink - used) / (columns.size() - 1), qreal(gapX) * 3);

    QStringList pageKeys;
    qreal x = 0;
    int col = 0;
    for (const Column &column : columns) {
        int y = 0;
        col++;
        for (const QString &key : column.keys) {
            PliPart *part = parts.value(key);
            part->left   = int(x);
            part->bot    = y;    // the top of the part in this style
            part->col    = col;
            part->placed = true;
            y += part->height + gapY;
        }
        pageKeys << column.keys;
        x += column.width + gap;
    }

    const QStringList allKeys = sortedKeys;
    for (const QString &key : allKeys)
        if (!pageKeys.contains(key))
            removeBookletPart(key);
    sortedKeys = pageKeys;

    return needed;
}

void Pli::positionBooklet()
{
    const qreal scale = 1.0 / bookletShrink;
    for (const QString &key : sortedKeys) {
        PliPart *part = parts.value(key);
        qreal y = part->bot;
        auto place = [&](QGraphicsItem *item, qreal height) {
            item->setParentItem(background);
            item->setPos(part->left * scale, y * scale);
            item->setScale(scale);
            y += height;
        };
        part->pixmap->setTransformationMode(Qt::SmoothTransformation);
        place(part->pixmap, part->pixmapHeight + int(toPixels(0.015f, DPI)));
        for (BookletTextItem *item : { part->bookletCount, part->bookletElement, part->bookletDesign }) {
            if (!item)
                continue;
            int width, height;
            item->size(width, height);
            place(item, height);
        }
    }
}
