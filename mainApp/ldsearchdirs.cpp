/****************************************************************************
**
** Copyright (C) 2015 - 2025 Trevor SANDY. All rights reserved.
**
** This file may be used under the terms of the
** GNU General Public Liceense (GPL) version 3.0
** which accompanies this distribution, and is
** available at http://www.gnu.org/licenses/gpl.html
**
** This file is provided AS IS with NO WARRANTY OF ANY KIND, INCLUDING THE
** WARRANTY OF DESIGN, MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE.
**
****************************************************************************/

#include "ldsearchdirs.h"
#include "ldrawini.h"
#include "lpub_preferences.h"

#include <QDebug>
#include <cstring>
#include <cstdlib>

#ifdef _MSC_VER
#include <direct.h>
#else
#include <unistd.h>
#endif

LDPartsDirs::LDPartsDirs(void)
    : m_searchDirsOrigin(nullptr),
      m_lDrawIni(nullptr)
{
}

LDPartsDirs::~LDPartsDirs(void)
{
    releaseLDrawIni();
}

void LDPartsDirs::releaseLDrawIni()
{
    if (m_lDrawIni) {
        LDrawIniFree(m_lDrawIni);
        m_lDrawIni = nullptr;
    }
    if (m_searchDirsOrigin) {
        free(m_searchDirsOrigin);
        m_searchDirsOrigin = nullptr;
    }
}

bool LDPartsDirs::initLDrawSearchDirs()
{
    releaseLDrawIni();

    // initialize ldrawIni using the configured LDraw library directory
    const QByteArray lDrawDir = Preferences::ldrawLibPath.toLocal8Bit();
    int errorCode = 0;
    m_lDrawIni = LDrawIniGet(lDrawDir.isEmpty() ? nullptr : lDrawDir.constData(), nullptr, &errorCode);

    if (m_lDrawIni)
    {
        m_searchDirsOrigin = strdup(m_lDrawIni->SearchDirsOrigin ? m_lDrawIni->SearchDirsOrigin : "");
        return true;
    }

    qDebug() << "Unable to initialize LDrawIni, error code:" << errorCode;
    return false;
}

bool LDPartsDirs::loadLDrawSearchDirs(const char *filename) //send default arbitrary file name
{
    bool retValue = false;

    m_ldrawSearchDirs.clear();

    // initialize ldrawIni
    if (!initLDrawSearchDirs())
        return false;

    LDrawIniComputeRealDirs(m_lDrawIni, 1, 0, filename);

    if (!m_lDrawIni->LDrawDir || !strlen(m_lDrawIni->LDrawDir))
        return retValue;

    //search dirs from ldraw.ini
    if (m_lDrawIni->nSearchDirs > 0)
    {
        for (int i = 0; i < m_lDrawIni->nSearchDirs; i++)
        {
            LDrawSearchDirS *searchDir = &m_lDrawIni->SearchDirs[i];

            if ((searchDir->Flags & LDSDF_SKIP) == 0)
            {
                m_ldrawSearchDirs.push_back(searchDir->Dir);
                qDebug() << "LDRAW SEARCH DIR PUSHED:" << searchDir->Dir;
            }
        }

        retValue = chdir(Preferences::lpub3dPath.toLocal8Bit().constData()) == 0;
    }

    return retValue;
}
