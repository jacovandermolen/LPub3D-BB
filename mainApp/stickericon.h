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

#ifndef STICKERICON_H
#define STICKERICON_H

#include <QPixmap>
#include <QString>

/*
 * The icon that shows which sticker goes where:
 *
 *   0 !LPUB INSERT STICKER_ICON STYLE ( SHEET | SQUARE | ROUND ) NUMBER <"text"> SCALE <decimal>
 *                               POINT <decimal X> <decimal Y> OFFSET <decimal X> <decimal Y>
 *
 * OFFSET is the centre of the icon and POINT the place of the sticker, where the line from the
 * icon ends. Both are fractions of the assembly image of the step that holds the line.
 */
class StickerIcon
{
public:
    enum Style {
        Sheet,  // a sticker that comes off a grey sheet
        Square, // a square sticker
        Round   // a round sticker
    };

    static constexpr qreal widthInches = 0.55; // the icon is as high as it is wide

    static QPixmap pixmap(Style style, const QString &number, int width);
    static QString styleName(Style style);
    static bool    styleFromName(const QString &name, Style &style);
};

#endif // STICKERICON_H
