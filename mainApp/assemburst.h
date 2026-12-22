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
 * A star burst behind an assembly image, meant for the step in which the
 * model is finished. It is made from the assembly image itself: the rays
 * start at the middle of the model and fade out, and an optional light edge
 * follows the contour of the model.
 *
 * It is stored in the step as one line:
 *   0 !LPUB ASSEM BURST LOCAL TRUE COLOR "#ffc83d" SIZE 1.00 OUTLINE "#ffffff"
 * Without COLOR the rays have the background color of the parts list.
 *
 ***************************************************************************/

#ifndef ASSEMBURST_H
#define ASSEMBURST_H

#include <QGraphicsItem>
#include <QPixmap>

#include "metatypes.h"

class Meta;
class QWidget;
class Step;

class AssemBurstItem : public QGraphicsItem
{
public:
  // The burst stays inset pixels inside the parent
  AssemBurstItem(const QPixmap &assembly, const BurstData &data, qreal inset, QGraphicsItem *parent);

  // Keep the burst behind the assembly image, inside the page or callout
  void follow(const QGraphicsItem *assembly);

  QRectF boundingRect() const override { return visibleRect; }
  // Empty, so that the mouse only finds the items above and below the burst
  QPainterPath shape() const override { return QPainterPath(); }
  void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

private:
  QPixmap burst;
  qreal   inset;
  QPointF offset;       // of the burst image from the assembly image
  QRectF  visibleRect;
};

namespace AssemBurst
{
  // The burst image; offset is its top left corner in assembly image pixels.
  // Null when the assembly image is empty.
  QImage image(const QImage &assembly, const BurstData &data, QPoint &offset);

  // The color of the rays when the burst has no color of its own
  QString defaultColor(Meta &meta);

  void add(Step *step);
  void change(Step *step, Meta &meta, QWidget *parent);
  void remove(Step *step);
}

#endif // ASSEMBURST_H
