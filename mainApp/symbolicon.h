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

#ifndef SYMBOLICON_H
#define SYMBOLICON_H

#include <QPixmap>
#include <QSizeF>

/*
 * The warning triangle and the information sign:
 *
 *   0 !LPUB INSERT WARNING_ICON SCALE <decimal> OFFSET <decimal X> <decimal Y>
 *   0 !LPUB INSERT INFO_ICON SCALE <decimal> OFFSET <decimal X> <decimal Y>
 *
 * OFFSET is the centre of the icon as a fraction of the assembly image of the step that
 * holds the line, like the click icon.
 */
class SymbolIcon
{
public:
    enum Symbol {
        Warning,
        Info
    };

    static constexpr qreal widthInches = 0.5;

    static QSizeF  size(Symbol symbol); // relative to the width
    static QPixmap pixmap(Symbol symbol, int width);
};

#endif // SYMBOLICON_H
