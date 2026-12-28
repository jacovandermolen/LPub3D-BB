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

#include "symbolicon.h"

#include <QPainter>
#include <QPainterPath>

namespace {

// All symbols are drawn in units of 1/100 of the icon width.
void drawWarning(QPainter &painter)
{
    // the round joins make the rounded corners
    QPainterPath triangle(QPointF(50.0, 10.0));
    triangle.lineTo(90.0, 79.0);
    triangle.lineTo(10.0, 79.0);
    triangle.closeSubpath();
    painter.strokePath(triangle, QPen(Qt::white, 16.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setPen(QPen(QColor(0xd6, 0x1f, 0x1f), 11.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::white);
    painter.drawPath(triangle);

    QPainterPath mark(QPointF(44.8, 40.0));
    mark.cubicTo(44.8, 32.5, 55.2, 32.5, 55.2, 40.0);
    mark.lineTo(53.4, 55.0);
    mark.cubicTo(53.0, 59.0, 47.0, 59.0, 46.6, 55.0);
    mark.closeSubpath();
    mark.addEllipse(QPointF(50.0, 66.0), 4.8, 4.8);
    painter.fillPath(mark, QColor(0x1b, 0x2a, 0x34));
}

void drawInfo(QPainter &painter)
{
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::white);
    painter.drawEllipse(QPointF(50.0, 50.0), 50.0, 50.0);
    painter.setPen(QPen(QColor(0x1d, 0x5a, 0xa0), 5.0));
    painter.setBrush(QColor(0x3d, 0x8f, 0xdd));
    painter.drawEllipse(QPointF(50.0, 50.0), 45.0, 45.0);

    QPainterPath letter(QPointF(38.0, 41.0));
    letter.lineTo(57.0, 41.0);
    letter.lineTo(57.0, 70.0);
    letter.lineTo(64.0, 70.0);
    letter.lineTo(64.0, 77.0);
    letter.lineTo(37.0, 77.0);
    letter.lineTo(37.0, 70.0);
    letter.lineTo(44.0, 70.0);
    letter.lineTo(44.0, 48.0);
    letter.lineTo(38.0, 48.0);
    letter.closeSubpath();
    letter.addEllipse(QPointF(50.0, 28.0), 7.5, 7.5);
    painter.fillPath(letter, Qt::white);
}

} // namespace

QSizeF SymbolIcon::size(Symbol symbol)
{
    return symbol == Warning ? QSizeF(1.0, 0.89) : QSizeF(1.0, 1.0);
}

QPixmap SymbolIcon::pixmap(Symbol symbol, int width)
{
    width = qMax(8, width);
    QPixmap pixmap(width, qMax(1, qRound(width * size(symbol).height())));
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(width / 100.0, width / 100.0);
    if (symbol == Warning)
        drawWarning(painter);
    else
        drawInfo(painter);
    return pixmap;
}
