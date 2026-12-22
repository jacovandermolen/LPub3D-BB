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

#include "stickericon.h"

#include <QFont>
#include <QPainter>
#include <QPainterPath>

namespace {

const QColor kInk(0x1b, 0x2a, 0x34);

QPen inkPen(qreal width)
{
    return QPen(kInk, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
}

// All styles are drawn in units of 1/100 of the icon width.
void drawNumber(QPainter &painter, const QString &number, const QPointF &centre, qreal maxWidth, qreal height)
{
    if (number.isEmpty())
        return;
    QFont font(QStringLiteral("Arial"));
    font.setBold(true);
    font.setPixelSize(100);
    QPainterPath path;
    path.addText(0.0, 0.0, font, number);
    const QRectF bounds = path.boundingRect();
    if (bounds.isEmpty())
        return;
    const qreal scale = qMin(height / bounds.height(), maxWidth / bounds.width());
    QTransform transform;
    transform.translate(centre.x(), centre.y());
    transform.scale(scale, scale);
    transform.translate(-bounds.center().x(), -bounds.center().y());
    painter.fillPath(transform.map(path), kInk);
}

// The back of the sticker, folded over the line from a to b
void drawCurl(QPainter &painter, const QPointF &a, const QPointF &b, const QPointF &tip,
              const QColor &light, const QColor &dark, qreal penWidth)
{
    QPainterPath path(a);
    path.quadTo((a + tip) / 2.0 + QPointF(2.0, 5.0), tip);
    path.quadTo((b + tip) / 2.0 + QPointF(5.0, 2.0), b);
    path.closeSubpath();
    QLinearGradient gradient(tip, (a + b) / 2.0);
    gradient.setColorAt(0.0, light);
    gradient.setColorAt(1.0, dark);
    painter.setPen(inkPen(penWidth));
    painter.setBrush(gradient);
    painter.drawPath(path);
}

// A rounded square without its lower right corner
QPainterPath cutSquare(qreal from, qreal to, qreal radius, qreal cut)
{
    QPainterPath path(QPointF(from + radius, from));
    path.lineTo(to - radius, from);
    path.quadTo(to, from, to, from + radius);
    path.lineTo(to, to - cut);
    path.lineTo(to - cut, to);
    path.lineTo(from + radius, to);
    path.quadTo(from, to, from, to - radius);
    path.lineTo(from, from + radius);
    path.quadTo(from, from, from + radius, from);
    path.closeSubpath();
    return path;
}

void drawSheet(QPainter &painter, const QString &number)
{
    painter.setPen(inkPen(3.2));
    painter.setBrush(QColor(0x9a, 0xa2, 0xa9));
    painter.drawRoundedRect(QRectF(4.0, 4.0, 92.0, 92.0), 12.0, 12.0);

    QPen dashes(kInk, 2.0);
    dashes.setDashPattern({ 3.0, 2.4 });
    painter.setPen(dashes);
    painter.setBrush(QColor(0xcf, 0xd4, 0xd8));
    painter.drawRoundedRect(QRectF(14.0, 14.0, 72.0, 72.0), 7.0, 7.0);

    painter.setPen(inkPen(2.8));
    painter.setBrush(Qt::white);
    painter.drawPath(cutSquare(14.0, 86.0, 7.0, 32.0));
    drawCurl(painter, QPointF(86.0, 54.0), QPointF(54.0, 86.0), QPointF(58.0, 58.0),
             QColor(0xf2, 0xf4, 0xf5), QColor(0x8d, 0x96, 0x9d), 2.6);
    drawNumber(painter, number, QPointF(45.0, 38.0), 50.0, 32.0);
}

void drawSquare(QPainter &painter, const QString &number)
{
    painter.setPen(inkPen(3.2));
    painter.setBrush(Qt::white);
    painter.drawPath(cutSquare(4.0, 96.0, 10.0, 40.0));
    drawCurl(painter, QPointF(96.0, 56.0), QPointF(56.0, 96.0), QPointF(60.0, 60.0),
             QColor(0x8f, 0xc3, 0xf5), QColor(0x2f, 0x7f, 0xd0), 2.6);
    drawNumber(painter, number, QPointF(45.0, 35.0), 62.0, 40.0);
}

void drawRound(QPainter &painter, const QString &number)
{
    const QRectF circle(4.0, 4.0, 92.0, 92.0);
    QPainterPath path;
    path.arcMoveTo(circle, -8.0);
    const QPointF from = path.currentPosition();
    path.arcTo(circle, -8.0, 278.0);
    const QPointF to = path.currentPosition();
    path.closeSubpath();
    painter.setPen(inkPen(3.2));
    painter.setBrush(Qt::white);
    painter.drawPath(path);
    drawCurl(painter, from, to, QPointF(60.0, 62.0),
             QColor(0xff, 0xd0, 0x8a), QColor(0xff, 0x9d, 0x2e), 2.6);
    drawNumber(painter, number, QPointF(47.0, 39.0), 54.0, 34.0);
}

} // namespace

QPixmap StickerIcon::pixmap(Style style, const QString &number, int width)
{
    width = qMax(8, width);
    QPixmap pixmap(width, width);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(width / 100.0, width / 100.0);
    switch (style) {
    case Square:
        drawSquare(painter, number);
        break;
    case Round:
        drawRound(painter, number);
        break;
    default:
        drawSheet(painter, number);
        break;
    }
    return pixmap;
}

QString StickerIcon::styleName(Style style)
{
    switch (style) {
    case Square:
        return QStringLiteral("SQUARE");
    case Round:
        return QStringLiteral("ROUND");
    default:
        return QStringLiteral("SHEET");
    }
}

bool StickerIcon::styleFromName(const QString &name, Style &style)
{
    for (Style candidate : {Sheet, Square, Round}) {
        if (name == styleName(candidate)) {
            style = candidate;
            return true;
        }
    }
    return false;
}
