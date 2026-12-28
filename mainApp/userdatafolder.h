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
 * The user data folder of the Windows zip distribution.
 *
 * Settings, edited parameter files ('extras'), parts archives and custom parts
 * used to be stored in the program folder. They were lost when a new version
 * was unpacked in another folder, and unpacking over the old version replaced
 * the edited parameter files. They are now kept in one fixed folder
 * (%APPDATA%\LPub3D-BB) that does not depend on where the program is.
 *
 * Only depends on Qt Core, see tests/userdata.
 */

#ifndef USERDATAFOLDER_H
#define USERDATAFOLDER_H

#include <QDateTime>
#include <QList>
#include <QString>
#include <functional>

namespace UserDataFolder
{
// The settings file in a data folder, relative to that folder
QString settingsFile();

// A folder with the data of an earlier version
struct Version
{
    QString path;
    QDateTime lastUsed;
    int settings = 0;      // the number of settings
    bool archives = false; // has LDraw archives
};
typedef QList<Version> Versions;

// Read a folder. The path of the result is empty when it has no settings.
Version version(const QString &path);

// Choose the version to take over. An empty result starts with the defaults.
typedef std::function<QString(const Versions &)> Chooser;

// Create the data folder. When it has no settings yet, take over those of an
// earlier version in the program folder or in a folder next to it. Without
// chooser that is the first one: versions with LDraw archives come first, then
// the one in the program folder, then the last used. The old files are left as
// they are. Then update the supplied parameter files. Returns the folder that
// was taken over, if any.
QString prepare(const QString &programPath, const QString &dataPath, const Chooser &choose = Chooser());

// Copy new versions of the supplied parameter files to the data folder. Files
// that were changed by the user are kept.
void updateExtras(const QString &programPath, const QString &dataPath);
}

#endif // USERDATAFOLDER_H
