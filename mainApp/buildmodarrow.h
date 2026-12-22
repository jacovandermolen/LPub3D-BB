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
 * An arrow is drawn as real LDraw geometry (type 2 to 5 lines) in a step.
 * Because it is rendered together with the model, it is hidden behind
 * bricks and can pass through holes and gaps.
 *
 * Arrows live in two places:
 *  - inside the modified part of a BUILD_MOD (between BUILD_MOD BEGIN and
 *    END_MOD): the step where the parts are shown moved;
 *  - right after BUILD_MOD REMOVE "key": the step where the parts go into
 *    place (e.g. a Technic pin that is pushed in).
 * An arrow is only drawn in the step that holds it.
 *
 * Styles:
 *  - FLAT  (default): a flat arrow like in printed LEGO instructions, without
 *    edge lines, turned towards the step's camera (camera angles and ROTSTEP
 *    at the time the arrow was saved);
 *  - ROUND: a round shaft with a cone as head and edge lines.
 *
 * Placement:
 *  - ALONG (default): along the movement of the build mod parts, set with a
 *    length, a distance to the parts (gap) and a sideways shift;
 *  - FREE: start and end point in LDraw coordinates.
 * A flat arrow can be rolled around its own axis (ROLL, degrees).
 *
 * File format:
 *
 *   0 !LPUB ARROW BEGIN COLOR 4 FROM x y z TO x y z DIAMETER 6 STYLE FLAT
 *     [PLACE ALONG LENGTH l GAP g SHIFT s [REVERSE]] [ROLL r]
 *   3 4 ...        (generated geometry, do not edit by hand)
 *   0 !LPUB ARROW END
 *
 * FROM and TO are always written (also for ALONG), so the geometry can be
 * rebuilt without knowing the build mod.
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

// Movement of the build mod parts, used to place arrows along it.
struct BuildModMovement
{
    bool      valid = false;
    bool      push  = false;    // arrow for the step where the parts go into place
    QVector3D moved;            // average position of the moved parts
    QVector3D placed;           // average position of the parts in place
    QVector3D view  = QVector3D(0.61f, -0.5f, -0.61f);
    // each moved part: its moved and final position. Parts that move along their own
    // up axis use the bottom centre (anti-studs) and, in place, the studs below it.
    struct Part { QString name; QVector3D moved; QVector3D placed; };
    QList<Part> parts;
    // moved / placed position for arrow part index part (-1: all parts, average)
    QVector3D movedOf(int part) const  { return part >= 0 && part < parts.size() ? parts.at(part).moved : moved; }
    QVector3D placedOf(int part) const { return part >= 0 && part < parts.size() ? parts.at(part).placed : placed; }
};

struct BuildModArrow
{
    enum Style { Flat, Round };
    enum Placement { Along, Free };

    int       color    = 4;     // LDraw colour code
    QVector3D from;             // tail, LDraw coordinates (LDU)
    QVector3D to;               // tip of the arrow head
    double    diameter = 4.0;   // shaft width (flat) or diameter (round), LDU
    Style     style    = Flat;
    QVector3D view     = QVector3D(0.61f, -0.5f, -0.61f); // towards the camera, model coordinates (flat style)
    Placement placement = Free;
    double    length   = 60.0;  // ALONG: arrow length
    double    gap      = 10.0;  // ALONG: distance between arrow tip and the parts' end position
    double    shift    = 0.0;   // ALONG: sideways shift (on screen)
    bool      reverse  = false; // ALONG: point against the movement
    double    roll     = 0.0;   // flat arrow: rotation around its own axis, degrees
    int       part     = -1;    // ALONG: moved part the arrow follows (index), -1: all parts
    QString   partName;         // arrow part file (lpub3d-bb-arrow-N.ldr); empty: loose lines (old format)

    // ALONG: set from and to from the movement
    void place(const BuildModMovement &movement);
    // arrow along the movement with sensible defaults
    static BuildModArrow defaultArrow(const BuildModMovement &movement, int part = -1);

    QString     beginLine() const;
    QStringList geometry() const;
    QStringList lines() const;  // begin line + part line (or geometry) + end line
    QVector3D   widthDirection() const;   // across the arrow (flat arrow plane)
    QStringList partContents() const;     // arrow part file: geometry in arrow coordinates
    // reads an arrow block (BEGIN .. END lines); a part line sets place and turn
    static bool parseBlock(const QStringList &block, const QVector3D &view, BuildModArrow &arrow);
    static bool isPartLine(const QString &line);
    static double rollFor(const QVector3D &d, const QVector3D &w, const QVector3D &view);

    static bool parseBeginLine(const QString &line, BuildModArrow &arrow);
    static bool isBeginLine(const QString &line);
    static bool isEndLine(const QString &line);
};

class QListWidget;
class QComboBox;
class QDoubleSpinBox;
class QSlider;
class QPushButton;
class QLabel;

class BuildModArrowDialog : public QDialog
{
    Q_OBJECT
public:
    enum { Apply = 2 };  // dialog result: write the arrows and open the dialog again

    BuildModArrowDialog(const QList<BuildModArrow> &arrows,
                        const BuildModMovement &movement,
                        const QString &title,
                        QWidget *parent = nullptr);
    QList<BuildModArrow> arrows() const;
    void selectRow(int row);
    int currentRow() const;

private slots:
    void addArrow();
    void removeArrow();
    void reverseArrow();
    void chooseColour();
    void currentChanged(int row);
    void panelChanged();

private:
    QDoubleSpinBox *addSlider(class QGridLayout *grid, int row, const QString &label,
                              double min, double max, const QString &toolTip);
    void loadPanel();
    void refreshList();
    void updateColourButton();

    QList<BuildModArrow> mArrows;
    BuildModMovement     mMovement;
    int                  mCurrent = -1;
    bool                 mLoading = false;

    QListWidget    *mList;
    QComboBox      *mPlacement;
    QComboBox      *mPart;
    QDoubleSpinBox *mLength, *mGap, *mShift, *mRoll, *mWidth;
    QDoubleSpinBox *mFrom[3], *mTo[3];
    QComboBox      *mStyle;
    QPushButton    *mColour;
    QLabel         *mAlongNote;
};

// Menu labels for the arrow places in the step: the moved parts of a build mod
// (BUILD_MOD BEGIN) and/or the parts going into place (BUILD_MOD REMOVE).
QStringList buildModArrowMenuLabels(Step *step);

// Opens the arrow dialog for arrow place targetIndex (see buildModArrowMenuLabels)
// and writes the result to the model file.
void editBuildModArrows(Step *step, int targetIndex, QWidget *parent = nullptr);

// What Create Build Modification does with arrows: ask, always add or never add.
enum CreateArrowsChoice { CreateArrowsAsk = 0, CreateArrowsAlways = 1, CreateArrowsNever = 2 };
CreateArrowsChoice createBuildModArrowsChoice();
void setCreateBuildModArrowsChoice(CreateArrowsChoice choice);

// After a new build mod is written: asks "Add arrow?" (unless the choice is remembered)
// and inserts a default arrow for each moved part before BUILD_MOD END_MOD. Call it inside
// the macro that creates the build mod, so one undo removes both. Returns the lines added.
int offerBuildModArrows(Step *step, const QString &modelName, int modelIndex, const QString &key,
                        QWidget *parent = nullptr);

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

// Visual Editor: arrows are shown there as pieces that can be moved and rotated.
struct BuildModArrowPiece
{
    QString id;           // piece file name
    float   numbers[12];  // LDraw type 1 position and matrix (viewer coordinates)
};

bool isBuildModArrowPiece(const QString &id);

// Replaces the arrow lines of the step in the rotated viewer content by pieces.
void addBuildModArrowPieces(Step *step, const QString &viewerStepKey,
                            const QStringList &csiParts, QStringList &rotatedParts);

// Writes the moved arrow pieces back to the model file; returns the number of arrows saved.
int saveBuildModArrowPieces(Step *step, const QString &viewerStepKey,
                            const QList<BuildModArrowPiece> &pieces);

// Returns the number of arrow pieces moved or rotated in the Visual Editor (nothing is written).
int countMovedBuildModArrowPieces(Step *step, const QString &viewerStepKey,
                                  const QList<BuildModArrowPiece> &pieces);

// Places arrow pieceId with its tail at tail and, when hasTip, its tip at tip
// (viewer coordinates); without a tip the arrow keeps its direction and length.
int placeBuildModArrow(Step *step, const QString &viewerStepKey, const QString &pieceId,
                       const QVector3D &tail, bool hasTip, const QVector3D &tip);

#endif // BUILDMODARROW_H
