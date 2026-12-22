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

#ifndef CLICKICON_H
#define CLICKICON_H

#include <QPixmap>
#include <QSizeF>
#include <QString>

/*
 * The icon that shows where parts click together:
 *
 *   0 !LPUB INSERT CLICK_ICON STYLE ( BURST | TEXT | RAYS ) SCALE <decimal> OFFSET <decimal X> <decimal Y>
 *
 * OFFSET is the centre of the icon as a fraction of the assembly image of the step that
 * holds the line, so the icon moves along when the page layout changes.
 */
class ClickIcon
{
public:
    enum Style {
        Burst, // the word in a yellow star
        Text,  // the word with impact lines
        Rays   // impact lines only, for instructions without words
    };

    static constexpr qreal widthInches(Style style) { return style == Rays ? 0.5 : 0.8; }

    static QSizeF  size(Style style); // relative to the width
    static QPixmap pixmap(Style style, int width);
    static QString styleName(Style style);
    static bool    styleFromName(const QString &name, Style &style);
};

#endif // CLICKICON_H
