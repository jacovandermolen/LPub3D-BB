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
 * How a part is turned in the parts list (PLI) and bill of materials (BOM).
 *
 * The orientation of a part is the matrix of its type 1 line in the PLI
 * control file (pli.mpd). The application folder holds the supplied pli.mpd,
 * which a new version replaces. Rotations made with "Rotate Part in Parts
 * List" are therefore written to a second pli.mpd, in the user's application
 * data folder. That file has the same format and is looked at first.
 */

#ifndef PLIORIENTATION_H
#define PLIORIENTATION_H

#include <QString>
#include <QStringList>
#include <array>
#include <functional>

class QGridLayout;
class Pli;
class PliPart;

namespace PliOrientation
{
typedef std::array<double, 9> Matrix;

Matrix identity();

// The pli.mpd with the rotations made by the user
QString userFile();

// The orientation of a part, identity when no file has an entry for it
Matrix matrix(const QString &type);

// The orientation from the supplied pli.mpd, without the rotations made by the user
Matrix suppliedMatrix(const QString &type);

// The parts (lower case) that the user has turned
QStringList userTypes();

// The parts (lower case) in the supplied pli.mpd
QStringList suppliedTypes();

// Store the orientation of a part. The supplied orientation removes the user's entry.
bool save(const QString &type, const Matrix &matrix);

Matrix multiply(const Matrix &a, const Matrix &b);

// Buttons to turn a part around the three axes, reports the rotation of each click
void addTurnButtons(QGridLayout *grid, const std::function<void(const Matrix &)> &turned);

// The nine matrix values as written in a type 1 line
QString toString(const Matrix &matrix);

// Short code for the orientation of a part, used in the image file name so that
// a changed orientation gives a new image. Empty when the part is not turned.
QString imageTag(const QString &type);

// Let the user turn a part, returns true when the orientation was changed
bool rotatePart(Pli *pli, PliPart *part);

// Show the current step in the Visual Editor again after previews were drawn
void restoreVisualEditor();

// Show all parts of the model and of pli.mpd and let the user turn them, returns true when an
// orientation was changed (pliorientationeditor.cpp)
bool editParts();
}

#endif // PLIORIENTATION_H
