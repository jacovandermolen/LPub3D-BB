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

#include "buildmodarrow.h"

#include <QCheckBox>
#include <QComboBox>
#include <QSettings>
#include <QGridLayout>
#include <QListWidget>
#include <QHash>
#include <QMatrix4x4>
#include <algorithm>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QtMath>

#include "lpub.h"
#include "step.h"
#include "color.h"
#include "paths.h"
#include "ldrawcolordialog.h"
#include "lc_colors.h"
#include "version.h"
#include "declarations.h"
#include "lc_application.h"
#include "lc_library.h"
#include "pieceinf.h"

namespace {

const int ArrowSegments = 16;   // facets around the shaft and head


QString num(double value)
{
    // LDraw style number: up to 3 decimals, no trailing zeros, no "-0"
    if (qAbs(value) < 0.0005)
        value = 0.0;
    QString s = QString::number(value, 'f', 3);
    if (s.contains('.')) {
        while (s.endsWith('0'))
            s.chop(1);
        if (s.endsWith('.'))
            s.chop(1);
    }
    return s;
}

QString num6(double value)
{
    if (qAbs(value) < 0.0000005)
        value = 0.0;
    QString s = QString::number(value, 'f', 6);
    if (s.contains('.')) {
        while (s.endsWith('0'))
            s.chop(1);
        if (s.endsWith('.'))
            s.chop(1);
    }
    return s;
}

QString vec(const QVector3D &v)
{
    return QString("%1 %2 %3").arg(num(v.x()), num(v.y()), num(v.z()));
}

} // namespace

/* ------------------ BuildModArrow ------------------ */

QString BuildModArrow::beginLine() const
{
    return QString("0 !LPUB ARROW BEGIN COLOR %1 FROM %2 TO %3 DIAMETER %4 STYLE %5")
            .arg(color).arg(vec(from), vec(to), num(diameter),
                            style == Flat ? QStringLiteral("FLAT") : QStringLiteral("ROUND"))
            + (placement == Along
               ? QString(" PLACE ALONG LENGTH %1 GAP %2 SHIFT %3%4")
                 .arg(num(length), num(gap), num(shift), reverse ? QStringLiteral(" REVERSE") : QString())
               : QString())
            + (qAbs(roll) > 0.001 ? QString(" ROLL %1").arg(num(roll)) : QString())
            + (placement == Along && part >= 0 ? QString(" PART %1").arg(part + 1) : QString());
}

bool BuildModArrow::isBeginLine(const QString &line)
{
    static const QRegularExpression rx("^\\s*0\\s+!?LPUB\\s+ARROW\\s+BEGIN\\b", QRegularExpression::CaseInsensitiveOption);
    return rx.match(line).hasMatch();
}

bool BuildModArrow::isEndLine(const QString &line)
{
    static const QRegularExpression rx("^\\s*0\\s+!?LPUB\\s+ARROW\\s+END\\b", QRegularExpression::CaseInsensitiveOption);
    return rx.match(line).hasMatch();
}

bool BuildModArrow::parseBeginLine(const QString &line, BuildModArrow &arrow)
{
    if (!isBeginLine(line))
        return false;
    const QStringList t = line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    BuildModArrow a;
    a.style = Round;  // arrows written before STYLE existed are round
    bool ok = true;
    for (int i = 4; i < t.size() && ok; ++i) {
        const QString key = t.at(i).toUpper();
        if (key == "COLOR" && i + 1 < t.size()) {
            a.color = t.at(++i).toInt(&ok);
        } else if ((key == "FROM" || key == "TO") && i + 3 < t.size()) {
            bool okX, okY, okZ;
            QVector3D v(t.at(i + 1).toFloat(&okX), t.at(i + 2).toFloat(&okY), t.at(i + 3).toFloat(&okZ));
            ok = okX && okY && okZ;
            if (key == "FROM")
                a.from = v;
            else
                a.to = v;
            i += 3;
        } else if (key == "DIAMETER" && i + 1 < t.size()) {
            a.diameter = t.at(++i).toDouble(&ok);
        } else if (key == "STYLE" && i + 1 < t.size()) {
            a.style = t.at(++i).toUpper() == QLatin1String("ROUND") ? Round : Flat;
        } else if (key == "PLACE" && i + 1 < t.size()) {
            a.placement = t.at(++i).toUpper() == QLatin1String("ALONG") ? Along : Free;
        } else if (key == "LENGTH" && i + 1 < t.size()) {
            a.length = t.at(++i).toDouble(&ok);
        } else if (key == "GAP" && i + 1 < t.size()) {
            a.gap = t.at(++i).toDouble(&ok);
        } else if (key == "SHIFT" && i + 1 < t.size()) {
            a.shift = t.at(++i).toDouble(&ok);
        } else if (key == "REVERSE") {
            a.reverse = true;
        } else if (key == "ROLL" && i + 1 < t.size()) {
            a.roll = t.at(++i).toDouble(&ok);
        } else if (key == "PART" && i + 1 < t.size()) {
            a.part = t.at(++i).toInt(&ok) - 1;
        }
    }
    if (ok)
        arrow = a;
    return ok;
}

/*
 * The arrow is a round shaft (cylinder) with a cone as head, made of
 * triangles and quads. Edge lines (type 2) outline the tail cap and the head
 * base; conditional lines (type 5) give the shaft and cone their silhouette.
 */
QStringList BuildModArrow::geometry() const
{
    QStringList out;

    const QVector3D axis = to - from;
    const float length = axis.length();
    if (length < 0.001f || diameter <= 0.0)
        return out;

    const QVector3D d = axis / length;

    if (style == Flat) {
        /*
         * Flat arrow like in printed instructions: a shaft (quad) and a
         * triangular head in the plane through the arrow that faces the
         * camera best, no edge lines.
         */
        QVector3D w = QVector3D::crossProduct(d, view);
        if (w.length() < 0.001f)   // arrow points at the camera
            w = QVector3D::crossProduct(d, qAbs(d.y()) < 0.9f ? QVector3D(0, 1, 0) : QVector3D(1, 0, 0));
        w.normalize();
        if (qAbs(roll) > 0.001) {
            // turn the arrow plane around the arrow axis
            QMatrix4x4 rotation;
            rotation.rotate(float(roll), d);
            w = rotation.map(w).normalized();
        }

        const float halfWidth = float(diameter) / 2.0f;
        const float headWidth = float(diameter) * 1.25f;   // half width of the head
        float headLength = float(diameter) * 3.0f;
        if (headLength > length * 0.6f)
            headLength = length * 0.6f;
        const QVector3D neck = to - d * headLength;
        const QString c = QString::number(color);

        out << QString("4 %1 %2 %3 %4 %5").arg(c, vec(from + w * halfWidth), vec(neck + w * halfWidth),
                                                   vec(neck - w * halfWidth), vec(from - w * halfWidth));
        out << QString("3 %1 %2 %3 %4").arg(c, vec(neck + w * headWidth), vec(to), vec(neck - w * headWidth));
        return out;
    }

    // perpendicular basis u, v
    QVector3D helper = qAbs(d.y()) < 0.9f ? QVector3D(0, 1, 0) : QVector3D(1, 0, 0);
    const QVector3D u = QVector3D::crossProduct(d, helper).normalized();
    const QVector3D v = QVector3D::crossProduct(d, u).normalized();

    const float r     = float(diameter) / 2.0f;            // shaft radius
    const float R     = float(diameter) * 1.25f;           // head radius
    float headLength  = float(diameter) * 3.5f;
    if (headLength > length * 0.6f)
        headLength = length * 0.6f;

    const QVector3D shaftEnd = to - d * headLength;

    auto ring = [&](const QVector3D &centre, float radius) {
        QVector<QVector3D> pts;
        for (int i = 0; i < ArrowSegments; ++i) {
            const double a = 2.0 * M_PI * i / ArrowSegments;
            pts << centre + (u * float(qCos(a)) + v * float(qSin(a))) * radius;
        }
        return pts;
    };

    const QVector<QVector3D> tail  = ring(from, r);
    const QVector<QVector3D> neck  = ring(shaftEnd, r);
    const QVector<QVector3D> base  = ring(shaftEnd, R);
    const QString c = QString::number(color);
    const QString e = QStringLiteral("24");          // edge colour

    for (int i = 0; i < ArrowSegments; ++i) {
        const int n = (i + 1) % ArrowSegments;
        const int p = (i + ArrowSegments - 1) % ArrowSegments;

        // tail cap
        out << QString("3 %1 %2 %3 %4").arg(c, vec(from), vec(tail[n]), vec(tail[i]));
        // shaft
        out << QString("4 %1 %2 %3 %4 %5").arg(c, vec(tail[i]), vec(tail[n]), vec(neck[n]), vec(neck[i]));
        // back of the head (annulus between shaft and head radius)
        out << QString("4 %1 %2 %3 %4 %5").arg(c, vec(neck[i]), vec(neck[n]), vec(base[n]), vec(base[i]));
        // cone
        out << QString("3 %1 %2 %3 %4").arg(c, vec(base[i]), vec(base[n]), vec(to));

        // outlines
        out << QString("2 %1 %2 %3").arg(e, vec(tail[i]), vec(tail[n]));
        out << QString("2 %1 %2 %3").arg(e, vec(base[i]), vec(base[n]));
        out << QString("5 %1 %2 %3 %4 %5").arg(e, vec(tail[i]), vec(neck[i]), vec(tail[p]), vec(tail[n]));
        out << QString("5 %1 %2 %3 %4 %5").arg(e, vec(base[i]), vec(to), vec(base[p]), vec(base[n]));
    }

    return out;
}

/*
 * Arrow along the movement of the parts (moved -> placed):
 *  - moved parts step: the point stops gap before the final position;
 *  - push step: the point stops gap before the old (moved) position.
 * shift moves the arrow sideways on screen, reverse lets it point back.
 */
void BuildModArrow::place(const BuildModMovement &movement)
{
    if (!movement.valid)
        return;
    const QVector3D moved  = movement.movedOf(part);
    const QVector3D placed = movement.placedOf(part);
    QVector3D d = placed - moved;
    if (d.length() < 0.001f)
        return;
    d.normalize();

    QVector3D side = QVector3D::crossProduct(d, movement.view);
    if (side.length() < 0.001f)
        side = QVector3D::crossProduct(d, qAbs(d.y()) < 0.9f ? QVector3D(0, 1, 0) : QVector3D(1, 0, 0));
    side.normalize();

    const QVector3D end = movement.push ? moved : placed;
    to   = end - d * float(gap) + side * float(shift);
    from = to - d * float(length);
    if (reverse)
        std::swap(from, to);
}

BuildModArrow BuildModArrow::defaultArrow(const BuildModMovement &movement, int part)
{
    BuildModArrow arrow;
    arrow.view = movement.view;
    arrow.part = part >= 0 && part < movement.parts.size() ? part : -1;
    if (movement.valid) {
        const float distance = (movement.placedOf(arrow.part) - movement.movedOf(arrow.part)).length();
        arrow.placement = Along;
        if (movement.push) {
            // behind the parts, pushing them in
            arrow.length = 50.0;
            arrow.gap    = 10.0;
        } else if (distance < 40.0f) {
            // parts put in loosely (e.g. a pin halfway in): behind the parts
            arrow.length = 50.0;
            arrow.gap    = qRound(distance + 10.0f);
        } else {
            // parts lifted away: in the gap between the parts and their place
            arrow.length = qRound(distance * 0.6f);
            arrow.gap    = qRound(distance * 0.2f);
        }
        arrow.place(movement);
    } else {
        arrow.placement = Free;
        arrow.from = movement.moved + QVector3D(0, -80, 0);
        arrow.to   = movement.moved;
    }
    return arrow;
}

QStringList BuildModArrow::lines() const
{
    QStringList out;
    out << beginLine();
    if (partName.isEmpty()) {
        out << geometry();
    } else {
        // one part line, so other LDraw editors see the arrow as a movable part;
        // PLI IGN keeps it out of the parts list and the BOM
        const QVector3D axis = to - from;
        const QVector3D d = axis.length() > 0.001f ? axis.normalized() : QVector3D(1, 0, 0);
        const QVector3D w = widthDirection();
        const QVector3D n = QVector3D::crossProduct(d, w);
        out << QStringLiteral("0 !LPUB PLI BEGIN IGN");
        out << QString("1 %1 %2 %3 %4 %5 %6 %7 %8 %9 %10 %11 %12 %13 %14")
               .arg(color)
               .arg(num(from.x()), num(from.y()), num(from.z()))
               .arg(num6(d.x()), num6(w.x()), num6(n.x()))
               .arg(num6(d.y()), num6(w.y()), num6(n.y()))
               .arg(num6(d.z()), num6(w.z()), num6(n.z()))
               .arg(partName);
        out << QStringLiteral("0 !LPUB PLI END");
    }
    out << QStringLiteral("0 !LPUB ARROW END");
    return out;
}

QVector3D BuildModArrow::widthDirection() const
{
    const QVector3D axis = to - from;
    const QVector3D d = axis.length() > 0.001f ? axis.normalized() : QVector3D(1, 0, 0);
    if (style == Flat) {
        QVector3D w = QVector3D::crossProduct(d, view);
        if (w.length() < 0.001f)
            w = QVector3D::crossProduct(d, qAbs(d.y()) < 0.9f ? QVector3D(0, 1, 0) : QVector3D(1, 0, 0));
        w.normalize();
        if (qAbs(roll) > 0.001) {
            QMatrix4x4 rotation;
            rotation.rotate(float(roll), d);
            w = rotation.map(w).normalized();
        }
        return w;
    }
    return QVector3D::crossProduct(d, qAbs(d.y()) < 0.9f ? QVector3D(0, 1, 0) : QVector3D(1, 0, 0)).normalized();
}

QStringList BuildModArrow::partContents() const
{
    // the same arrow along +X, flat in the X-Y plane, in the colour of the part line
    BuildModArrow local = *this;
    local.from  = QVector3D(0, 0, 0);
    local.to    = QVector3D((to - from).length(), 0, 0);
    local.view  = QVector3D(0, 0, -1);
    local.roll  = 0.0;
    local.color = 16;
    QStringList out;
    out << QString("0 Build mod arrow")
        << QString("0 Name: %1").arg(partName)
        << QString("0 Author: %1").arg(QLatin1String(VER_PRODUCTNAME_STR))
        << QStringLiteral("0 !LDRAW_ORG Unofficial_Part")
        << QStringLiteral("0 BFC NOCERTIFY");
    out << local.geometry();
    return out;
}

bool BuildModArrow::isPartLine(const QString &line)
{
    const QStringList t = line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    return t.size() >= 15 && t.at(0) == QLatin1String("1") && isBuildModArrowPiece(t.at(14));
}

double BuildModArrow::rollFor(const QVector3D &d, const QVector3D &w, const QVector3D &view)
{
    QVector3D w0 = QVector3D::crossProduct(d, view);
    if (w0.length() < 0.001f)
        w0 = QVector3D::crossProduct(d, qAbs(d.y()) < 0.9f ? QVector3D(0, 1, 0) : QVector3D(1, 0, 0));
    w0.normalize();
    double roll = qRadiansToDegrees(qAtan2(double(QVector3D::dotProduct(QVector3D::crossProduct(w0, w), d)),
                                           double(QVector3D::dotProduct(w0, w))));
    // the flat arrow looks the same when turned half a round
    if (roll > 90.0)
        roll -= 180.0;
    else if (roll < -90.0)
        roll += 180.0;
    return qRound(roll * 10.0) / 10.0;
}

bool BuildModArrow::parseBlock(const QStringList &block, const QVector3D &view, BuildModArrow &arrow)
{
    if (block.isEmpty() || !parseBeginLine(block.first(), arrow))
        return false;
    for (const QString &line : block) {
        if (!isPartLine(line))
            continue;
        const QStringList t = line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        // the part line wins: it may have been moved in another editor
        const float length = (arrow.to - arrow.from).length();
        const QVector3D pos(t.at(2).toFloat(), t.at(3).toFloat(), t.at(4).toFloat());
        const QVector3D d = QVector3D(t.at(5).toFloat(), t.at(8).toFloat(), t.at(11).toFloat()).normalized();
        const QVector3D w = QVector3D(t.at(6).toFloat(), t.at(9).toFloat(), t.at(12).toFloat()).normalized();
        arrow.partName = t.at(14);
        arrow.color = t.at(1).toInt();
        arrow.view = view;
        if ((arrow.from - pos).length() > 0.01f ||
            (arrow.to - (pos + d * length)).length() > 0.01f) {
            arrow.placement = Free;
            arrow.from = pos;
            arrow.to = pos + d * length;
        }
        if (arrow.style == Flat)
            arrow.roll = rollFor(d, w, view);
        break;
    }
    return true;
}

/* ------------------ BuildModArrowDialog ------------------ */

BuildModArrowDialog::BuildModArrowDialog(
        const QList<BuildModArrow> &arrows,
        const BuildModMovement &movement,
        const QString &title,
        QWidget *parent)
    : QDialog(parent), mArrows(arrows), mMovement(movement)
{
    setWindowTitle(tr("Build Modification Arrows"));

    QVBoxLayout *layout = new QVBoxLayout(this);

    QLabel *info = new QLabel(tr("Arrows for build modification <b>%1</b>. "
                                 "Arrows are drawn in the model, so they are hidden behind bricks and can "
                                 "pass through holes. An arrow is only shown in this step.<br>"
                                 "Click <b>Apply</b> to see the result on the page while you adjust the arrows.")
                              .arg(title.toHtmlEscaped()), this);
    info->setWordWrap(true);
    layout->addWidget(info);

    QHBoxLayout *body = new QHBoxLayout;
    layout->addLayout(body);

    // arrow list
    QVBoxLayout *left = new QVBoxLayout;
    mList = new QListWidget(this);
    mList->setMaximumWidth(160);
    left->addWidget(mList);
    QPushButton *add = new QPushButton(tr("Add Arrow"), this);
    QPushButton *remove = new QPushButton(tr("Remove Arrow"), this);
    left->addWidget(add);
    left->addWidget(remove);
    body->addLayout(left);
    connect(add, &QPushButton::clicked, this, &BuildModArrowDialog::addArrow);
    connect(remove, &QPushButton::clicked, this, &BuildModArrowDialog::removeArrow);
    connect(mList, &QListWidget::currentRowChanged, this, &BuildModArrowDialog::currentChanged);

    // arrow settings
    QGridLayout *grid = new QGridLayout;
    body->addLayout(grid, 1);
    int row = 0;

    grid->addWidget(new QLabel(tr("Placement"), this), row, 0);
    mPlacement = new QComboBox(this);
    mPlacement->addItems({ tr("Along the movement"), tr("Free (coordinates)") });
    grid->addWidget(mPlacement, row++, 1, 1, 2);
    connect(mPlacement, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &BuildModArrowDialog::panelChanged);

    mAlongNote = new QLabel(this);
    mAlongNote->setWordWrap(true);
    grid->addWidget(mAlongNote, row++, 0, 1, 3);

    // with more moved parts, an arrow can follow one of them
    QLabel *partLabel = new QLabel(tr("Follow part"), this);
    grid->addWidget(partLabel, row, 0);
    mPart = new QComboBox(this);
    mPart->addItem(tr("All moved parts (middle)"));
    for (int i = 0; i < mMovement.parts.size(); ++i)
        mPart->addItem(tr("Part %1: %2").arg(i + 1).arg(mMovement.parts.at(i).name));
    mPart->setToolTip(tr("The part whose movement the arrow follows"));
    grid->addWidget(mPart, row++, 1, 1, 2);
    partLabel->setVisible(mMovement.parts.size() > 1);
    mPart->setVisible(mMovement.parts.size() > 1);
    connect(mPart, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &BuildModArrowDialog::panelChanged);

    mLength = addSlider(grid, row++, tr("Length"), 1, 400, tr("Length of the arrow (LDU)"));
    mGap    = addSlider(grid, row++, tr("Distance to part"), -200, 200,
                        tr("Distance between the arrow point and the end position of the parts (LDU)"));
    mShift  = addSlider(grid, row++, tr("Sideways"), -200, 200,
                        tr("Move the arrow sideways (on screen), e.g. so it does not run through the part (LDU)"));
    mRoll   = addSlider(grid, row++, tr("Rotate around axis"), -180, 180,
                        tr("Turn a flat arrow around its own axis (degrees); 0 faces the camera"));
    mWidth  = addSlider(grid, row++, tr("Width"), 1, 40, tr("Width of the arrow shaft (LDU)"));

    QPushButton *reverse = new QPushButton(tr("Reverse Direction"), this);
    grid->addWidget(reverse, row++, 1);
    connect(reverse, &QPushButton::clicked, this, &BuildModArrowDialog::reverseArrow);

    const QString axes[3] = { QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("Z") };
    QHBoxLayout *fromBox = new QHBoxLayout, *toBox = new QHBoxLayout;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 2; ++j) {
            QDoubleSpinBox *spin = new QDoubleSpinBox(this);
            spin->setRange(-100000, 100000);
            spin->setDecimals(1);
            spin->setPrefix(axes[i] + QStringLiteral(" "));
            (j ? toBox : fromBox)->addWidget(spin);
            (j ? mTo : mFrom)[i] = spin;
            connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &BuildModArrowDialog::panelChanged);
        }
    }
    grid->addWidget(new QLabel(tr("From (LDU)"), this), row, 0);
    grid->addLayout(fromBox, row++, 1, 1, 2);
    grid->addWidget(new QLabel(tr("To (LDU)"), this), row, 0);
    grid->addLayout(toBox, row++, 1, 1, 2);

    grid->addWidget(new QLabel(tr("Style"), this), row, 0);
    mStyle = new QComboBox(this);
    mStyle->addItems({ tr("Flat (like printed instructions)"), tr("Round (3D)") });
    grid->addWidget(mStyle, row++, 1, 1, 2);
    connect(mStyle, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &BuildModArrowDialog::panelChanged);

    grid->addWidget(new QLabel(tr("Colour"), this), row, 0);
    mColour = new QPushButton(this);
    grid->addWidget(mColour, row++, 1, 1, 2);
    connect(mColour, &QPushButton::clicked, this, &BuildModArrowDialog::chooseColour);

    // what Create Build Modification does with arrows (the choice of its question)
    QHBoxLayout *createRow = new QHBoxLayout;
    createRow->addWidget(new QLabel(tr("New build modifications:"), this));
    QComboBox *createChoice = new QComboBox(this);
    createChoice->addItems({ tr("Ask \"Add arrow?\""), tr("Always add arrows"), tr("Never add arrows") });
    createChoice->setCurrentIndex(int(createBuildModArrowsChoice()));
    createChoice->setToolTip(tr("What happens when you create a build modification in the Visual Editor"));
    createRow->addWidget(createChoice, 1);
    layout->addLayout(createRow);
    connect(createChoice, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [] (int index) {
        setCreateBuildModArrowsChoice(CreateArrowsChoice(index));
    });

    QDialogButtonBox *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Apply | QDialogButtonBox::Cancel, this);
    connect(box, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(box->button(QDialogButtonBox::Apply), &QPushButton::clicked, this, [this] () { done(Apply); });
    layout->addWidget(box);

    if (mArrows.isEmpty()) {
        // one arrow for each moved part (e.g. two identical parts), else one arrow
        if (mMovement.valid && mMovement.parts.size() > 1) {
            for (int i = 0; i < mMovement.parts.size(); ++i)
                mArrows << BuildModArrow::defaultArrow(mMovement, i);
        } else {
            mArrows << BuildModArrow::defaultArrow(mMovement);
        }
    }
    refreshList();
    mList->setCurrentRow(0);
    setMinimumWidth(620);
}

QDoubleSpinBox *BuildModArrowDialog::addSlider(QGridLayout *grid, int row, const QString &label,
                                               double min, double max, const QString &toolTip)
{
    QLabel *text = new QLabel(label, this);
    QSlider *slider = new QSlider(Qt::Horizontal, this);
    QDoubleSpinBox *spin = new QDoubleSpinBox(this);
    slider->setRange(int(min), int(max));
    spin->setRange(min, max);
    spin->setDecimals(1);
    text->setToolTip(toolTip);
    slider->setToolTip(toolTip);
    spin->setToolTip(toolTip);
    grid->addWidget(text, row, 0);
    grid->addWidget(slider, row, 1);
    grid->addWidget(spin, row, 2);
    connect(slider, &QSlider::valueChanged, spin, [spin] (int value) {
        if (int(qRound(spin->value())) != value)
            spin->setValue(value);
    });
    connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), slider, [slider] (double value) {
        QSignalBlocker block(slider);
        slider->setValue(int(qRound(value)));
    });
    connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &BuildModArrowDialog::panelChanged);
    spin->setProperty("slider", QVariant::fromValue<QObject *>(slider));
    return spin;
}

void BuildModArrowDialog::refreshList()
{
    QSignalBlocker block(mList);
    const int row = mList->currentRow();
    mList->clear();
    for (int i = 0; i < mArrows.size(); ++i)
        mList->addItem(tr("Arrow %1").arg(i + 1));
    if (row >= 0 && row < mArrows.size())
        mList->setCurrentRow(row);
}

void BuildModArrowDialog::currentChanged(int row)
{
    mCurrent = row;
    loadPanel();
}

void BuildModArrowDialog::loadPanel()
{
    const bool valid = mCurrent >= 0 && mCurrent < mArrows.size();
    for (QWidget *w : findChildren<QWidget *>())
        if (w != mList && !qobject_cast<QDialogButtonBox *>(w) && !qobject_cast<QDialogButtonBox *>(w->parentWidget()) &&
            !qobject_cast<QLabel *>(w) && qobject_cast<QPushButton *>(w) == nullptr)
            w->setEnabled(valid);
    if (!valid)
        return;

    mLoading = true;
    BuildModArrow &arrow = mArrows[mCurrent];
    if (arrow.placement == BuildModArrow::Along && mMovement.valid)
        arrow.place(mMovement);
    mPlacement->setCurrentIndex(arrow.placement == BuildModArrow::Along ? 0 : 1);
    mPart->setCurrentIndex(arrow.part >= 0 && arrow.part < mMovement.parts.size() ? arrow.part + 1 : 0);
    mLength->setValue(arrow.length);
    mGap->setValue(arrow.gap);
    mShift->setValue(arrow.shift);
    mRoll->setValue(arrow.roll);
    mWidth->setValue(arrow.diameter);
    for (int i = 0; i < 3; ++i) {
        mFrom[i]->setValue(double(arrow.from[i]));
        mTo[i]->setValue(double(arrow.to[i]));
    }
    mStyle->setCurrentIndex(arrow.style == BuildModArrow::Round ? 1 : 0);
    mLoading = false;
    panelChanged();
    updateColourButton();
}

void BuildModArrowDialog::panelChanged()
{
    if (mLoading || mCurrent < 0 || mCurrent >= mArrows.size())
        return;

    BuildModArrow &arrow = mArrows[mCurrent];
    const bool along = mPlacement->currentIndex() == 0 && mMovement.valid;
    if (mPlacement->currentIndex() == 0 && !mMovement.valid) {
        mLoading = true;
        mPlacement->setCurrentIndex(1);
        mLoading = false;
    }
    const bool becameAlong = along && arrow.placement == BuildModArrow::Free;
    arrow.placement = along ? BuildModArrow::Along : BuildModArrow::Free;
    arrow.part      = mPart->currentIndex() - 1;
    arrow.length    = mLength->value();
    arrow.gap       = mGap->value();
    arrow.shift     = mShift->value();
    if (becameAlong) {
        // the length and distance of a free arrow do not fit the movement: start from the defaults
        const BuildModArrow fitting = BuildModArrow::defaultArrow(mMovement, arrow.part);
        arrow.length = fitting.length;
        arrow.gap    = fitting.gap;
        arrow.shift  = 0.0;
        mLoading = true;
        mLength->setValue(arrow.length);
        mGap->setValue(arrow.gap);
        mShift->setValue(arrow.shift);
        mLoading = false;
    }
    arrow.roll      = mRoll->value();
    arrow.diameter  = mWidth->value();
    arrow.style     = mStyle->currentIndex() == 1 ? BuildModArrow::Round : BuildModArrow::Flat;

    if (along) {
        arrow.place(mMovement);
        mLoading = true;
        for (int i = 0; i < 3; ++i) {
            mFrom[i]->setValue(double(arrow.from[i]));
            mTo[i]->setValue(double(arrow.to[i]));
        }
        mLoading = false;
    } else {
        arrow.from = QVector3D(float(mFrom[0]->value()), float(mFrom[1]->value()), float(mFrom[2]->value()));
        arrow.to   = QVector3D(float(mTo[0]->value()), float(mTo[1]->value()), float(mTo[2]->value()));
    }

    auto enable = [] (QDoubleSpinBox *spin, bool on) {
        spin->setEnabled(on);
        if (QWidget *slider = qobject_cast<QWidget *>(spin->property("slider").value<QObject *>()))
            slider->setEnabled(on);
    };
    enable(mLength, along);
    enable(mGap, along);
    enable(mShift, along);
    enable(mRoll, arrow.style == BuildModArrow::Flat);
    enable(mWidth, true);
    mPart->setEnabled(along);
    for (int i = 0; i < 3; ++i) {
        mFrom[i]->setEnabled(!along);
        mTo[i]->setEnabled(!along);
    }

    mAlongNote->setText(!mMovement.valid
                        ? tr("<i>The movement of the parts is not known; use free placement.</i>")
                        : along ? (mMovement.push
                                   ? tr("<i>The arrow points the way the parts are pushed and stops before their old position.</i>")
                                   : tr("<i>The arrow follows the movement of the parts to their final position.</i>"))
                                : QString());
}

void BuildModArrowDialog::updateColourButton()
{
    if (mCurrent < 0 || mCurrent >= mArrows.size())
        return;
    const QString code = QString::number(mArrows[mCurrent].color);
    const QString name = LDrawColor::name(code);
    mColour->setText(name.isEmpty() ? code : QString("%1 (%2)").arg(code, name));
    const QColor color = LDrawColor::color(code);
    if (color.isValid())
        mColour->setStyleSheet(QString("background-color: %1; color: %2;")
                               .arg(color.name(), color.lightness() < 128 ? "white" : "black"));
}

void BuildModArrowDialog::chooseColour()
{
    if (mCurrent < 0 || mCurrent >= mArrows.size())
        return;
    int colorIndex = -1;
    const QColor newColor = LDrawColorDialog::getLDrawColor(mArrows[mCurrent].color, colorIndex, this);
    if (newColor.isValid() && colorIndex >= 0) {
        mArrows[mCurrent].color = lcGetColorCode(colorIndex);
        updateColourButton();
    }
}

void BuildModArrowDialog::addArrow()
{
    // new arrow: for a moved part that has no arrow yet, else a copy of the selected
    // one, shifted a bit, or the default
    BuildModArrow arrow = BuildModArrow::defaultArrow(mMovement);
    int freePart = -1;
    for (int i = 0; i < mMovement.parts.size() && mMovement.parts.size() > 1 && freePart < 0; ++i) {
        freePart = i;
        for (const BuildModArrow &a : mArrows)
            if (a.part == i)
                freePart = -1;
    }
    if (mMovement.valid && freePart >= 0) {
        arrow = BuildModArrow::defaultArrow(mMovement, freePart);
        if (mCurrent >= 0 && mCurrent < mArrows.size()) {
            const BuildModArrow &current = mArrows[mCurrent];
            arrow.color = current.color; arrow.diameter = current.diameter; arrow.style = current.style; arrow.roll = current.roll;
        }
    } else if (mCurrent >= 0 && mCurrent < mArrows.size()) {
        arrow = mArrows[mCurrent];
        arrow.partName.clear();   // its own arrow part, or both arrows move together
        arrow.shift += 20.0;
        arrow.from += QVector3D(20, 0, 0);
        arrow.to   += QVector3D(20, 0, 0);
    }
    mArrows << arrow;
    refreshList();
    mList->setCurrentRow(mArrows.size() - 1);
}

void BuildModArrowDialog::removeArrow()
{
    if (mCurrent < 0 || mCurrent >= mArrows.size())
        return;
    mArrows.removeAt(mCurrent);
    refreshList();
    mList->setCurrentRow(qMin(mCurrent, mArrows.size() - 1));
    if (mArrows.isEmpty()) {
        mCurrent = -1;
        loadPanel();
    }
}

void BuildModArrowDialog::reverseArrow()
{
    if (mCurrent < 0 || mCurrent >= mArrows.size())
        return;
    BuildModArrow &arrow = mArrows[mCurrent];
    if (arrow.placement == BuildModArrow::Along) {
        arrow.reverse = !arrow.reverse;
    } else {
        std::swap(arrow.from, arrow.to);
    }
    loadPanel();
}

void BuildModArrowDialog::selectRow(int row)
{
    if (row >= 0 && row < mArrows.size())
        mList->setCurrentRow(row);
}

int BuildModArrowDialog::currentRow() const
{
    return mCurrent;
}

QList<BuildModArrow> BuildModArrowDialog::arrows() const
{
    QList<BuildModArrow> result;
    for (const BuildModArrow &arrow : mArrows)
        if ((arrow.to - arrow.from).length() > 0.001f)
            result << arrow;
    return result;
}

/* ------------------ file editing ------------------ */

namespace {

/*
 * A place in a step where arrows can live:
 *  - Begin:  inside the modified part of a build mod (BUILD_MOD BEGIN .. END_MOD),
 *            the step where the parts are shown moved;
 *  - Remove: right after BUILD_MOD REMOVE "key", the step where the parts go
 *            to their final place (e.g. a Technic pin that is pushed in).
 * Arrows are only drawn in the step that holds them.
 */
struct ArrowTarget
{
    enum Kind { Begin, Remove };
    Kind    kind        = Begin;
    QString key;
    QString modelName;
    int     modelIndex  = -1;
    int     first       = -1;   // arrow blocks are searched between first and last (exclusive)
    int     last        = -1;
    int     insertAt    = -1;   // new arrows are inserted before this line
};

const QRegularExpression &buildModRx()
{
    static const QRegularExpression rx("^\\s*0\\s+!?LPUB\\s+BUILD_MOD\\s+(BEGIN|END_MOD|END|REMOVE|APPLY)\\b\\s*(.*)$",
                                       QRegularExpression::CaseInsensitiveOption);
    return rx;
}

QString readModelLine(const QString &modelName, int modelIndex, int lineNumber)
{
    return gui->readLine(Where(modelName, modelIndex, lineNumber));
}

// Last line of the step in its model file.
int stepLastLine(Step *step)
{
    const Where top    = step->topOfStep();
    const Where bottom = step->bottomOfStep();
    const int size = lpub->ldrawFile.size(top.modelName);
    int lastLine = bottom.modelName == top.modelName ? bottom.lineNumber : size - 1;
    if (lastLine >= size || lastLine < top.lineNumber)
        lastLine = size - 1;
    return lastLine;
}

QList<ArrowTarget> findArrowTargets(const Where &top, int lastLine)
{
    QList<ArrowTarget> targets;
    if (!Preferences::buildModEnabled)
        return targets;

    ArrowTarget begin;
    ArrowTarget remove;
    bool inBuildMod = false;

    for (int i = top.lineNumber; i <= lastLine; ++i) {
        const QRegularExpressionMatch match = buildModRx().match(readModelLine(top.modelName, top.modelIndex, i));
        if (!match.hasMatch())
            continue;
        const QString action = match.captured(1).toUpper();
        const QString key = match.captured(2).trimmed().remove('"');

        // a REMOVE target ends at the next build mod command
        if (remove.first >= 0 && remove.last < 0)
            remove.last = i;

        if (action == "BEGIN") {
            inBuildMod = true;
            if (begin.first < 0) {
                begin.kind = ArrowTarget::Begin;
                begin.key = key;
                begin.first = i;
            }
        } else if (action == "END_MOD") {
            if (begin.first >= 0 && begin.last < 0) {
                begin.last = i;
                begin.insertAt = i;
            }
        } else if (action == "END") {
            inBuildMod = false;
        } else if (action == "REMOVE" && !inBuildMod && remove.first < 0) {
            remove.kind = ArrowTarget::Remove;
            remove.key = key;
            remove.first = i;
            remove.insertAt = i + 1;
        }
    }
    if (remove.first >= 0 && remove.last < 0)
        remove.last = lastLine + 1;

    for (ArrowTarget *target : { &begin, &remove }) {
        if (target->first >= 0 && target->last > target->first) {
            target->modelName  = top.modelName;
            target->modelIndex = top.modelIndex;
            targets << *target;
        }
    }
    return targets;
}

struct PartLine { QString name; QVector3D pos; QVector3D R[3]; };

// Type 1 lines in [first, last], skipping arrow blocks.
QList<PartLine> partLines(const QString &modelName, int modelIndex, int first, int last)
{
    QList<PartLine> parts;
    bool inArrow = false;
    for (int i = first; i <= last; ++i) {
        const QString line = readModelLine(modelName, modelIndex, i);
        if (BuildModArrow::isBeginLine(line)) { inArrow = true;  continue; }
        if (BuildModArrow::isEndLine(line))   { inArrow = false; continue; }
        if (inArrow)
            continue;
        const QStringList t = line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        if (t.size() < 15 || t.at(0) != "1")
            continue;
        PartLine part;
        part.pos = QVector3D(t.at(2).toFloat(), t.at(3).toFloat(), t.at(4).toFloat());
        for (int r = 0; r < 3; ++r)
            part.R[r] = QVector3D(t.at(5 + 3 * r).toFloat(), t.at(6 + 3 * r).toFloat(), t.at(7 + 3 * r).toFloat());
        part.name = t.mid(14).join(' ');
        parts << part;
    }
    return parts;
}

QVector3D rotate(const QVector3D R[3], const QVector3D &v)
{
    return QVector3D(QVector3D::dotProduct(R[0], v), QVector3D::dotProduct(R[1], v), QVector3D::dotProduct(R[2], v));
}

// Bounding box of a part in its own LDraw coordinates (y down), studs included: min.y is
// the top of the studs, max.y the bottom. A submodel gets the box of its current content.
struct PartBox { QVector3D min, max; bool valid = false; bool model = false; };

PartBox partBox(const QString &name)
{
    static QHash<QString, PartBox> cache;   // parts only: a submodel can change
    const QString key = name.toLower();
    auto it = cache.constFind(key);
    if (it != cache.constEnd())
        return it.value();
    PartBox result;
    lcPiecesLibrary *library = lcGetPiecesLibrary();
    PieceInfo *info = library ? library->FindPiece(name.toLatin1().constData(), nullptr, false, false) : nullptr;
    if (!info || info->IsPlaceholder())
        return result;
    auto take = [&result] (const lcBoundingBox &box) {
        // LeoCAD (x, y, z) = LDraw (x, z, -y)
        if (box.Max.z > box.Min.z) {
            result.min = QVector3D(box.Min.x, -box.Max.z, box.Min.y);
            result.max = QVector3D(box.Max.x, -box.Min.z, box.Max.y);
            result.valid = true;
        }
    };
    if (info->IsModel()) {
        take(info->GetBoundingBox());
        result.model = true;
        return result;
    }
    library->LoadPieceInfo(info, true, true);
    take(info->GetBoundingBox());
    library->ReleasePieceInfo(info);
    cache.insert(key, result);
    return result;
}

// Stud positions across a part (x or z, own coordinates), nearest the middle first. A part:
// 20 LDU apart, on the origin for an odd number of studs, 10 LDU beside it for an even
// number. A submodel: every 10 LDU, the contact test picks the one that connects.
QList<float> studPositions(float min, float max, bool model)
{
    QList<float> positions;
    if (model) {
        for (float p = 10.0f * std::ceil((min + 4.0f) / 10.0f); p < max - 4.0f; p += 10.0f)
            positions << p;
    } else {
        // + 8: a part is 20 LDU per stud, side studs or clips stick out a few LDU at most
        const int studs = qMax(1, int((max - min + 8.0f) / 20.0f));
        const float offset = studs % 2 == 0 ? 10.0f : 0.0f;
        for (int k = -studs; k <= studs; ++k) {
            const float p = offset + 20.0f * k;
            if (p > min + 4.0f && p < max - 4.0f)
                positions << p;
        }
    }
    if (positions.isEmpty())
        positions << (min + max) / 2.0f;
    const float middle = model ? (min + max) / 2.0f : 0.0f;
    std::sort(positions.begin(), positions.end(), [middle] (float a, float b) { return qAbs(a - middle) < qAbs(b - middle); });
    return positions;
}

// World (model) bounding boxes of the parts that are already in place around a build mod
struct WorldBox { QVector3D min, max; };

QList<WorldBox> neighbourBoxes(const QString &modelName, int modelIndex, int lastLine,
                               const QList<QPair<int, int> > &skip)
{
    QList<WorldBox> boxes;
    const QRegularExpression ws("\\s+");
    bool inArrow = false;
    for (int i = 0; i < lastLine; ++i) {
        bool skipped = false;
        for (const QPair<int, int> &range : skip)
            skipped |= i >= range.first && i <= range.second;
        if (skipped)
            continue;
        const QString line = readModelLine(modelName, modelIndex, i);
        if (BuildModArrow::isBeginLine(line)) { inArrow = true;  continue; }
        if (BuildModArrow::isEndLine(line))   { inArrow = false; continue; }
        if (inArrow)
            continue;
        const QStringList t = line.split(ws, Qt::SkipEmptyParts);
        if (t.size() < 15 || t.at(0) != "1")
            continue;
        const PartBox local = partBox(t.mid(14).join(' '));
        if (!local.valid)
            continue;
        const QVector3D pos(t.at(2).toFloat(), t.at(3).toFloat(), t.at(4).toFloat());
        QVector3D R[3];
        for (int r = 0; r < 3; ++r)
            R[r] = QVector3D(t.at(5 + 3 * r).toFloat(), t.at(6 + 3 * r).toFloat(), t.at(7 + 3 * r).toFloat());
        WorldBox box;
        for (int c = 0; c < 8; ++c) {
            const QVector3D corner(c & 1 ? local.max.x() : local.min.x(),
                                   c & 2 ? local.max.y() : local.min.y(),
                                   c & 4 ? local.max.z() : local.min.z());
            const QVector3D w = pos + QVector3D(QVector3D::dotProduct(R[0], corner),
                                                QVector3D::dotProduct(R[1], corner),
                                                QVector3D::dotProduct(R[2], corner));
            if (c == 0) {
                box.min = box.max = w;
            } else {
                box.min = QVector3D(qMin(box.min.x(), w.x()), qMin(box.min.y(), w.y()), qMin(box.min.z(), w.z()));
                box.max = QVector3D(qMax(box.max.x(), w.x()), qMax(box.max.y(), w.y()), qMax(box.max.z(), w.z()));
            }
        }
        boxes << box;
    }
    return boxes;
}

bool insideAny(const QList<WorldBox> &boxes, const QVector3D &p)
{
    for (const WorldBox &b : boxes)
        if (p.x() > b.min.x() + 0.5f && p.x() < b.max.x() - 0.5f &&
            p.y() > b.min.y() + 0.5f && p.y() < b.max.y() - 0.5f &&
            p.z() > b.min.z() + 0.5f && p.z() < b.max.z() - 0.5f)
            return true;
    return false;
}

/*
 * Moved and final position of the parts of build mod key, from its BEGIN .. END block
 * in the model: each moved part is paired with the original line of the same part.
 * A part that moves along its own up axis uses a stud position, preferably one that
 * connects to a part already in place: put on from above, the arrow runs from its
 * anti-stud to the stud below it; pushed on from below, from its stud to the anti-stud
 * above it. A part that moves sideways uses the middle of the part. All in model
 * coordinates, so a ROTSTEP of the step does not matter.
 */
bool buildModMovement(const QString &modelName, int modelIndex, const QString &key, BuildModMovement &movement)
{
    const int size = lpub->ldrawFile.size(modelName);
    int beginLine = -1, endModLine = -1, endLine = -1;
    for (int i = 0; i < size && endLine < 0; ++i) {
        const QRegularExpressionMatch match = buildModRx().match(readModelLine(modelName, modelIndex, i));
        if (!match.hasMatch())
            continue;
        const QString action = match.captured(1).toUpper();
        if (beginLine < 0) {
            if (action == "BEGIN" && match.captured(2).trimmed().remove('"') == key)
                beginLine = i;
        } else if (endModLine < 0) {
            if (action == "END_MOD")
                endModLine = i;
        } else if (action == "END") {
            endLine = i;
        }
    }
    if (endLine < 0)
        return false;

    const QList<PartLine> moved = partLines(modelName, modelIndex, beginLine + 1, endModLine - 1);
    QList<PartLine> original = partLines(modelName, modelIndex, endModLine + 1, endLine - 1);
    if (moved.isEmpty() || original.isEmpty())
        return false;

    QVector3D movedSum, placedSum;
    for (const PartLine &part : moved)
        movedSum += part.pos;
    for (const PartLine &part : original)
        placedSum += part.pos;
    movement.moved  = movedSum / float(moved.size());
    movement.placed = placedSum / float(original.size());

    QList<bool> used;
    for (int i = 0; i < original.size(); ++i)
        used << false;
    // parts already in place: everything before the build mod but the floating
    // (modified) lines of build mods
    QList<QPair<int, int> > floating;
    {
        int begin = -1;
        for (int i = 0; i < beginLine; ++i) {
            const QRegularExpressionMatch m = buildModRx().match(readModelLine(modelName, modelIndex, i));
            if (!m.hasMatch())
                continue;
            const QString action = m.captured(1).toUpper();
            if (action == "BEGIN")
                begin = i;
            else if (action == "END_MOD" && begin >= 0) {
                floating << qMakePair(begin, i);
                begin = -1;
            }
        }
    }
    QList<WorldBox> neighbours;
    bool neighboursRead = false;
    QList<BuildModMovement::Part> parts;
    QVector3D movedBottomSum, placedBottomSum;
    for (const PartLine &part : moved) {
        int match = -1;
        for (int i = 0; i < original.size() && match < 0; ++i)
            if (!used.at(i) && original.at(i).name.compare(part.name, Qt::CaseInsensitive) == 0)
                match = i;
        if (match < 0)
            continue;
        used[match] = true;
        const PartLine &place = original.at(match);
        BuildModMovement::Part entry;
        entry.name   = part.name;
        entry.moved  = part.pos;
        entry.placed = place.pos;
        const QVector3D d = place.pos - part.pos;
        if (d.length() <= 1.0f)
            continue;   // this part does not move
        const PartBox box = partBox(part.name);
        const QVector3D upWorld = rotate(place.R, QVector3D(0, -1, 0)).normalized();   // the part's up
        const float along = QVector3D::dotProduct(d.normalized(), upWorld);
        // not for a push (arrow behind the parts) or a short move (arrow behind the parts too)
        if (!movement.push && d.length() >= 40.0f && qAbs(along) > 0.9f && box.valid) {
            if (!neighboursRead) {
                neighbours = neighbourBoxes(modelName, modelIndex, beginLine, floating);
                neighboursRead = true;
            }
            const bool fromBelow = along > 0.0f;   // moves up into its place
            // from above: bottom (anti-studs); from below: top of the studs (the box holds the studs)
            const float y = fromBelow ? box.min.y() : box.max.y();
            // probe inside the studs (from below) or just under the bottom (from above): that
            // point lies inside the part it connects to
            const float probeY = fromBelow ? box.min.y() + 2.0f : box.max.y() + 2.0f;
            const QList<float> xs = studPositions(box.min.x(), box.max.x(), box.model);
            const QList<float> zs = studPositions(box.min.z(), box.max.z(), box.model);
            QVector3D chosen(xs.first(), y, zs.first());
            bool found = false;
            for (int a = 0; a < xs.size() && !found; ++a)
                for (int b = 0; b < zs.size() && !found; ++b)
                    if (insideAny(neighbours, place.pos + rotate(place.R, QVector3D(xs.at(a), probeY, zs.at(b))))) {
                        chosen = QVector3D(xs.at(a), y, zs.at(b));
                        found = true;
                    }
            entry.moved  = part.pos  + rotate(part.R, chosen);
            entry.placed = place.pos + rotate(place.R, chosen);
        } else {
            if (!movement.push && d.length() >= 40.0f && box.valid) {
                // sideways: through the middle of the part
                const QVector3D middle = (box.min + box.max) / 2.0f;
                entry.moved  = part.pos  + rotate(part.R, middle);
                entry.placed = place.pos + rotate(place.R, middle);
            }
        }
        movedBottomSum  += entry.moved;
        placedBottomSum += entry.placed;
        parts << entry;
    }
    if (!parts.isEmpty()) {
        movement.moved  = movedBottomSum / float(parts.size());
        movement.placed = placedBottomSum / float(parts.size());
    }
    movement.parts = parts;
    return true;
}

} // namespace

void hideBuildModArrowsOfOtherSteps(QStringList &csiParts,
                                    const QVector<int> &lineTypeIndexes,
                                    const QString &modelName,
                                    int firstLine,
                                    int lastLine)
{
    auto isGeometry = [](const QString &line) {
        const QString t = line.trimmed();
        return (!t.isEmpty() && t.at(0) >= QLatin1Char('2') && t.at(0) <= QLatin1Char('5')) ||
               BuildModArrow::isPartLine(t);
    };

    // quick exit: no geometry lines from earlier steps
    bool candidates = false;
    for (int i = 0; i < csiParts.size() && i < lineTypeIndexes.size() && !candidates; ++i)
        candidates = lineTypeIndexes.at(i) < firstLine && isGeometry(csiParts.at(i));
    if (!candidates)
        return;

    // line ranges of the arrow blocks before this step
    QVector<QPair<int, int> > blocks;
    int begin = -1;
    for (int i = 0; i < firstLine; ++i) {
        const QString line = gui->readLine(Where(modelName, i));
        if (BuildModArrow::isBeginLine(line)) {
            begin = i;
        } else if (begin >= 0 && BuildModArrow::isEndLine(line)) {
            blocks.append(qMakePair(begin, i));
            begin = -1;
        }
    }
    if (blocks.isEmpty())
        return;

    for (int i = 0; i < csiParts.size() && i < lineTypeIndexes.size(); ++i) {
        const int lineNumber = lineTypeIndexes.at(i);
        if (lineNumber >= firstLine && lineNumber <= lastLine)
            continue;
        if (!isGeometry(csiParts.at(i)))
            continue;
        for (const QPair<int, int> &block : blocks) {
            if (lineNumber > block.first && lineNumber < block.second) {
                csiParts[i] = QStringLiteral("0");
                break;
            }
        }
    }
}

namespace {

/*
 * Direction from the model towards the camera, in model coordinates, for the
 * step's camera angles (latitude, longitude) and ROTSTEP. The native renderer
 * rotates the parts with the ROTSTEP matrix (see Render::rotateParts) and then
 * places the camera with the camera angles (see lcCamera::SetAngles).
 */
QVector3D stepViewDirection(Step *step)
{
    const RotStepData rotStep = step->rotStepMeta.value();
    const bool abs = rotStep.type.toUpper() == QLatin1String("ABS");
    const bool customViewpoint = step->csiStepMeta.cameraAngles.customViewpoint();
    float latitude = 0.0f, longitude = 0.0f;
    if (!abs || customViewpoint) {
        latitude  = step->csiStepMeta.cameraAngles.value(0);
        longitude = step->csiStepMeta.cameraAngles.value(1);
    }
    const double la = qDegreesToRadians(double(latitude));
    const double lo = qDegreesToRadians(double(longitude));
    const QVector3D camera(float(qSin(lo) * qCos(la)), float(-qSin(la)), float(-qCos(lo) * qCos(la)));

    if (rotStep.type.isEmpty())
        return camera;

    // rotation matrix as in matrixMakeRot() (rotate.cpp); model -> rotated is rm * p,
    // so rotated -> model is the transpose
    const double s1 = qSin(qDegreesToRadians(rotStep.rots[0])), c1 = qCos(qDegreesToRadians(rotStep.rots[0]));
    const double s2 = qSin(qDegreesToRadians(rotStep.rots[1])), c2 = qCos(qDegreesToRadians(rotStep.rots[1]));
    const double s3 = qSin(qDegreesToRadians(rotStep.rots[2])), c3 = qCos(qDegreesToRadians(rotStep.rots[2]));
    const double rm[3][3] = {
        {  c2 * c3,                 -c2 * s3,                  s2      },
        {  c1 * s3 + s1 * s2 * c3,   c1 * c3 - s1 * s2 * s3,  -s1 * c2 },
        {  s1 * s3 - c1 * s2 * c3,   s1 * c3 + c1 * s2 * s3,   c1 * c2 }
    };
    const double v[3] = { camera.x(), camera.y(), camera.z() };
    double m[3];
    for (int j = 0; j < 3; ++j)
        m[j] = rm[0][j] * v[0] + rm[1][j] * v[1] + rm[2][j] * v[2];
    return QVector3D(float(m[0]), float(m[1]), float(m[2]));
}

} // namespace

QStringList buildModArrowMenuLabels(Step *step)
{
    QStringList labels;
    if (!step)
        return labels;
    for (const ArrowTarget &target : findArrowTargets(step->topOfStep(), stepLastLine(step))) {
        if (target.kind == ArrowTarget::Begin)
            labels << QObject::tr("Build Mod Arrows (moved parts)...");
        else
            labels << QObject::tr("Build Mod Arrows (parts into place)...");
    }
    return labels;
}

namespace {
void storeArrowPart(BuildModArrow &arrow);
}

namespace {
const QLatin1String CreateArrowsKey("BuildModCreateArrows");
}

CreateArrowsChoice createBuildModArrowsChoice()
{
    QSettings Settings;
    const int value = Settings.value(QString("%1/%2").arg(SETTINGS, CreateArrowsKey), int(CreateArrowsAsk)).toInt();
    return value == int(CreateArrowsAlways) || value == int(CreateArrowsNever) ? CreateArrowsChoice(value) : CreateArrowsAsk;
}

void setCreateBuildModArrowsChoice(CreateArrowsChoice choice)
{
    QSettings Settings;
    Settings.setValue(QString("%1/%2").arg(SETTINGS, CreateArrowsKey), int(choice));
}

int offerBuildModArrows(Step *step, const QString &modelName, int modelIndex, const QString &key, QWidget *parent)
{
    CreateArrowsChoice choice = createBuildModArrowsChoice();
    if (choice == CreateArrowsNever || !Preferences::buildModEnabled || Gui::exporting())
        return 0;

    // where the modified (floating) lines of the new build mod end
    int beginLine = -1, endModLine = -1;
    const int size = lpub->ldrawFile.size(modelName);
    for (int i = 0; i < size && endModLine < 0; ++i) {
        const QRegularExpressionMatch match = buildModRx().match(readModelLine(modelName, modelIndex, i));
        if (!match.hasMatch())
            continue;
        const QString action = match.captured(1).toUpper();
        if (action == "BEGIN")   // END_MOD has no key: the one after our BEGIN
            beginLine = match.captured(2).trimmed().remove('"').compare(key, Qt::CaseInsensitive) == 0 ? i : -1;
        else if (action == "END_MOD" && beginLine >= 0)
            endModLine = i;
    }
    if (beginLine < 0 || endModLine < 0)
        return 0;
    for (int i = beginLine + 1; i < endModLine; ++i)
        if (BuildModArrow::isBeginLine(readModelLine(modelName, modelIndex, i)))
            return 0;   // it already has arrows

    BuildModMovement movement;
    movement.view = step ? stepViewDirection(step) : QVector3D(0, 0, -1);
    movement.push = false;
    movement.valid = buildModMovement(modelName, modelIndex, key, movement) &&
                     (movement.placed - movement.moved).length() > 1.0f;
    if (!movement.valid)
        return 0;   // nothing moved: no arrow to point with

    if (choice == CreateArrowsAsk) {
        QMessageBox box(QMessageBox::Question, QObject::tr("Build Modification Arrows"),
                        QObject::tr("Add an arrow for the moved parts of build modification <b>%1</b>?")
                        .arg(key.toHtmlEscaped()),
                        QMessageBox::Yes | QMessageBox::No, parent ? parent : gui);
        box.setInformativeText(QObject::tr("You can adjust or remove the arrow later with "
                                           "<i>Build Mod Arrows (moved parts)...</i> in the assembly menu."));
        QCheckBox *remember = new QCheckBox(QObject::tr("Remember my choice"), &box);
        remember->setToolTip(QObject::tr("Change it later in the Build Modification Arrows dialog"));
        box.setCheckBox(remember);
        box.setDefaultButton(QMessageBox::Yes);
        const bool yes = box.exec() == QMessageBox::Yes;
        if (remember->isChecked())
            setCreateBuildModArrowsChoice(yes ? CreateArrowsAlways : CreateArrowsNever);
        if (!yes)
            return 0;
    }

    // one arrow for each moved part (e.g. two identical parts), else one arrow
    QList<BuildModArrow> arrows;
    if (movement.parts.size() > 1) {
        for (int i = 0; i < movement.parts.size(); ++i)
            arrows << BuildModArrow::defaultArrow(movement, i);
    } else {
        arrows << BuildModArrow::defaultArrow(movement);
    }

    int insertAt = endModLine;
    for (BuildModArrow &arrow : arrows) {
        arrow.view = movement.view;
        storeArrowPart(arrow);
        for (const QString &line : arrow.lines())
            gui->insertLine(Where(modelName, modelIndex, insertAt++), line);
    }
    return insertAt - endModLine;
}

void editBuildModArrows(Step *step, int targetIndex, QWidget *parent)
{
    if (!step)
        return;

    // The page (and this step) is drawn again after each change, so keep what we need.
    const Where top       = step->topOfStep();
    int lastLine          = stepLastLine(step);
    const QVector3D view  = stepViewDirection(step);
    const QString pngFile = step->pngName.isEmpty() ? QString() : QFileInfo(step->pngName).fileName();
    int selectedRow       = 0;

    for (;;) {
        const QList<ArrowTarget> targets = findArrowTargets(top, lastLine);
        if (targetIndex < 0 || targetIndex >= targets.size()) {
            QMessageBox::information(parent, QObject::tr("Build Modification Arrows"),
                                     QObject::tr("This step has no build modification.<br>"
                                                 "Create a build modification first, then add arrows to it."));
            return;
        }
        const ArrowTarget target = targets.at(targetIndex);

        // existing arrows in the target range
        struct Block { int begin; int end; };
        QList<Block> blocks;
        QList<BuildModArrow> arrows;
        for (int i = target.first + 1; i < target.last; ++i) {
            if (!BuildModArrow::isBeginLine(readModelLine(target.modelName, target.modelIndex, i)))
                continue;
            int end = i;
            while (end < target.last &&
                   !BuildModArrow::isEndLine(readModelLine(target.modelName, target.modelIndex, end)))
                ++end;
            if (end >= target.last)
                end = i; // no END line: only the begin line belongs to the arrow
            QStringList block;
            for (int j = i; j <= end; ++j)
                block << readModelLine(target.modelName, target.modelIndex, j);
            BuildModArrow arrow;
            if (BuildModArrow::parseBlock(block, view, arrow)) {
                blocks << Block{ i, end };
                arrows << arrow;
            }
            i = end;
        }

        // movement of the build mod parts
        BuildModMovement movement;
        movement.view = view;
        movement.push = target.kind == ArrowTarget::Remove;
        movement.valid = buildModMovement(target.modelName, target.modelIndex, target.key, movement) &&
                         (movement.placed - movement.moved).length() > 1.0f;

        const QString title = target.kind == ArrowTarget::Begin
                ? QObject::tr("%1 (moved parts)").arg(target.key)
                : QObject::tr("%1 (parts into place)").arg(target.key);
        BuildModArrowDialog dialog(arrows, movement, title, parent ? parent : gui);
        dialog.selectRow(selectedRow);
        const int result = dialog.exec();
        if (result != QDialog::Accepted && result != BuildModArrowDialog::Apply)
            return;

        selectedRow = dialog.currentRow();
        QList<BuildModArrow> newArrows = dialog.arrows();
        for (BuildModArrow &arrow : newArrows) {
            arrow.view = view;
            if (arrow.placement == BuildModArrow::Along)
                arrow.place(movement);
        }

        gui->beginMacro(QStringLiteral("BuildModArrows"));

        // remove existing arrow blocks, bottom up so line numbers stay valid
        int removed = 0, removedBeforeInsert = 0;
        for (int b = blocks.size() - 1; b >= 0; --b) {
            for (int i = blocks.at(b).end; i >= blocks.at(b).begin; --i) {
                gui->deleteLine(Where(target.modelName, target.modelIndex, i));
                ++removed;
                if (i < target.insertAt)
                    ++removedBeforeInsert;
            }
        }

        int insertAt = target.insertAt - removedBeforeInsert;
        int inserted = 0;
        // each arrow needs its own arrow part: arrows that shared one (copies made by
        // Add Arrow) could not be moved apart in the Visual Editor
        QStringList usedNames;
        for (BuildModArrow &arrow : newArrows) {
            if (usedNames.contains(arrow.partName, Qt::CaseInsensitive))
                arrow.partName.clear();
            if (!arrow.partName.isEmpty())
                usedNames << arrow.partName;
        }
        for (BuildModArrow &arrow : newArrows) {
            storeArrowPart(arrow);   // arrows are written as a part line + arrow part file
            for (const QString &line : arrow.lines()) {
                gui->insertLine(Where(target.modelName, target.modelIndex, insertAt++), line);
                ++inserted;
            }
        }
        lastLine += inserted - removed;

        // make sure the step image is rendered again
        if (!pngFile.isEmpty())
            QFile::remove(QDir::currentPath() + QDir::separator() + Paths::assemDir + QDir::separator() + pngFile);

        gui->endMacro();

        if (result == QDialog::Accepted)
            return;
    }
}

/* ------------------ Visual Editor support ------------------ */

namespace {

const QLatin1String ArrowPiecePrefix("lpub3d-bb-arrow");          // arrow parts and viewer pieces
const QLatin1String ArrowViewPrefix("lpub3d-bb-arrowview-");       // viewer pieces of old (loose line) arrows

// One arrow shown as a movable piece in the Visual Editor.
struct ArrowViewerInfo
{
    QString       modelName;
    int           modelIndex = -1;
    int           lineNumber = -1;    // BEGIN line in the model file
    QString       beginText;
    BuildModArrow arrow;
    QVector3D     R[3];               // model -> viewer rotation, columns
    QVector3D     t;                  // model -> viewer translation
    float         numbers[12];        // type 1 values of the piece in the viewer
    QString       pieceId;            // piece file name in the viewer
};

QHash<QString, QVector<ArrowViewerInfo> > &viewerArrows()
{
    static QHash<QString, QVector<ArrowViewerInfo> > arrows;
    return arrows;
}

QString simplified(const QString &line)
{
    return line.simplified();
}

bool isGeometryLine(const QString &line, QStringList &tokens)
{
    tokens = line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    if (tokens.size() < 2)
        return false;
    const QString &type = tokens.at(0);
    const int points = type == "2" ? 2 : type == "3" ? 3 : (type == "4" || type == "5") ? 4 : 0;
    return points && tokens.size() >= 2 + points * 3;
}

QVector<QVector3D> linePoints(const QStringList &tokens)
{
    QVector<QVector3D> points;
    const QString &type = tokens.at(0);
    const int count = type == "2" ? 2 : type == "3" ? 3 : 4;
    for (int i = 0; i < count; ++i)
        points << QVector3D(tokens.at(2 + i * 3).toFloat(), tokens.at(3 + i * 3).toFloat(), tokens.at(4 + i * 3).toFloat());
    return points;
}

struct ArrowBlock
{
    QString beginText;
    QList<int> geometry;          // indexes of the geometry lines
    QVector<QVector3D> points;    // all their points, in order
};

// Orthonormal frame from three points (columns a, c, b with a x c = b).
bool pointFrame(const QVector<QVector3D> &points, QVector3D frame[3], int index[3])
{
    if (points.size() < 3)
        return false;
    index[0] = 0;
    const QVector3D p0 = points.at(0);
    float best = 0.0f;
    index[1] = -1;
    for (int i = 1; i < points.size(); ++i) {
        const float distance = (points.at(i) - p0).length();
        if (distance > best) { best = distance; index[1] = i; }
    }
    if (index[1] < 0 || best < 0.01f)
        return false;
    const QVector3D a = (points.at(index[1]) - p0).normalized();
    best = 0.0f;
    index[2] = -1;
    for (int i = 1; i < points.size(); ++i) {
        const float area = QVector3D::crossProduct(a, points.at(i) - p0).length();
        if (area > best) { best = area; index[2] = i; }
    }
    if (index[2] < 0 || best < 0.01f)
        return false;
    const QVector3D b = QVector3D::crossProduct(a, points.at(index[2]) - p0).normalized();
    frame[0] = a;
    frame[1] = QVector3D::crossProduct(b, a);
    frame[2] = b;
    return true;
}

// R * v with R given as columns
QVector3D mul(const QVector3D R[3], const QVector3D &v)
{
    return R[0] * v.x() + R[1] * v.y() + R[2] * v.z();
}

// R^T * v with R given as columns
QVector3D mulT(const QVector3D R[3], const QVector3D &v)
{
    return QVector3D(QVector3D::dotProduct(R[0], v), QVector3D::dotProduct(R[1], v), QVector3D::dotProduct(R[2], v));
}

} // namespace

bool isBuildModArrowPiece(const QString &id)
{
    return id.startsWith(ArrowPiecePrefix, Qt::CaseInsensitive);
}

/*
 * The Visual Editor cannot select loose LDraw lines, so every arrow of the
 * step is shown there as a piece: a type 1 line that refers to a small
 * inline file with the arrow geometry. The piece can then be moved and
 * rotated with the normal tools; saveBuildModArrowPieces() writes the new
 * position back to the arrow in the model file.
 *
 * The rotated (viewer) lines are the model lines turned by the ROTSTEP and
 * centred, so the model -> viewer transformation of each arrow is found from
 * three of its points in the unrotated and rotated lists.
 */
void addBuildModArrowPieces(Step *step, const QString &viewerStepKey, const QStringList &csiParts, QStringList &rotatedParts)
{
    viewerArrows().remove(viewerStepKey);
    if (!step || !Preferences::buildModEnabled)
        return;

    // main model part of the viewer content
    int mainEnd = rotatedParts.size();
    for (int i = 0; i < rotatedParts.size(); ++i) {
        if (rotatedParts.at(i).trimmed().startsWith(QLatin1String("0 NOFILE"))) {
            mainEnd = i;
            break;
        }
    }

    // csiParts may hold extra fade/highlight meta lines (configureModelStep);
    // use the parts as they were before, aligned with the file line numbers
    const QStringList &parts = step->arrowCsiParts.size() == step->lineTypeIndexes.size()
            ? step->arrowCsiParts : csiParts;
    const QVector<int> &lineNumbers = step->lineTypeIndexes;
    if (lineNumbers.size() != parts.size())
        return;

    // the type 1-5 lines of parts and of the main model in the viewer content are in the same order
    auto isTyped = [](const QString &line) {
        const QString t = line.trimmed();
        return !t.isEmpty() && t.at(0) >= QLatin1Char('1') && t.at(0) <= QLatin1Char('5');
    };
    QVector<int> csiTyped, rotTyped;
    QHash<int, int> csiToRotated;
    for (int i = 0; i < parts.size(); ++i)
        if (isTyped(parts.at(i)))
            csiTyped << i;
    for (int i = 0; i < mainEnd; ++i)
        if (isTyped(rotatedParts.at(i)))
            rotTyped << i;
    if (csiTyped.size() != rotTyped.size())
        return;
    for (int i = 0; i < csiTyped.size(); ++i)
        csiToRotated.insert(csiTyped.at(i), rotTyped.at(i));

    // arrow blocks of the step in the model file
    const Where top = step->topOfStep();
    const int lastLine = stepLastLine(step);
    QList<ArrowBlock> unrotated, rotated;
    QList<int> fileLines;
    for (int i = top.lineNumber; i <= lastLine; ++i) {
        const QString beginText = readModelLine(top.modelName, top.modelIndex, i);
        if (!BuildModArrow::isBeginLine(beginText))
            continue;
        int end = i + 1;
        while (end <= lastLine && !BuildModArrow::isEndLine(readModelLine(top.modelName, top.modelIndex, end)))
            ++end;
        ArrowBlock u, v;
        u.beginText = v.beginText = simplified(beginText);
        for (int c = 0; c < parts.size(); ++c) {
            if (lineNumbers.at(c) <= i || lineNumbers.at(c) >= end)
                continue;
            QStringList tokens, rotatedTokens;
            if (!isGeometryLine(parts.at(c), tokens) || !csiToRotated.contains(c))
                continue;
            const int rc = csiToRotated.value(c);
            if (!isGeometryLine(rotatedParts.at(rc), rotatedTokens) || rotatedTokens.at(0) != tokens.at(0))
                continue;
            u.geometry << c;
            u.points += linePoints(tokens);
            v.geometry << rc;
            v.points += linePoints(rotatedTokens);
        }
        if (u.points.size() >= 3) {
            unrotated << u;
            rotated << v;
            fileLines << i;
        }
        i = end;
    }
    if (unrotated.isEmpty())
        return;

    QStringList pieceLines, files;
    QVector<ArrowViewerInfo> infos;
    QList<int> clearLines;
    for (int k = 0; k < unrotated.size(); ++k) {
        const ArrowBlock &u = unrotated.at(k);
        const ArrowBlock &v = rotated.at(k);

        ArrowViewerInfo info;
        if (!BuildModArrow::parseBeginLine(u.beginText, info.arrow))
            continue;
        info.lineNumber = fileLines.at(k);
        info.modelName  = top.modelName;
        info.modelIndex = top.modelIndex;
        info.beginText  = u.beginText;

        // model -> viewer transformation
        QVector3D fu[3], fv[3];
        int index[3];
        if (!pointFrame(u.points, fu, index))
            continue;
        const QVector<QVector3D> vp = { v.points.at(index[0]), v.points.at(index[1]), v.points.at(index[2]) };
        int vIndex[3];
        if (!pointFrame(vp, fv, vIndex))
            continue;
        // R = Fv * Fu^T, column j = sum_i Fv_i * Fu_i[j]
        for (int j = 0; j < 3; ++j)
            info.R[j] = fv[0] * fu[0][j] + fv[1] * fu[1][j] + fv[2] * fu[2][j];
        info.t = v.points.at(0) - mul(info.R, u.points.at(0));
        bool rigid = true;
        for (int i = 0; i < u.points.size() && rigid; ++i)
            rigid = (mul(info.R, u.points.at(i)) + info.t - v.points.at(i)).length() < 0.5f;
        if (!rigid)
            continue;

        // arrow frame in the model: d along the arrow, w across (flat arrow plane), n = d x w
        const QVector3D from = info.arrow.from;
        const QVector3D axis = info.arrow.to - from;
        if (axis.length() < 0.001f)
            continue;
        const QVector3D d = axis.normalized();
        QVector3D w;
        float best = 0.0f;
        for (const QVector3D &p : u.points) {
            const QVector3D off = p - from;
            const QVector3D perp = off - d * QVector3D::dotProduct(off, d);
            if (perp.length() > best) { best = perp.length(); w = perp; }
        }
        if (best < 0.001f)
            continue;
        w.normalize();
        const QVector3D n = QVector3D::crossProduct(d, w);

        // inline file with the geometry in arrow coordinates
        const int number = infos.size() + 1;
        const QString name = QString("%1%2.ldr").arg(ArrowViewPrefix).arg(number);
        files << QString("0 FILE %1").arg(name)
              << QString("0 Build mod arrow %1").arg(number)
              << QString("0 Name: %1").arg(name)
              << QStringLiteral("0 !LDRAW_ORG Unofficial_Model");
        for (int g : u.geometry) {
            QStringList tokens;
            isGeometryLine(parts.at(g), tokens);
            QString line = tokens.at(0) + " " + tokens.at(1);
            for (const QVector3D &p : linePoints(tokens)) {
                const QVector3D off = p - from;
                line += " " + vec(QVector3D(QVector3D::dotProduct(off, d), QVector3D::dotProduct(off, w), QVector3D::dotProduct(off, n)));
            }
            files << line;
        }
        files << QStringLiteral("0 NOFILE");

        // piece: viewer position R * from + t, matrix R * [d w n]
        const QVector3D pos = mul(info.R, from) + info.t;
        const QVector3D c0 = mul(info.R, d), c1 = mul(info.R, w), c2 = mul(info.R, n);
        const float numbers[12] = { pos.x(), pos.y(), pos.z(),
                                    c0.x(), c1.x(), c2.x(),
                                    c0.y(), c1.y(), c2.y(),
                                    c0.z(), c1.z(), c2.z() };
        QString line = QString("1 %1").arg(info.arrow.color);
        for (int i = 0; i < 12; ++i) {
            QString value = QString::number(double(numbers[i]), 'f', i < 3 ? 3 : 6);
            if (value.contains('.')) {
                while (value.endsWith('0'))
                    value.chop(1);
                if (value.endsWith('.'))
                    value.chop(1);
            }
            if (value == QLatin1String("-0"))
                value = QStringLiteral("0");
            info.numbers[i] = value.toFloat();   // as the Visual Editor reads it
            line += " " + value;
        }
        info.pieceId = name;
        pieceLines << line + " " + name;
        clearLines += v.geometry;
        infos << info;
    }

    if (infos.isEmpty())
        return;

    // the loose arrow lines are replaced by the pieces
    for (int i : clearLines)
        rotatedParts[i] = QStringLiteral("0");
    for (int i = 0; i < pieceLines.size(); ++i)
        rotatedParts.insert(mainEnd + i, pieceLines.at(i));
    if (mainEnd == rotatedParts.size() - pieceLines.size() &&
        !rotatedParts.isEmpty() && !rotatedParts.first().startsWith(QLatin1String("0 FILE"))) {
        // single model: make it an MPD so the arrow files can follow
        int first = 0;
        if (rotatedParts.first().contains(QLatin1String("ROTSTEP")))
            first = 1;
        rotatedParts.insert(first, QString("0 FILE %1").arg(top.modelName));
        rotatedParts << QStringLiteral("0 NOFILE");
    }
    rotatedParts += files;

    viewerArrows().insert(viewerStepKey, infos);
}

namespace {

// A free arrow part name (lpub3d-bb-arrow-N.ldr)
QString newArrowPartName()
{
    for (int n = 1; ; ++n) {
        const QString name = QString("lpub3d-bb-arrow-%1.ldr").arg(n);
        if (!lpub->ldrawFile.contains(name))
            return name;
    }
}

// Adds or updates the arrow part file in the model (written as 0 FILE in the MPD)
void storeArrowPart(BuildModArrow &arrow)
{
    if (arrow.partName.isEmpty())
        arrow.partName = newArrowPartName();
    QStringList contents = arrow.partContents();
    if (lpub->ldrawFile.contains(arrow.partName)) {
        lpub->ldrawFile.setContents(arrow.partName, contents);
        return;
    }
    if (!lpub->ldrawFile.isMpd())
        lpub->ldrawFile.setMpd(true);
    QDateTime now = QDateTime::currentDateTime();
    lpub->ldrawFile.insert(arrow.partName, contents, now, UNOFFICIAL_PART,
                           false/*displayModel*/, false/*generated*/, false/*includeFile*/,
                           false/*dataFile*/, QString(), QStringLiteral("Build mod arrow"));
}

bool parseTypeOne(const QString &line, QVector3D &pos, QVector3D M[3], QString *name = nullptr)
{
    const QStringList t = line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    if (t.size() < 15 || t.at(0) != QLatin1String("1"))
        return false;
    pos = QVector3D(t.at(2).toFloat(), t.at(3).toFloat(), t.at(4).toFloat());
    for (int j = 0; j < 3; ++j)  // columns
        M[j] = QVector3D(t.at(5 + j).toFloat(), t.at(8 + j).toFloat(), t.at(11 + j).toFloat());
    if (name)
        *name = t.at(14);
    return true;
}

// Arrow given as a part line: the viewer shows the part itself. Model -> viewer
// transformation from the part line in the file and in the viewer content.
bool nativeArrowInfo(Step *step, const QString &viewerStepKey, const QString &pieceId, ArrowViewerInfo &info)
{
    const QStringList rotated = lpub->ldrawFile.getViewerStepRotatedContents(viewerStepKey);
    QVector3D q, N[3];
    bool found = false;
    for (const QString &line : rotated) {
        QString name;
        if (parseTypeOne(line, q, N, &name) && name.compare(pieceId, Qt::CaseInsensitive) == 0) {
            found = true;
            break;
        }
    }
    if (!found)
        return false;

    const Where top = step->topOfStep();
    const int lastLine = stepLastLine(step);
    const QVector3D view = stepViewDirection(step);
    for (int i = top.lineNumber; i <= lastLine; ++i) {
        const QString beginText = readModelLine(top.modelName, top.modelIndex, i);
        if (!BuildModArrow::isBeginLine(beginText))
            continue;
        QStringList block;
        int end = i;
        for (; end <= lastLine; ++end) {
            block << readModelLine(top.modelName, top.modelIndex, end);
            if (end > i && BuildModArrow::isEndLine(block.last()))
                break;
        }
        BuildModArrow arrow;
        if (!BuildModArrow::parseBlock(block, view, arrow) || arrow.partName.compare(pieceId, Qt::CaseInsensitive) != 0) {
            i = end;
            continue;
        }
        QVector3D p, M[3];
        for (const QString &line : block)
            if (BuildModArrow::isPartLine(line))
                parseTypeOne(line, p, M);
        // R = N * M^T
        for (int j = 0; j < 3; ++j)
            info.R[j] = N[0] * M[0][j] + N[1] * M[1][j] + N[2] * M[2][j];
        info.t = q - mul(info.R, p);
        info.modelName  = top.modelName;
        info.modelIndex = top.modelIndex;
        info.lineNumber = i;
        info.beginText  = simplified(beginText);
        info.arrow      = arrow;
        info.pieceId    = pieceId;
        const float numbers[12] = { q.x(), q.y(), q.z(),
                                    N[0].x(), N[1].x(), N[2].x(),
                                    N[0].y(), N[1].y(), N[2].y(),
                                    N[0].z(), N[1].z(), N[2].z() };
        for (int k = 0; k < 12; ++k)
            info.numbers[k] = numbers[k];
        return true;
    }
    return false;
}

bool findArrowInfo(Step *step, const QString &viewerStepKey, const QString &pieceId, ArrowViewerInfo &info)
{
    for (const ArrowViewerInfo &i : viewerArrows().value(viewerStepKey)) {
        if (i.pieceId.compare(pieceId, Qt::CaseInsensitive) == 0) {
            info = i;
            return true;
        }
    }
    return nativeArrowInfo(step, viewerStepKey, pieceId, info);
}

struct ArrowChange { ArrowViewerInfo info; BuildModArrow arrow; };

int writeArrowChanges(Step *step, QList<ArrowChange> changes)
{
    if (changes.isEmpty())
        return 0;

    // bottom up so the line numbers stay valid
    std::sort(changes.begin(), changes.end(), [](const ArrowChange &a, const ArrowChange &b) {
        return a.info.lineNumber > b.info.lineNumber;
    });

    const QString pngFile = step->pngName.isEmpty() ? QString() : QFileInfo(step->pngName).fileName();
    int saved = 0;
    gui->beginMacro(QStringLiteral("BuildModArrowPositions"));
    for (const ArrowChange &change : changes) {
        const ArrowViewerInfo &info = change.info;
        const int size = lpub->ldrawFile.size(info.modelName);
        int begin = info.lineNumber;
        if (simplified(readModelLine(info.modelName, info.modelIndex, begin)) != info.beginText) {
            // lines moved since the step was loaded (e.g. a build modification of the
            // same step was saved first): look for the same arrow nearest to its old line
            begin = -1;
            for (int d = 1; d < size && begin < 0; ++d) {
                for (const int i : { info.lineNumber - d, info.lineNumber + d }) {
                    if (i >= 0 && i < size &&
                        simplified(readModelLine(info.modelName, info.modelIndex, i)) == info.beginText) {
                        begin = i;
                        break;
                    }
                }
            }
            if (begin < 0)
                continue;   // the arrow is no longer in the file
        }
        int end = begin;
        for (int i = begin + 1; i < size; ++i) {
            const QString line = readModelLine(info.modelName, info.modelIndex, i);
            if (BuildModArrow::isEndLine(line)) { end = i; break; }
            if (BuildModArrow::isBeginLine(line)) break;
        }
        for (int i = end; i >= begin; --i)
            gui->deleteLine(Where(info.modelName, info.modelIndex, i));
        BuildModArrow arrow = change.arrow;
        storeArrowPart(arrow);
        int at = begin;
        for (const QString &line : arrow.lines())
            gui->insertLine(Where(info.modelName, info.modelIndex, at++), line);
        ++saved;
    }
    if (saved && !pngFile.isEmpty())
        QFile::remove(QDir::currentPath() + QDir::separator() + Paths::assemDir + QDir::separator() + pngFile);
    gui->endMacro();
    return saved;
}

} // namespace

static bool arrowPieceMoved(const BuildModArrowPiece &piece, const ArrowViewerInfo &info)
{
    for (int i = 0; i < 12; ++i)
        if (qAbs(piece.numbers[i] - info.numbers[i]) > (i < 3 ? 0.01f : 0.0001f))
            return true;
    return false;
}

int countMovedBuildModArrowPieces(Step *step, const QString &viewerStepKey, const QList<BuildModArrowPiece> &pieces)
{
    if (!step)
        return 0;
    int moved = 0;
    for (const BuildModArrowPiece &piece : pieces) {
        ArrowViewerInfo info;
        if (findArrowInfo(step, viewerStepKey, piece.id, info) && arrowPieceMoved(piece, info))
            ++moved;
    }
    return moved;
}

int saveBuildModArrowPieces(Step *step, const QString &viewerStepKey, const QList<BuildModArrowPiece> &pieces)
{
    if (!step)
        return 0;
    const QVector3D view = stepViewDirection(step);

    QList<ArrowChange> changes;

    for (const BuildModArrowPiece &piece : pieces) {
        ArrowViewerInfo info;
        if (!findArrowInfo(step, viewerStepKey, piece.id, info))
            continue;

        if (!arrowPieceMoved(piece, info))
            continue;

        // viewer -> model
        const QVector3D pos(piece.numbers[0], piece.numbers[1], piece.numbers[2]);
        const QVector3D c0(piece.numbers[3], piece.numbers[6], piece.numbers[9]);
        const QVector3D c1(piece.numbers[4], piece.numbers[7], piece.numbers[10]);
        const QVector3D from = mulT(info.R, pos - info.t);
        const QVector3D d = mulT(info.R, c0).normalized();
        const QVector3D w = mulT(info.R, c1).normalized();
        const float length = (info.arrow.to - info.arrow.from).length();

        BuildModArrow arrow = info.arrow;
        arrow.placement = BuildModArrow::Free;
        arrow.from = from;
        arrow.to = from + d * length;
        arrow.view = view;
        arrow.roll = arrow.style == BuildModArrow::Flat ? BuildModArrow::rollFor(d, w, view) : 0.0;
        changes << ArrowChange{ info, arrow };
    }

    return writeArrowChanges(step, changes);
}

int placeBuildModArrow(Step *step, const QString &viewerStepKey, const QString &pieceId,
                       const QVector3D &tail, bool hasTip, const QVector3D &tip)
{
    ArrowViewerInfo info;
    if (!step || !findArrowInfo(step, viewerStepKey, pieceId, info))
        return 0;

    // viewer -> model
    BuildModArrow arrow = info.arrow;
    const QVector3D from = mulT(info.R, tail - info.t);
    QVector3D to;
    if (hasTip) {
        to = mulT(info.R, tip - info.t);
    } else {
        // keep direction and length
        const QVector3D axis = info.arrow.to - info.arrow.from;
        to = from + axis;
    }
    if ((to - from).length() < 1.0f)
        return 0;
    arrow.placement = BuildModArrow::Free;
    arrow.from = from;
    arrow.to = to;
    arrow.view = stepViewDirection(step);
    arrow.roll = 0.0;
    return writeArrowChanges(step, QList<ArrowChange>() << ArrowChange{ info, arrow });
}
