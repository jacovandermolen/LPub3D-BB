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
 * Asks at the first start which earlier version to take the settings from.
 */

#ifndef USERDATADIALOG_H
#define USERDATADIALOG_H

#include "userdatafolder.h"

namespace UserDataDialog
{
// Returns the chosen folder, empty for the default settings
QString chooseVersion(const UserDataFolder::Versions &versions);
}

#endif // USERDATADIALOG_H
