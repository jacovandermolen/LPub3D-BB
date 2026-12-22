/****************************************************************************
**
** Copyright (C) 2026 LPub3D-BB contributors.
**
** This file may be used under the terms of the
** GNU General Public License (GPL) version 3.0
** which accompanies this distribution, and is
** available at http://www.gnu.org/licenses/gpl.html
**
** This program is distributed in the hope that it will be useful,
** but WITHOUT ANY WARRANTY; without even the implied warranty of
** MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
**
****************************************************************************/

/****************************************************************************
 *
 * Please see assemburst.h for a description of this file.
 *
 ***************************************************************************/

#include <cmath>
#include <random>
#include <vector>

#include <QCheckBox>
#include <QColorDialog>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QImageReader>
#include <QLineF>
#include <QtMath>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRegularExpression>

#include "assemburst.h"
#include "buildmodarrow.h"
#include "declarations.h"
#include "metaitem.h"
#include "lpub.h"
#include "resolution.h"
#include "step.h"

// Above the page and step group backgrounds, behind pointers, parts lists and numbers
static const qreal BURST_ZVALUE = -1.9;

static const float OUTLINE_WIDTH_INCHES = 0.055f;
static const float SHORTEST_RAY_INCHES  = 0.7f;

/* One row or column of the exact squared distance transform of
   Felzenszwalb and Huttenlocher: d[q] = min over p of (q-p)^2 + f[p] */

static void distanceTransform(const std::vector<float> &f, std::vector<float> &d,
                              std::vector<int> &v, std::vector<float> &z, int n)
{
  int k = 0;
  v[0] = 0;
  z[0] = -1e20f;
  z[1] = 1e20f;
  auto meet = [&f](int q, int p) {
    return ((f[q] + float(q) * q) - (f[p] + float(p) * p)) / (2.0f * (q - p));
  };
  for (int q = 1; q < n; q++) {
    float s = meet(q, v[k]);
    while (k > 0 && s <= z[k])
      s = meet(q, v[--k]);
    v[++k] = q;
    z[k]   = s;
    z[k+1] = 1e20f;
  }
  k = 0;
  for (int q = 0; q < n; q++) {
    while (z[k+1] < q)
      k++;
    d[q] = float(q - v[k]) * (q - v[k]) + f[v[k]];
  }
}

/* The assembly silhouette, grown by width pixels and filled with color.
   The result has a margin around the assembly image. */

static QImage outlineImage(const QImage &assembly, qreal width, const QColor &color, int margin)
{
  const int w = assembly.width() + 2 * margin;
  const int h = assembly.height() + 2 * margin;
  const int n = qMax(w, h);
  const float FAR_AWAY = 1e9f;
  std::vector<float> dist(size_t(w) * h, FAR_AWAY);
  for (int y = 0; y < assembly.height(); y++) {
    const QRgb *line = reinterpret_cast<const QRgb *>(assembly.constScanLine(y));
    float *row = &dist[size_t(y + margin) * w + margin];
    for (int x = 0; x < assembly.width(); x++)
      if (qAlpha(line[x]) > 127)
        row[x] = 0.0f;
  }
  std::vector<float> f(n), d(n), z(n + 1);
  std::vector<int>   v(n);
  for (int x = 0; x < w; x++) {
    for (int y = 0; y < h; y++)
      f[y] = dist[size_t(y) * w + x];
    distanceTransform(f, d, v, z, h);
    for (int y = 0; y < h; y++)
      dist[size_t(y) * w + x] = d[y];
  }
  QImage result(w, h, QImage::Format_ARGB32_Premultiplied);
  for (int y = 0; y < h; y++) {
    std::copy_n(&dist[size_t(y) * w], w, f.begin());
    distanceTransform(f, d, v, z, w);
    QRgb *line = reinterpret_cast<QRgb *>(result.scanLine(y));
    for (int x = 0; x < w; x++) {
      const qreal cover = qBound(0.0, width + 0.5 - std::sqrt(qreal(d[x])), 1.0);
      line[x] = qPremultiply(qRgba(color.red(), color.green(), color.blue(), qRound(255 * cover)));
    }
  }
  return result;
}

/* A star with points of uneven length and width, in a circle with radius 1 */

static QPainterPath starPath(int points, qreal inner, qreal shortest, unsigned seed)
{
  // mt19937 gives the same numbers on every platform, the std distributions do not
  std::mt19937 generator(seed);
  auto random = [&generator](qreal from, qreal to) {
    return from + (to - from) * (generator() / 4294967295.0);
  };
  auto at = [](qreal angle, qreal radius) {
    return QPointF(radius * std::cos(angle), radius * std::sin(angle));
  };
  const qreal step = 2.0 * M_PI / points;
  QPolygonF polygon;
  for (int i = 0; i < points; i++) {
    // long and short rays take turns
    const qreal length = i % 2 ? random(shortest, shortest + 0.2) : random(0.82, 1.0);
    polygon << at((i + random(-0.22, 0.22)) * step, length);
    polygon << at((i + 0.5 + random(-0.12, 0.12)) * step, inner * random(0.88, 1.1));
  }
  QPainterPath path;
  path.addPolygon(polygon);
  path.closeSubpath();
  return path;
}

QImage AssemBurst::image(const QImage &source, const BurstData &data, QPoint &offset)
{
  const QImage assembly = source.convertToFormat(QImage::Format_ARGB32);

  // The model, without the empty edge of the assembly image
  int left = assembly.width(), right = -1, top = -1, bottom = -1;
  for (int y = 0; y < assembly.height(); y++) {
    const QRgb *line = reinterpret_cast<const QRgb *>(assembly.constScanLine(y));
    for (int x = 0; x < assembly.width(); x++) {
      if (qAlpha(line[x]) > 127) {
        left  = qMin(left, x);
        right = qMax(right, x);
        if (top < 0)
          top = y;
        bottom = y;
      }
    }
  }
  if (right < 0)
    return QImage();

  const QRectF model(left, top, right - left + 1, bottom - top + 1);
  // Follow the shape of the model, but keep a long and flat model from getting a flat star
  const qreal longest = qMax(model.width(), model.height()) / 2.0;
  // and give a small model rays that are long enough to see
  const qreal shortestRay = resolution() * SHORTEST_RAY_INCHES;
  auto radius = [&](qreal half) {
    return half + qMax((0.65 * half + 0.35 * longest) * 1.5 - half, shortestRay) * data.size;
  };
  const qreal rx = radius(model.width() / 2.0);
  const qreal ry = radius(model.height() / 2.0);

  const qreal outlineWidth = data.outline ? qMax(1.0, qreal(resolution() * OUTLINE_WIDTH_INCHES)) : 0.0;
  const int   margin       = int(std::ceil(outlineWidth)) + 2;

  const QRect area = QRectF(model.center().x() - rx, model.center().y() - ry, 2 * rx, 2 * ry)
                         .toAlignedRect()
                         .united(assembly.rect().adjusted(-margin, -margin, margin, margin));
  offset = area.topLeft();

  QImage result(area.size(), QImage::Format_ARGB32_Premultiplied);
  if (result.isNull())
    return result;
  result.fill(Qt::transparent);

  QPainter painter(&result);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.translate(-offset);

  painter.save();
  painter.translate(model.center());
  painter.scale(rx, ry);
  painter.setPen(Qt::NoPen);

  // Short rays start further out, or they would stay hidden behind the model
  const qreal shift = qMax(0.0, 0.55 - (rx + ry - (model.width() + model.height()) / 2.0) / (rx + ry) * 2.0);

  auto fade = [&data](int full, qreal from) {
    QColor color(data.color);
    QRadialGradient gradient(QPointF(0, 0), 1.0);
    color.setAlpha(full);
    gradient.setColorAt(0.0, color);
    gradient.setColorAt(from, color);
    color.setAlpha(full * 45 / 100);
    gradient.setColorAt(from + (1.0 - from) * 0.55, color);
    color.setAlpha(0);
    gradient.setColorAt(1.0, color);
    return gradient;
  };
  // Long pale rays with a fuller, shorter star on top
  painter.setBrush(fade(180, 0.45 + shift));
  painter.drawPath(starPath(46, 0.50 + shift, 0.62 + shift * 0.5, 7));
  painter.setBrush(fade(225, 0.35 + shift));
  painter.drawPath(starPath(38, 0.42 + shift, 0.55 + shift * 0.6, 23));
  painter.restore();

  if (data.outline)
    painter.drawImage(QPoint(-margin, -margin),
                      outlineImage(assembly, outlineWidth, QColor(data.outlineColor), margin));
  painter.end();
  return result;
}

AssemBurstItem::AssemBurstItem(const QImage &_burst, const QPoint &_offset, qreal _inset, QGraphicsItem *parent)
  : QGraphicsItem(parent),
    burst(QPixmap::fromImage(_burst)),
    inset(_inset),
    offset(_offset)
{
  setZValue(BURST_ZVALUE);
  setData(ObjectId, UndefinedObj);
  setAcceptedMouseButtons(Qt::NoButton);
}

void AssemBurstItem::follow(const QGraphicsItem *assembly)
{
  prepareGeometryChange();
  setPos(assembly->pos() + offset);
  visibleRect = QRectF(QPointF(0, 0), burst.size());
  if (parentItem())
    visibleRect &= mapRectFromParent(parentItem()->boundingRect().adjusted(inset, inset, -inset, -inset));
}

void AssemBurstItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
  if (visibleRect.isEmpty())
    return;
  painter->setRenderHint(QPainter::SmoothPixmapTransform);
  painter->drawPixmap(visibleRect, burst, visibleRect);
}

/* Color, size and outline of the burst */

static bool getBurst(BurstData &data, const QString &title, const QString &defaultColorText,
                     const QString &defaultColor, bool hasOutline, QWidget *parent)
{
  QDialog dialog(parent);
  dialog.setWindowTitle(title);
  QFormLayout *layout = new QFormLayout(&dialog);

  auto colorButton = [&dialog](QString &color) {
    QPushButton *button = new QPushButton(&dialog);
    auto show = [button, &color]() {
      QPixmap sample(32, 16);
      sample.fill(QColor(color));
      button->setIcon(sample);
      button->setIconSize(sample.size());
      button->setText(color);
    };
    show();
    QObject::connect(button, &QPushButton::clicked, &dialog, [&dialog, &color, show]() {
      const QColor chosen = QColorDialog::getColor(QColor(color), &dialog);
      if (chosen.isValid()) {
        color = chosen.name();
        show();
      }
    });
    return button;
  };

  QCheckBox *sameColor = new QCheckBox(defaultColorText, &dialog);
  sameColor->setChecked(data.color.isEmpty());
  layout->addRow(QString(), sameColor);

  QString ownColor = data.color.isEmpty() ? defaultColor : data.color;
  QPushButton *color = colorButton(ownColor);
  color->setEnabled(!sameColor->isChecked());
  QObject::connect(sameColor, &QCheckBox::toggled, color, &QWidget::setDisabled);
  layout->addRow(QObject::tr("Color:"), color);

  QDoubleSpinBox *size = new QDoubleSpinBox(&dialog);
  size->setRange(0.2, 5.0);
  size->setSingleStep(0.1);
  size->setValue(double(data.size));
  layout->addRow(QObject::tr("Size:"), size);

  if (hasOutline) {
    QCheckBox *outline = new QCheckBox(QObject::tr("Edge around the assembly"), &dialog);
    outline->setChecked(data.outline);
    layout->addRow(QString(), outline);

    QPushButton *outlineColor = colorButton(data.outlineColor);
    outlineColor->setEnabled(data.outline);
    QObject::connect(outline, &QCheckBox::toggled, outlineColor, &QWidget::setEnabled);
    QObject::connect(outline, &QCheckBox::toggled, &dialog, [&data](bool checked) { data.outline = checked; });
    layout->addRow(QObject::tr("Edge color:"), outlineColor);
  }

  QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
  QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
  QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  layout->addRow(buttons);

  if (dialog.exec() != QDialog::Accepted)
    return false;
  data.color   = sameColor->isChecked() ? QString() : ownColor;
  data.size    = float(size->value());
  return true;
}

static bool isInStep(Step *step, BurstMeta &burst)
{
  const Where top = step->topOfStep(), bottom = step->bottomOfStep(), here = burst.here();
  return here.modelName == top.modelName &&
         here.lineNumber >= top.lineNumber && here.lineNumber <= bottom.lineNumber;
}

// Set the burst for this step only. The meta is one of the bursts of the step.
static void setBurst(Step *step, BurstMeta &meta, const BurstData &data)
{
  MetaItem mi;
  const bool inStep = isInStep(step, meta);
  meta.setValue(data);
  if (inStep) {
    mi.replaceMeta(meta.here(), meta.format(meta.pushed, meta.global));
  } else {
    mi.setMetaTopOf(step->topOfStep(), step->bottomOfStep(), &meta, 1, true/*local*/, false/*askLocal*/);
  }
}

QString AssemBurst::defaultColor(Meta &meta)
{
  const BackgroundData background = meta.LPub.pli.background.value();
  if (background.type == BackgroundData::BgColor && QColor(background.string).isValid())
    return background.string;
  return "#9ecaff";
}

void AssemBurst::add(Step *step)
{
  BurstData data;
  data.display = true;
  setBurst(step, step->burst, data);
}

void AssemBurst::change(Step *step, Meta &meta, QWidget *parent)
{
  BurstData data = step->burst.value();
  if (getBurst(data, QObject::tr("Star Burst"), QObject::tr("Same color as the parts list background"),
               defaultColor(meta), true, parent))
    setBurst(step, step->burst, data);
}

void AssemBurst::remove(Step *step)
{
  if (step->burst.pushed && isInStep(step, step->burst)) {
    MetaItem mi;
    mi.deleteMeta(step->burst.here());
  } else {
    // set for more steps: only switch this one off
    setBurst(step, step->burst, BurstData());
  }
}

/* The burst where a submodel is placed */

static const char *PLACE_BURST_COLOR = "#7d7d7d";
static const char *PLACE_TEXT_KEY    = "LPubPlaced";

// A submodel of one part is there for the build instructions, e.g. a callout made from a part
static bool hasMoreParts(const QString &modelName)
{
  int parts = 0;
  const QStringList lines = lpub->ldrawFile.contents(modelName);
  for (const QString &line : lines) {
    QStringList tokens;
    split(line, tokens);
    if (tokens.size() != 15 || tokens[0] != "1" || isBuildModArrowPiece(tokens[14]))
      continue;
    if (++parts > 1 || (lpub->ldrawFile.isSubmodel(tokens[14]) && hasMoreParts(tokens[14])))
      return true;
  }
  return false;
}

static QVector<float> linePosition(const QStringList &tokens)
{
  QVector<float> position;
  for (int i = 2; i < 14; i++)
    position << tokens[i].toFloat();
  return position;
}

QVector<PlacedPiece> AssemBurst::placedPieces(const QStringList &csiParts, int previousLineCount,
                                              const Where &top, const Where &bottom, bool &submodel)
{
  QVector<PlacedPiece> submodels, parts;
  submodel = false;

  int index = -1;
  for (int i = 0; i < csiParts.size(); i++) {
    QStringList tokens;
    split(csiParts[i], tokens);
    if (tokens.size() != 15 || tokens[0] != "1" || isBuildModArrowPiece(tokens[14]))
      continue;
    index++;
    if (i < previousLineCount)
      continue;
    PlacedPiece piece;
    piece.index   = index;
    piece.name    = tokens[14];
    piece.drawnAt = linePosition(tokens);
    parts << piece;
    if (lpub->ldrawFile.isSubmodel(tokens[14]) && hasMoreParts(tokens[14]))
      submodels << piece;
  }
  if (index + 1 == parts.size())
    return QVector<PlacedPiece>();

  submodel = !submodels.isEmpty();
  QVector<PlacedPiece> &placed = submodel ? submodels : parts;

  // Pieces that a build modification shows away from their place: the n-th part line before
  // END_MOD is the n-th part line after it
  static const QRegularExpression modRx("^\\s*0\\s+!?LPUB\\s+BUILD_MOD\\s+(BEGIN|END_MOD|END)\\b");
  QVector<QStringList> moved, original;
  QVector<QStringList> *part = nullptr;
  for (Where here = top; here.lineNumber < bottom.lineNumber; here.lineNumber++) {
    const QString line = lpub->ldrawFile.readLine(here.modelName, here.lineNumber);
    const QRegularExpressionMatch match = modRx.match(line);
    if (match.hasMatch()) {
      if (match.captured(1) == "BEGIN") {
        moved.clear();
        original.clear();
        part = &moved;
      } else if (match.captured(1) == "END_MOD") {
        part = &original;
      } else {
        part = nullptr;
        for (int i = 0; i < qMin(moved.size(), original.size()); i++)
          for (PlacedPiece &piece : placed)
            if (moved[i][14].compare(piece.name, Qt::CaseInsensitive) == 0 &&
                original[i][14].compare(piece.name, Qt::CaseInsensitive) == 0 &&
                linePosition(moved[i]) == piece.drawnAt)
              piece.placedAt = linePosition(original[i]);
      }
    } else if (part) {
      QStringList tokens;
      split(line, tokens);
      if (tokens.size() == 15 && tokens[0] == "1" && !isBuildModArrowPiece(tokens[14]))
        part->append(tokens);
    }
  }
  return placed;
}

void AssemBurst::setPlaces(QImage &assembly, const QList<QRectF> &places)
{
  QStringList texts;
  for (const QRectF &place : places)
    texts << QString("%1 %2 %3 %4").arg(place.x()).arg(place.y()).arg(place.width()).arg(place.height());
  assembly.setText(PLACE_TEXT_KEY, texts.isEmpty() ? QString("NONE") : texts.join(';'));
}

bool AssemBurst::hasPlaces(const QString &assemblyFile)
{
  return !QImageReader(assemblyFile).text(PLACE_TEXT_KEY).isEmpty();
}

QList<QRectF> AssemBurst::places(const QString &assemblyFile)
{
  QList<QRectF> places;
  const QStringList texts = QImageReader(assemblyFile).text(PLACE_TEXT_KEY).split(';');
  for (const QString &text : texts) {
    const QStringList values = text.split(' ');
    if (values.size() == 4)
      places << QRectF(values[0].toDouble(), values[1].toDouble(), values[2].toDouble(), values[3].toDouble());
  }
  return places;
}

/* The pixel outside the model that is closest to a point. An opening in the model does not count. */

static QPointF nearestOutside(const QImage &assembly, const QPointF &point)
{
  // One pixel for a block of pixels is accurate enough
  const int block = qMax(1, qMax(assembly.width(), assembly.height()) / 400);
  // with a free edge around the image, so that all of the outside is connected
  const int w = assembly.width() / block + 3;
  const int h = assembly.height() / block + 3;
  enum { Free, Model, Outside };
  std::vector<char> cells(size_t(w) * h, Free);
  for (int y = 0; y < assembly.height(); y++) {
    const QRgb *line = reinterpret_cast<const QRgb *>(assembly.constScanLine(y));
    for (int x = 0; x < assembly.width(); x++)
      if (qAlpha(line[x]) > 127)
        cells[size_t(y / block + 1) * w + x / block + 1] = Model;
  }

  QPointF nearest = point;
  qreal   shortest = -1;
  std::vector<QPoint> todo = { QPoint(0, 0) };
  cells[0] = Outside;
  while (!todo.empty()) {
    const QPoint cell = todo.back();
    todo.pop_back();
    const QPointF pixel((cell.x() - 0.5) * block, (cell.y() - 0.5) * block);
    const qreal distance = QLineF(point, pixel).length();
    if (shortest < 0 || distance < shortest) {
      shortest = distance;
      nearest  = pixel;
    }
    for (const QPoint &step : { QPoint(1, 0), QPoint(-1, 0), QPoint(0, 1), QPoint(0, -1) }) {
      const QPoint next = cell + step;
      if (next.x() < 0 || next.y() < 0 || next.x() >= w || next.y() >= h)
        continue;
      char &state = cells[size_t(next.y()) * w + next.x()];
      if (state == Free) {
        state = Outside;
        todo.push_back(next);
      }
    }
  }
  return nearest;
}

/* Rays on one side of a center only, pointing to the right, in a circle with radius 1. The
   rays start on the circle with radius inner and get shorter towards the sides. */

static QPainterPath fanPath(int points, qreal inner, qreal shortest, unsigned seed)
{
  std::mt19937 generator(seed);
  auto random = [&generator](qreal from, qreal to) {
    return from + (to - from) * (generator() / 4294967295.0);
  };
  auto at = [](qreal angle, qreal radius) {
    return QPointF(radius * std::cos(angle), radius * std::sin(angle));
  };
  const qreal widest = qDegreesToRadians(95.0);
  const qreal step   = 2.0 * widest / points;
  QPolygonF polygon;
  polygon << QPointF(0, 0) << at(-widest, inner);
  for (int i = 0; i < points; i++) {
    const qreal angle  = -widest + (i + 0.5 + random(-0.25, 0.25)) * step;
    // long and short rays take turns
    const qreal length = i % 2 ? random(shortest, shortest + 0.15) : random(0.8, 1.0);
    const qreal side   = std::pow(std::fabs(angle) / widest, 3);
    polygon << at(angle, inner + (length - inner) * (1.0 - 0.6 * side))
            << at(-widest + (i + 1 + random(-0.12, 0.12)) * step, inner);
  }
  QPainterPath path;
  path.addPolygon(polygon);
  path.closeSubpath();
  return path;
}

QImage AssemBurst::placeImage(const QImage &source, const QRectF &place, const BurstData &data, QPoint &offset)
{
  const QImage  assembly = source.convertToFormat(QImage::Format_ARGB32);
  const QPointF edge     = nearestOutside(assembly, place.center());

  // The rays come from a point behind the model, on the side of the submodel. It is far enough
  // from the edge to give the rays some width where they come out.
  const qreal ray    = qBound(resolution() * SHORTEST_RAY_INCHES,
                              0.5 * qMax(place.width(), place.height()),
                              0.45 * qMax(assembly.width(), assembly.height()));
  const qreal hidden = 0.5 * ray;
  QLineF inward(edge, place.center());
  if (inward.length() < 1.0)
    inward.setP2(QRectF(assembly.rect()).center());
  if (inward.length() >= 1.0)
    inward.setLength(hidden);
  const QPointF center = inward.p2();
  const qreal   radius = hidden + ray * data.size;

  const QRect area = QRectF(center.x() - radius, center.y() - radius, 2 * radius, 2 * radius).toAlignedRect();
  offset = area.topLeft();
  QImage result(area.size(), QImage::Format_ARGB32_Premultiplied);
  if (result.isNull())
    return result;
  result.fill(Qt::transparent);

  QPainter painter(&result);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.translate(center - offset);
  painter.rotate(-inward.angle() + 180.0);
  painter.scale(radius, radius);
  painter.setPen(Qt::NoPen);

  const qreal start = hidden / radius;
  auto fade = [&](int full) {
    QColor color(data.color.isEmpty() ? QString(PLACE_BURST_COLOR) : data.color);
    QRadialGradient gradient(QPointF(0, 0), 1.0);
    color.setAlpha(full);
    gradient.setColorAt(0.0, color);
    gradient.setColorAt(start, color);
    color.setAlpha(full * 55 / 100);
    gradient.setColorAt(start + (1.0 - start) * 0.5, color);
    color.setAlpha(full * 8 / 100);
    gradient.setColorAt(1.0, color);
    return gradient;
  };
  painter.setBrush(fade(150));
  painter.drawPath(fanPath(19, start * 0.95, start + (1.0 - start) * 0.45, 11));
  painter.setBrush(fade(90));
  painter.drawPath(fanPath(15, start * 0.95, start + (1.0 - start) * 0.25, 5));
  painter.end();
  return result;
}

bool AssemBurst::getPlaceBurst(BurstData &data, QWidget *parent)
{
  return getBurst(data, QObject::tr("Burst Behind New Parts"), QObject::tr("Grey"), PLACE_BURST_COLOR, false, parent);
}

void AssemBurst::addPlace(Step *step)
{
  // color and size of the setting for all steps, if there is one
  BurstData data = step->placeBurst.value();
  data.display = true;
  setBurst(step, step->placeBurst, data);
}

void AssemBurst::changePlace(Step *step, QWidget *parent)
{
  BurstData data = step->placeBurst.value();
  if (getPlaceBurst(data, parent))
    setBurst(step, step->placeBurst, data);
}

void AssemBurst::removePlace(Step *step)
{
  PlaceBurstMeta allSteps = step->placeBurst;
  allSteps.pop();
  if (step->placeBurst.pushed && isInStep(step, step->placeBurst) && !(step->placesSubmodel && allSteps.value().display)) {
    MetaItem mi;
    mi.deleteMeta(step->placeBurst.here());
  } else {
    // on for all steps: only switch this one off
    setBurst(step, step->placeBurst, BurstData());
  }
}
