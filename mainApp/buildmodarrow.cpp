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

enum ArrowColumn {
    ColFromX, ColFromY, ColFromZ,
    ColToX, ColToY, ColToZ,
    ColDiameter, ColColor,
    NumColumns
};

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
    return QString("0 !LPUB ARROW BEGIN COLOR %1 FROM %2 TO %3 DIAMETER %4")
            .arg(color).arg(vec(from), vec(to), num(diameter));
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
        const BuildModArrow &defaultArrow,
        const QString &buildModKey,
        QWidget *parent)
    : QDialog(parent), mDefaultArrow(defaultArrow)
{
    setWindowTitle(tr("Build Modification Arrows"));

    QVBoxLayout *layout = new QVBoxLayout(this);

    QLabel *info = new QLabel(tr("Arrows for build modification <b>%1</b>.<br>"
                                 "Coordinates are LDraw units (LDU, -Y is up). The arrow points from "
                                 "<i>From</i> to <i>To</i>. Arrows are 3D geometry, so they are hidden "
                                 "behind bricks and can pass through holes. "
                                 "Double-click a colour to change it.")
                              .arg(buildModKey.toHtmlEscaped()), this);
    info->setWordWrap(true);
    layout->addWidget(info);

    mTable = new QTableWidget(0, NumColumns, this);
    mTable->setHorizontalHeaderLabels({ tr("From X"), tr("From Y"), tr("From Z"),
                                        tr("To X"), tr("To Y"), tr("To Z"),
                                        tr("Diameter"), tr("Colour") });
    mTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    mTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    mTable->setMinimumWidth(640);
    connect(mTable, &QTableWidget::cellDoubleClicked, this, &BuildModArrowDialog::cellDoubleClicked);
    layout->addWidget(mTable);

    QHBoxLayout *buttons = new QHBoxLayout;
    QPushButton *add = new QPushButton(tr("Add Arrow"), this);
    QPushButton *remove = new QPushButton(tr("Remove Arrow"), this);
    connect(add, &QPushButton::clicked, this, &BuildModArrowDialog::addArrow);
    connect(remove, &QPushButton::clicked, this, &BuildModArrowDialog::removeArrow);
    buttons->addWidget(add);
    buttons->addWidget(remove);
    buttons->addStretch();
    layout->addLayout(buttons);

    QDialogButtonBox *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(box, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(box);

    for (const BuildModArrow &arrow : arrows)
        addRow(arrow);
    if (arrows.isEmpty())
        addRow(mDefaultArrow);
}

void BuildModArrowDialog::addRow(const BuildModArrow &arrow)
{
    const int row = mTable->rowCount();
    mTable->insertRow(row);
    const double values[] = { arrow.from.x(), arrow.from.y(), arrow.from.z(),
                              arrow.to.x(), arrow.to.y(), arrow.to.z(), arrow.diameter };
    for (int col = ColFromX; col <= ColDiameter; ++col)
        mTable->setItem(row, col, new QTableWidgetItem(num(values[col])));
    setColorCell(row, arrow.color);
}

void BuildModArrowDialog::setColorCell(int row, int colorCode)
{
    QTableWidgetItem *item = new QTableWidgetItem;
    const QString code = QString::number(colorCode);
    QString name = LDrawColor::name(code);
    item->setText(name.isEmpty() ? code : QString("%1 (%2)").arg(code, name));
    item->setData(Qt::UserRole, colorCode);
    item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    const QColor color = LDrawColor::color(code);
    if (color.isValid()) {
        item->setBackground(color);
        item->setForeground(color.lightness() < 128 ? Qt::white : Qt::black);
    }
    mTable->setItem(row, ColColor, item);
}

void BuildModArrowDialog::addArrow()
{
    // new arrow: copy the selected one, shifted a bit, or the default
    BuildModArrow arrow = mDefaultArrow;
    const QList<BuildModArrow> current = arrows();
    const int row = mTable->currentRow();
    if (row >= 0 && row < current.size()) {
        arrow = current.at(row);
        arrow.from += QVector3D(20, 0, 0);
        arrow.to += QVector3D(20, 0, 0);
    }
    addRow(arrow);
    mTable->selectRow(mTable->rowCount() - 1);
}

void BuildModArrowDialog::removeArrow()
{
    const int row = mTable->currentRow();
    if (row >= 0)
        mTable->removeRow(row);
}

void BuildModArrowDialog::cellDoubleClicked(int row, int column)
{
    if (column != ColColor)
        return;
    int colorCode = mTable->item(row, ColColor)->data(Qt::UserRole).toInt();
    int colorIndex = -1;
    const QColor newColor = LDrawColorDialog::getLDrawColor(colorCode, colorIndex, this);
    if (newColor.isValid() && colorIndex >= 0)
        setColorCell(row, lcGetColorCode(colorIndex));
}

QList<BuildModArrow> BuildModArrowDialog::arrows() const
{
    QList<BuildModArrow> result;
    for (int row = 0; row < mTable->rowCount(); ++row) {
        auto value = [&](int col) {
            QTableWidgetItem *item = mTable->item(row, col);
            return item ? item->text().trimmed().replace(',', '.').toDouble() : 0.0;
        };
        BuildModArrow arrow;
        arrow.from     = QVector3D(float(value(ColFromX)), float(value(ColFromY)), float(value(ColFromZ)));
        arrow.to       = QVector3D(float(value(ColToX)), float(value(ColToY)), float(value(ColToZ)));
        arrow.diameter = value(ColDiameter);
        if (arrow.diameter <= 0.0)
            arrow.diameter = mDefaultArrow.diameter;
        QTableWidgetItem *colorItem = mTable->item(row, ColColor);
        arrow.color    = colorItem ? colorItem->data(Qt::UserRole).toInt() : mDefaultArrow.color;
        if ((arrow.to - arrow.from).length() > 0.001f)
            result << arrow;
    }
    return result;
}

/* ------------------ file editing ------------------ */

namespace {

struct BuildModRange
{
    QString key;
    QString modelName;
    int     modelIndex  = -1;
    int     beginLine   = -1;   // BUILD_MOD BEGIN
    int     endModLine  = -1;   // BUILD_MOD END_MOD
    int     endLine     = -1;   // BUILD_MOD END
    bool valid() const { return beginLine >= 0 && endModLine > beginLine && endLine > endModLine; }
};

const QRegularExpression &buildModRx()
{
    static const QRegularExpression rx("^\\s*0\\s+!?LPUB\\s+BUILD_MOD\\s+(BEGIN|END_MOD|END)\\b\\s*(.*)$",
                                       QRegularExpression::CaseInsensitiveOption);
    return rx;
}

BuildModRange findBuildMod(Step *step)
{
    BuildModRange range;
    if (!step)
        return range;

    const Where top    = step->topOfStep();
    const Where bottom = step->bottomOfStep();
    range.modelName  = top.modelName;
    range.modelIndex = top.modelIndex;

    const int size = lpub->ldrawFile.size(top.modelName);
    int last = bottom.modelName == top.modelName ? bottom.lineNumber : size - 1;
    if (last >= size || last < top.lineNumber)
        last = size - 1;

    for (int i = top.lineNumber; i <= last; ++i) {
        const QString line = gui->readLine(Where(top.modelName, top.modelIndex, i));
        const QRegularExpressionMatch match = buildModRx().match(line);
        if (!match.hasMatch())
            continue;
        const QString action = match.captured(1).toUpper();
        if (action == "BEGIN" && range.beginLine < 0) {
            range.beginLine = i;
            range.key = match.captured(2).trimmed().remove('"');
        } else if (action == "END_MOD" && range.beginLine >= 0 && range.endModLine < 0) {
            range.endModLine = i;
        } else if (action == "END" && range.endModLine >= 0 && range.endLine < 0) {
            range.endLine = i;
            break;
        }
    }
    return range;
}

// Average position of the type 1 lines in [first, last], skipping arrow blocks.
bool averagePosition(const BuildModRange &range, int first, int last, QVector3D &position)
{
    QVector3D sum;
    int count = 0;
    bool inArrow = false;
    for (int i = first; i <= last; ++i) {
        const QString line = gui->readLine(Where(range.modelName, range.modelIndex, i));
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

bool stepHasBuildMod(Step *step)
{
    return Preferences::buildModEnabled && findBuildMod(step).valid();
}

void editBuildModArrows(Step *step, QWidget *parent)
{
    const BuildModRange range = findBuildMod(step);
    if (!range.valid()) {
        QMessageBox::information(parent, QObject::tr("Build Modification Arrows"),
                                 QObject::tr("This step has no build modification.<br>"
                                             "Create a build modification first, then add arrows to it."));
        return;
    }

    // existing arrows inside the modified part
    struct Block { int begin; int end; };
    QList<Block> blocks;
    QList<BuildModArrow> arrows;
    for (int i = range.beginLine + 1; i < range.endModLine; ++i) {
        const QString line = gui->readLine(Where(range.modelName, range.modelIndex, i));
        BuildModArrow arrow;
        if (BuildModArrow::parseBeginLine(line, arrow)) {
            int end = i;
            while (end < range.endModLine &&
                   !BuildModArrow::isEndLine(gui->readLine(Where(range.modelName, range.modelIndex, end))))
                ++end;
            if (end >= range.endModLine)
                end = i; // no END line: only the begin line belongs to the arrow
            blocks << Block{ i, end };
            arrows << arrow;
            i = end;
        }
    }

    // default arrow: from the moved parts to their final position
    BuildModArrow defaultArrow;
    QVector3D modPos, origPos;
    if (averagePosition(range, range.beginLine + 1, range.endModLine - 1, modPos) &&
        averagePosition(range, range.endModLine + 1, range.endLine - 1, origPos) &&
        (origPos - modPos).length() > 1.0f) {
        defaultArrow.from = modPos;
        defaultArrow.to   = origPos;
    } else {
        defaultArrow.from = modPos + QVector3D(0, -80, 0);
        defaultArrow.to   = modPos;
    }

    BuildModArrowDialog dialog(arrows, defaultArrow, range.key, parent ? parent : gui);
    if (dialog.exec() != QDialog::Accepted)
        return;

    const QList<BuildModArrow> newArrows = dialog.arrows();

    gui->beginMacro(QStringLiteral("BuildModArrows"));

    // remove existing arrow blocks, bottom up so line numbers stay valid
    int removed = 0;
    for (int b = blocks.size() - 1; b >= 0; --b) {
        for (int i = blocks.at(b).end; i >= blocks.at(b).begin; --i) {
            gui->deleteLine(Where(range.modelName, range.modelIndex, i));
            ++removed;
        }
    }

    // insert the arrows just before BUILD_MOD END_MOD
    int insertAt = range.endModLine - removed;
    for (const BuildModArrow &arrow : newArrows) {
        for (const QString &line : arrow.lines())
            gui->insertLine(Where(range.modelName, range.modelIndex, insertAt++), line);
    }

    // make sure the step image is rendered again
    if (!step->pngName.isEmpty()) {
        const QFileInfo png(step->pngName);
        QFile::remove(QDir::currentPath() + QDir::separator() + Paths::assemDir + QDir::separator() + png.fileName());
    }

    gui->endMacro();
}
