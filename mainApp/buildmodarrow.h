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

/****************************************************************************
 *
 * Build modification arrows.
 *
 * An arrow is drawn as real LDraw geometry (type 2, 3, 4 and 5 lines) inside
 * the modified part of a BUILD_MOD (between BUILD_MOD BEGIN and END_MOD).
 * Because it is 3D geometry rendered together with the model, it is hidden
 * behind bricks and can pass through holes and gaps. The arrow only exists
 * while the build modification is shown, so it disappears together with the
 * floating parts when the modification is removed.
 *
 * File format:
 *
 *   0 !LPUB ARROW BEGIN COLOR 4 FROM x y z TO x y z DIAMETER 4
 *   3 4 ...        (generated geometry, do not edit by hand)
 *   0 !LPUB ARROW END
 *
 * The BEGIN line holds the parameters, so the arrow can be edited again with
 * the Build Mod Arrows dialog, which regenerates the geometry.
 *
 ***************************************************************************/

#ifndef BUILDMODARROW_H
#define BUILDMODARROW_H

#include <QDialog>
#include <QVector3D>
#include <QStringList>

class QTableWidget;
class Step;

struct BuildModArrow
{
    int       color    = 4;     // LDraw colour code
    QVector3D from;             // tail, LDraw coordinates (LDU)
    QVector3D to;               // tip of the arrow head
    double    diameter = 4.0;   // shaft diameter (LDU)

    QString     beginLine() const;
    QStringList geometry() const;
    QStringList lines() const;  // begin line + geometry + end line

    static bool parseBeginLine(const QString &line, BuildModArrow &arrow);
    static bool isBeginLine(const QString &line);
    static bool isEndLine(const QString &line);
};

class BuildModArrowDialog : public QDialog
{
    Q_OBJECT
public:
    BuildModArrowDialog(const QList<BuildModArrow> &arrows,
                        const BuildModArrow &defaultArrow,
                        const QString &buildModKey,
                        QWidget *parent = nullptr);
    QList<BuildModArrow> arrows() const;

private slots:
    void addArrow();
    void removeArrow();
    void cellDoubleClicked(int row, int column);

private:
    void addRow(const BuildModArrow &arrow);
    void setColorCell(int row, int colorCode);
    QTableWidget *mTable;
    BuildModArrow mDefaultArrow;
};

// Menu labels for the arrow places in the step: the moved parts of a build mod
// (BUILD_MOD BEGIN) and/or the parts going into place (BUILD_MOD REMOVE).
QStringList buildModArrowMenuLabels(Step *step);

// Opens the arrow dialog for arrow place targetIndex (see buildModArrowMenuLabels)
// and writes the result to the model file.
void editBuildModArrows(Step *step, int targetIndex, QWidget *parent = nullptr);

// Arrows are only shown in the step that holds them. A build mod can keep
// its parts floating over several steps; in the later steps the arrow lines
// that are still in csiParts are replaced by an empty comment line, so the
// list keeps its size and stays aligned with lineTypeIndexes (line numbers)
// and the fade/highlight step positions.
void hideBuildModArrowsOfOtherSteps(QStringList &csiParts,
                                    const QVector<int> &lineTypeIndexes,
                                    const QString &modelName,
                                    int firstLine,
                                    int lastLine);

#endif // BUILDMODARROW_H
