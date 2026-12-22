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

#include "clickicon.h"

#include <QPainter>
#include <QPainterPath>
#include <QStringList>
#include <QtMath>

namespace {

const QColor kOutline(0x1b, 0x2a, 0x34);
const QColor kYellow(0xff, 0xd5, 0x00);
const QColor kRed(0xd6, 0x1f, 0x1f);
const qreal  kTilt = -7.0;

// The word "CLICK!", 1000 units wide and centred on the origin. The letters are stored as
// outlines (drawn with the Bangers font, SIL Open Font License), so that the icon looks the
// same on every computer.
const char *const kWord =
    "M -437 161 Q -465 161 -482 135 Q -500 109 -500 63 Q -500 22 -489 -19 Q -477 -59 -456 -91 Q -436 "
    "-124 -407 -143 Q -379 -163 -344 -163 Q -323 -163 -307 -146 Q -292 -129 -292 -101 L -292 -96 Q "
    "-292 -94 -292 -93 Q -292 -91 -292 -90 L -350 -74 Q -355 -85 -362 -85 Q -373 -85 -385 -68 Q -396 "
    "-51 -407 -27 Q -414 -11 -419 6 Q -425 22 -428 37 Q -431 52 -431 61 Q -431 75 -427 81 Q -424 86 "
    "-418 86 Q -411 86 -403 80 Q -395 74 -388 64 Q -381 54 -379 45 L -329 65 Q -350 114 -380 137 Q "
    "-410 161 -437 161 Z M -318 161 Q -313 126 -308 90 Q -302 55 -296 22 Q -290 -11 -285 -37 Q -279 "
    "-66 -274 -95 Q -268 -125 -262 -155 L -185 -165 L -208 -65 Q -214 -39 -220 -9 Q -227 20 -232 48 Q "
    "-237 76 -240 97 Q -229 97 -217 96 Q -204 96 -194 96 Q -194 106 -193 118 Q -191 129 -190 137 Q "
    "-188 145 -188 146 Q -190 146 -191 146 Q -193 146 -195 146 L -202 146 Q -219 146 -240 147 Q -261 "
    "149 -281 152 Q -302 155 -318 161 Z M -182 159 Q -174 133 -167 100 Q -160 67 -153 32 Q -146 -2 "
    "-140 -33 Q -134 -61 -129 -90 Q -124 -120 -118 -149 L -50 -160 Q -55 -131 -61 -102 Q -67 -73 -73 "
    "-44 Q -79 -13 -85 21 Q -92 56 -98 89 Q -104 122 -110 151 Q -118 151 -129 152 Q -141 153 -153 155 "
    "Q -165 156 -173 157 Q -182 159 -182 159 Z M 0 161 Q -28 161 -45 135 Q -63 109 -63 63 Q -63 22 "
    "-51 -19 Q -40 -59 -19 -91 Q 2 -124 30 -143 Q 58 -163 93 -163 Q 114 -163 130 -146 Q 145 -129 145 "
    "-101 L 145 -96 Q 145 -94 145 -93 Q 145 -91 145 -90 L 87 -74 Q 82 -85 75 -85 Q 64 -85 52 -68 Q 41 "
    "-51 30 -27 Q 23 -11 18 6 Q 12 22 9 37 Q 6 52 6 61 Q 6 75 10 81 Q 13 86 20 86 Q 26 86 34 80 Q 42 "
    "74 49 64 Q 56 54 58 45 L 108 65 Q 87 114 57 137 Q 27 161 0 161 Z M 117 160 Q 123 129 129 99 Q "
    "136 69 141 40 Q 151 -12 159 -64 Q 168 -115 172 -162 L 195 -161 Q 201 -160 207 -160 Q 213 -159 "
    "219 -159 Q 226 -158 232 -158 Q 239 -158 245 -158 Q 245 -154 243 -144 Q 241 -133 239 -122 Q 237 "
    "-112 236 -108 L 228 -64 L 230 -64 Q 243 -84 260 -110 Q 277 -136 291 -160 Q 313 -162 335 -164 Q "
    "358 -166 380 -170 Q 369 -156 359 -142 Q 349 -129 339 -115 Q 329 -101 317 -84 Q 305 -67 295 -51 Q "
    "284 -35 277 -24 Q 282 -2 287 20 Q 293 41 300 62 Q 306 83 313 104 Q 320 125 327 147 Q 316 146 306 "
    "146 Q 295 146 285 146 Q 272 146 260 146 Q 249 146 236 147 Q 234 133 232 118 Q 230 102 227 86 Q "
    "225 71 223 56 Q 221 41 219 26 L 211 36 Q 208 49 204 68 Q 202 78 200 88 Q 198 97 197 106 Q 195 "
    "116 193 127 Q 190 138 188 150 Z M 366 58 Q 373 30 380 4 Q 387 -23 393 -50 Q 399 -77 406 -104 Q "
    "413 -131 420 -158 Q 445 -162 466 -165 Q 487 -168 500 -170 Q 476 -114 457 -58 Q 437 -2 418 55 Q "
    "405 55 392 56 Q 379 57 366 58 Z M 365 170 Q 352 170 344 163 Q 335 157 331 148 Q 327 138 327 128 "
    "Q 327 111 338 98 Q 350 85 371 85 Q 396 85 409 97 Q 422 109 422 124 Q 422 142 407 156 Q 393 170 "
    "365 170 Z ";

QPainterPath wordPath()
{
    QPainterPath path;
    const QStringList tokens = QString::fromLatin1(kWord).split(QLatin1Char(' '), Qt::SkipEmptyParts);
    int i = 0;
    auto point = [&]() {
        const qreal x = tokens.at(i++).toDouble();
        const qreal y = tokens.at(i++).toDouble();
        return QPointF(x, y);
    };
    while (i < tokens.size()) {
        const QChar command = tokens.at(i++).at(0);
        if (command == QLatin1Char('M')) {
            path.moveTo(point());
        } else if (command == QLatin1Char('L')) {
            path.lineTo(point());
        } else if (command == QLatin1Char('Q')) {
            const QPointF control = point();
            path.quadTo(control, point());
        } else if (command == QLatin1Char('C')) {
            const QPointF control1 = point();
            const QPointF control2 = point();
            path.cubicTo(control1, control2, point());
        } else {
            path.closeSubpath();
        }
    }
    path.setFillRule(Qt::WindingFill);
    return path;
}

QPainterPath placedWord(qreal width, const QPointF &centre)
{
    QTransform transform;
    transform.translate(centre.x(), centre.y());
    transform.rotate(kTilt);
    transform.scale(width / 1000.0, width / 1000.0);
    return transform.map(wordPath());
}

// Draws the outline first, so that the full shape stays visible on top of it.
void drawOutlined(QPainter &painter, const QPainterPath &path, const QColor &fill, const QColor &outline, qreal width)
{
    painter.strokePath(path, QPen(outline, width * 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.fillPath(path, fill);
}

// A wedge that points at the centre, like the impact lines in a comic.
QPainterPath ray(const QPointF &centre, qreal degrees, qreal from, qreal to, qreal width)
{
    QPainterPath path;
    path.moveTo(from, -width * 0.2);
    path.lineTo(to, -width * 0.5);
    path.lineTo(to, width * 0.5);
    path.lineTo(from, width * 0.2);
    path.closeSubpath();
    QTransform transform;
    transform.translate(centre.x(), centre.y());
    transform.rotate(degrees);
    return transform.map(path);
}

// All styles are drawn in units of 1/100 of the icon width.
void drawBurst(QPainter &painter)
{
    const QPointF centre(50.0, 37.0);
    const int points = 14;
    QPainterPath star;
    for (int i = 0; i < points * 2; ++i) {
        const bool tip      = i % 2 == 0;
        const qreal stretch = tip ? (i % 4 == 0 ? 1.0 : 0.88) : 0.70;
        const qreal angle   = M_PI * (i + 0.5) / points;
        const QPointF p(centre.x() + 47.0 * stretch * qCos(angle), centre.y() + 34.0 * stretch * qSin(angle));
        if (i)
            star.lineTo(p);
        else
            star.moveTo(p);
    }
    star.closeSubpath();
    drawOutlined(painter, star, kYellow, kOutline, 1.8);
    drawOutlined(painter, placedWord(66.0, centre), kRed, Qt::white, 1.8);
}

void drawText(QPainter &painter)
{
    const QPointF centre(50.0, 34.0);
    QPainterPath rays;
    for (int side : {-1, 1}) {
        for (int i = -1; i <= 1; ++i) {
            // the rays fan out above and below the word
            const QPointF start(i * 19.0, side * 19.0);
            rays.addPath(ray(start, side * (90.0 - i * 22.0), 0.0, i ? 9.0 : 11.0, 5.0));
        }
    }
    QTransform transform;
    transform.translate(centre.x(), centre.y());
    transform.rotate(kTilt);
    rays = transform.map(rays);
    drawOutlined(painter, rays, kRed, Qt::white, 1.6);
    drawOutlined(painter, placedWord(78.0, centre), kRed, Qt::white, 2.4);
}

void drawRays(QPainter &painter)
{
    const QPointF centre(50.0, 50.0);
    QPainterPath rays;
    for (int i = 0; i < 12; ++i)
        rays.addPath(ray(centre, i * 30.0 - 90.0, 25.0, i % 2 ? 40.0 : 47.0, 8.0));
    drawOutlined(painter, rays, kRed, Qt::white, 2.4);
}

} // namespace

QSizeF ClickIcon::size(Style style)
{
    switch (style) {
    case Text:
        return QSizeF(1.0, 0.68);
    case Rays:
        return QSizeF(1.0, 1.0);
    default:
        return QSizeF(1.0, 0.74);
    }
}

QPixmap ClickIcon::pixmap(Style style, int width)
{
    width = qMax(8, width);
    QPixmap pixmap(width, qMax(1, qRound(width * size(style).height())));
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(width / 100.0, width / 100.0);
    switch (style) {
    case Text:
        drawText(painter);
        break;
    case Rays:
        drawRays(painter);
        break;
    default:
        drawBurst(painter);
        break;
    }
    return pixmap;
}

QString ClickIcon::styleName(Style style)
{
    switch (style) {
    case Text:
        return QStringLiteral("TEXT");
    case Rays:
        return QStringLiteral("RAYS");
    default:
        return QStringLiteral("BURST");
    }
}

bool ClickIcon::styleFromName(const QString &name, Style &style)
{
    for (Style candidate : {Burst, Text, Rays}) {
        if (name == styleName(candidate)) {
            style = candidate;
            return true;
        }
    }
    return false;
}
