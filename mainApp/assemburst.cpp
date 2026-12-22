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
#include <QtMath>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>

#include "assemburst.h"
#include "declarations.h"
#include "metaitem.h"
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
  const float FAR = 1e9f;
  std::vector<float> dist(size_t(w) * h, FAR);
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

AssemBurstItem::AssemBurstItem(const QPixmap &assembly, const BurstData &data, qreal _inset, QGraphicsItem *parent)
  : QGraphicsItem(parent),
    inset(_inset)
{
  QPoint topLeft;
  burst  = QPixmap::fromImage(AssemBurst::image(assembly.toImage(), data, topLeft));
  offset = topLeft;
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

static bool getBurst(BurstData &data, const QString &defaultColor, QWidget *parent)
{
  QDialog dialog(parent);
  dialog.setWindowTitle(QObject::tr("Star Burst"));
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

  QCheckBox *sameColor = new QCheckBox(QObject::tr("Same color as the parts list background"), &dialog);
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

  QCheckBox *outline = new QCheckBox(QObject::tr("Edge around the assembly"), &dialog);
  outline->setChecked(data.outline);
  layout->addRow(QString(), outline);

  QPushButton *outlineColor = colorButton(data.outlineColor);
  outlineColor->setEnabled(data.outline);
  QObject::connect(outline, &QCheckBox::toggled, outlineColor, &QWidget::setEnabled);
  layout->addRow(QObject::tr("Edge color:"), outlineColor);

  QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
  QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
  QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  layout->addRow(buttons);

  if (dialog.exec() != QDialog::Accepted)
    return false;
  data.color   = sameColor->isChecked() ? QString() : ownColor;
  data.size    = float(size->value());
  data.outline = outline->isChecked();
  return true;
}

static void setBurst(Step *step, const BurstData &data)
{
  MetaItem mi;
  BurstMeta burst = step->burst;
  burst.setValue(data);
  const Where top = step->topOfStep(), bottom = step->bottomOfStep(), here = burst.here();
  const bool inStep = here.modelName == top.modelName &&
                      here.lineNumber >= top.lineNumber && here.lineNumber <= bottom.lineNumber;
  if (inStep)
    mi.replaceMeta(here, burst.format(burst.pushed, burst.global));
  else
    mi.setMetaTopOf(top, bottom, &burst, 1, true/*local*/, false/*askLocal*/);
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
  setBurst(step, data);
}

void AssemBurst::change(Step *step, Meta &meta, QWidget *parent)
{
  BurstData data = step->burst.value();
  if (getBurst(data, defaultColor(meta), parent))
    setBurst(step, data);
}

void AssemBurst::remove(Step *step)
{
  const Where top = step->topOfStep(), bottom = step->bottomOfStep(), here = step->burst.here();
  if (step->burst.pushed && here.modelName == top.modelName &&
      here.lineNumber >= top.lineNumber && here.lineNumber <= bottom.lineNumber) {
    MetaItem mi;
    mi.deleteMeta(here);
  } else {
    // set for more steps: only switch this one off
    BurstData data;
    setBurst(step, data);
  }
}
