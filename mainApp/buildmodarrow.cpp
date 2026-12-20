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

#include <QComboBox>
#include <QGridLayout>
#include <QListWidget>
#include <QMatrix4x4>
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
            + (qAbs(roll) > 0.001 ? QString(" ROLL %1").arg(num(roll)) : QString());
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
    QVector3D d = movement.placed - movement.moved;
    if (d.length() < 0.001f)
        return;
    d.normalize();

    QVector3D side = QVector3D::crossProduct(d, movement.view);
    if (side.length() < 0.001f)
        side = QVector3D::crossProduct(d, qAbs(d.y()) < 0.9f ? QVector3D(0, 1, 0) : QVector3D(1, 0, 0));
    side.normalize();

    const QVector3D end = movement.push ? movement.moved : movement.placed;
    to   = end - d * float(gap) + side * float(shift);
    from = to - d * float(length);
    if (reverse)
        std::swap(from, to);
}

BuildModArrow BuildModArrow::defaultArrow(const BuildModMovement &movement)
{
    BuildModArrow arrow;
    arrow.view = movement.view;
    if (movement.valid) {
        const float distance = (movement.placed - movement.moved).length();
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
    out << geometry();
    out << QStringLiteral("0 !LPUB ARROW END");
    return out;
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

    QDialogButtonBox *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Apply | QDialogButtonBox::Cancel, this);
    connect(box, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(box->button(QDialogButtonBox::Apply), &QPushButton::clicked, this, [this] () { done(Apply); });
    layout->addWidget(box);

    if (mArrows.isEmpty())
        mArrows << BuildModArrow::defaultArrow(mMovement);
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
    arrow.placement = along ? BuildModArrow::Along : BuildModArrow::Free;
    arrow.length    = mLength->value();
    arrow.gap       = mGap->value();
    arrow.shift     = mShift->value();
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
    // new arrow: a copy of the selected one, shifted a bit, or the default
    BuildModArrow arrow = BuildModArrow::defaultArrow(mMovement);
    if (mCurrent >= 0 && mCurrent < mArrows.size()) {
        arrow = mArrows[mCurrent];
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

// Average position of the type 1 lines in [first, last], skipping arrow blocks.
bool averagePosition(const QString &modelName, int modelIndex, int first, int last, QVector3D &position)
{
    QVector3D sum;
    int count = 0;
    bool inArrow = false;
    for (int i = first; i <= last; ++i) {
        const QString line = readModelLine(modelName, modelIndex, i);
        if (BuildModArrow::isBeginLine(line)) { inArrow = true;  continue; }
        if (BuildModArrow::isEndLine(line))   { inArrow = false; continue; }
        if (inArrow)
            continue;
        const QStringList t = line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        if (t.size() >= 15 && t.at(0) == "1") {
            sum += QVector3D(t.at(2).toFloat(), t.at(3).toFloat(), t.at(4).toFloat());
            ++count;
        }
    }
    if (!count)
        return false;
    position = sum / float(count);
    return true;
}

// Moved and final position of the parts of build mod key, from its BEGIN .. END block in the model.
bool buildModPositions(const QString &modelName, int modelIndex, const QString &key, QVector3D &modPos, QVector3D &origPos)
{
    const int size = lpub->ldrawFile.size(modelName);
    int beginLine = -1, endModLine = -1;
    for (int i = 0; i < size; ++i) {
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
            return averagePosition(modelName, modelIndex, beginLine + 1, endModLine - 1, modPos) &&
                   averagePosition(modelName, modelIndex, endModLine + 1, i - 1, origPos);
        }
    }
    return false;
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
        return !t.isEmpty() && t.at(0) >= QLatin1Char('2') && t.at(0) <= QLatin1Char('5');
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
            BuildModArrow arrow;
            if (BuildModArrow::parseBeginLine(readModelLine(target.modelName, target.modelIndex, i), arrow)) {
                int end = i;
                while (end < target.last &&
                       !BuildModArrow::isEndLine(readModelLine(target.modelName, target.modelIndex, end)))
                    ++end;
                if (end >= target.last)
                    end = i; // no END line: only the begin line belongs to the arrow
                blocks << Block{ i, end };
                arrows << arrow;
                i = end;
            }
        }

        // movement of the build mod parts
        BuildModMovement movement;
        movement.view = view;
        movement.push = target.kind == ArrowTarget::Remove;
        movement.valid = buildModPositions(target.modelName, target.modelIndex, target.key, movement.moved, movement.placed) &&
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
        for (const BuildModArrow &arrow : newArrows) {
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
