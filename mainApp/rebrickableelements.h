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

/*
 * LEGO element numbers (unique for a part in a color) from the free downloads
 * of Rebrickable: https://rebrickable.com/downloads/
 *
 * A copy of the three lists is supplied in the extras folder. While a bill of
 * materials in the booklet style is used, newer lists are downloaded at most
 * once a week to <user data>/rebrickable.
 */

#ifndef REBRICKABLEELEMENTS_H
#define REBRICKABLEELEMENTS_H

#include <QString>

namespace RebrickableElements
{
  // The element number for an LDraw part (3001.dat) and LDraw color code.
  // Empty if there is no certain number.
  QString element(const QString &type, const QString &colorCode);
}

#endif // REBRICKABLEELEMENTS_H
