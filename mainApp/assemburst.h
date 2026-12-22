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
 * The place burst is a second, smaller burst that shows where a submodel is
 * placed on the model. Its rays start at the edge of the model that is closest
 * to the submodel. It can be on for every step that places a submodel, and be
 * added to or left out of a single step. Every placed submodel gets its own burst:
 *   0 !LPUB ASSEM PLACE_BURST GLOBAL TRUE SIZE 1.00
 *   0 !LPUB ASSEM PLACE_BURST LOCAL FALSE
 * Without COLOR the rays are grey. The renderer saves the rectangle around
 * each placed submodel as a text in the assembly image file.
 *
 ***************************************************************************/

#ifndef ASSEMBURST_H
#define ASSEMBURST_H

#include <QGraphicsItem>
#include <QPixmap>

#include "metatypes.h"
#include "options.h"

class Meta;
class QWidget;
class Step;

class AssemBurstItem : public QGraphicsItem
{
public:
  // The burst stays inset pixels inside the parent
  AssemBurstItem(const QImage &burst, const QPoint &offset, qreal inset, QGraphicsItem *parent);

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

  // The submodels that a step adds to the model, or all parts it adds when there is no
  // submodel among them. csiParts are the lines of the step image, the first previousLineCount
  // come from earlier steps. Empty in the first step: there is no model yet to place it on.
  QVector<PlacedPiece> placedPieces(const QStringList &csiParts, int previousLineCount,
                                    const Where &top, const Where &bottom, bool &submodel);

  // The rectangles around the placed pieces, saved in the assembly image
  void           setPlaces(QImage &assembly, const QList<QRectF> &places);
  bool           hasPlaces(const QString &assemblyFile);
  QList<QRectF>  places(const QString &assemblyFile);

  QImage placeImage(const QImage &assembly, const QRectF &place, const BurstData &data, QPoint &offset);

  // Ask for the color and size
  bool getPlaceBurst(BurstData &data, QWidget *parent);

  void addPlace(Step *step);
  void changePlace(Step *step, QWidget *parent);
  void removePlace(Step *step);
}

#endif // ASSEMBURST_H
