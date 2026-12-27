/****************************************************************************
**
** Copyright (C) 2007-2009 Kevin Clague. All rights reserved.
** Copyright (C) 2015 - 2025 Trevor SANDY. All rights reserved.
**
** This file may be used under the terms of the GNU General Public
** License version 2.0 as published by the Free Software Foundation
** and appearing in the file LICENSE.GPL included in the packaging of
** this file.  Please review the following information to ensure GNU
** General Public Licensing requirements will be met:
** http://www.trolltech.com/products/qt/opensource.html
**
** This file is provided AS IS with NO WARRANTY OF ANY KIND, INCLUDING THE
** WARRANTY OF DESIGN, MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE.
**
****************************************************************************/

/****************************************************************************
 *
 * This class encapsulates the external renderers.  For now, this means
 * only ldglite.
 *
 * Please see lpub.h for an overall description of how the files in LPub3D
 * make up the LPub3D program.
 *
 ***************************************************************************/

#include <QtWidgets>
#include <QString>
#include <QStringList>
#include <QPixmap>
#include <QProcess>
#include <QFile>
#include <QDir>
#include <QTextStream>
#include <QImageReader>
#include <QtConcurrent>

#include "lpub.h"
#include "render.h"
#include "assemburst.h"
#include "resolution.h"
#include "meta.h"
#include "math.h"
#include "step.h"
#include "lpub_preferences.h"
#include "application.h"


#include "paths.h"

#include "lc_file.h"
#include "project.h"
#include "piece.h"
#include "pieceinf.h"
#include "lc_profile.h"
#include "lc_model.h"
#include "lc_view.h"
#include "camera.h"
#include "lc_qhtmldialog.h"
#include "lc_partselectionwidget.h"

#include "lc_library.h"

#ifdef Q_OS_WIN
#include <Windows.h>
#endif

Render *renderer;

Native  native;

const QString nativeExportNames[] =
{
  "",                // 0  PAGE_PROCESS
  "PDF",             // 1  EXPORT_PDF
  "PNG",             // 2  EXPORT_PNG
  "JPG",             // 3  EXPORT_JPG
  "BMP",             // 4  EXPORT_BMP
  "3DS MAX",         // 5  EXPORT_3DS_MAX
  "COLLADA",         // 6  EXPORT_COLLADA
  "WAVEFRONT",       // 7  EXPORT_WAVEFRONT
  "STL",             // 8  EXPORT_STL
  "POVRAY",          // 9  EXPORT_POVRAY
  "BRICKLINK",       // 10 EXPORT_BRICKLINK
  "CSV",             // 11 EXPORT_CSV
  "ELEMENT",         // 12 EXPORT_ELEMENT
  "HTML Parts",      // 13 EXPORT_HTML_PARTS
  "HTML Steps",      // 14 EXPORT_HTML_STEPS
  "POV-RAY Render",  // 15 RENDER_POVRAY
  "Blender Render",  // 16 BLENDER_RENDER
  "Blender Import",  // 17 BLENDER_IMPORT
  "Bill Of Material" // 18 GENERATE_BOM
};

//#define LduDistance 5729.57
//#define _CA "-ca0.01"
#define LP3D_CA 0.01
#define LP3D_CDF 1.0
#define USE_ALPHA "+UA"

#define SNAPSHOTS_LIST_THRESHOLD 3

static double pi = 4*atan(1.0);

// the default camera distance for real size
static float LduDistance = float(10.0/tan(0.005*pi/180));

bool notEqual(const double v1, const double v2, int p = 4)
{
    const QString _v1 = QString::number(v1,'f',p);
    const QString _v2 = QString::number(v2,'f',p);
    const bool     r  = _v1 != _v2;
    return r;
}

// renderer timeout in milliseconds
int Render::rendererTimeout() {
    if (Preferences::rendererTimeout == -1)
        return -1;
    else
        return Preferences::rendererTimeout*60*1000;
}

const QString Render::fixupDirname(const QString &dirNameIn) {
#ifdef Q_OS_WIN
    long     length = 0;
    TCHAR*   buffer = nullptr;
//  30/11/2014 Generating "invalid conversion from const ushort to const wchar" compile error:
//  LPCWSTR dirNameWin = dirNameIn.utf16();
    LPCWSTR dirNameWin = reinterpret_cast<LPCWSTR>(dirNameIn.utf16());

// First obtain the size needed by passing nullptr and 0.

    length = GetShortPathName(dirNameWin, nullptr, 0);

    if (length == 0) {
        QString message = QObject::tr("Couldn't get length of short path name length, lastError is %1, trying long path name").arg(GetLastError());
#ifdef QT_DEBUG_MODE
        qDebug() << qPrintable(message);
#else
        emit gui->messageSig(LOG_INFO, message);
#endif
        return dirNameIn;
    }
// Dynamically allocate the correct size
// (terminating null char was included in length)

    buffer = new TCHAR[length];

// Now simply call again using same long path.

    length = GetShortPathName(dirNameWin, buffer, length);

    if (length == 0) {
        QString message = QObject::tr("Couldn't get length of short path name length, lastError is %1, trying long path name").arg(GetLastError());
#ifdef QT_DEBUG_MODE
        qDebug() << qPrintable(message);
#else
        emit gui->messageSig(LOG_INFO, message);
#endif
        delete [] buffer;
        return dirNameIn;
    }

    QString dirNameOut = QString::fromWCharArray(buffer);

    delete [] buffer;
    return dirNameOut;
#else
        return dirNameIn;
#endif
}

int Render::getRenderer()
{
  // Native is the only supported renderer
  return RENDERER_NATIVE;
}

int Render::getDistanceRendererIndex()
{
  return 0; // RENDERER_NATIVE
}

void Render::setRenderer(int id)
{
  Q_UNUSED(id)
  renderer = &native;
}


const QString Render::getRotstepMeta(RotStepMeta &rotStep, bool isKey /*false*/) {
  QString rotstepString;
  if (isKey) {
      rotstepString = QString("%1_%2_%3_%4")
                              .arg(qRound(rotStep.value().rots[0]))
                              .arg(qRound(rotStep.value().rots[1]))
                              .arg(qRound(rotStep.value().rots[2]))
                              .arg(rotStep.value().type.isEmpty() ? "REL" :
                                   rotStep.value().type.trimmed());
  } else {
      rotstepString = QString("0 // ROTSTEP %1 %2 %3 %4")
                              .arg(rotStep.value().type.isEmpty() ? "REL" :
                                   rotStep.value().type.trimmed())
                              .arg(rotStep.value().rots[0])
                              .arg(rotStep.value().rots[1])
                              .arg(rotStep.value().rots[2]);
  }

  //gui->messageSig(LOG_DEBUG,QString("ROTSTEP String: %1").arg(rotstepString));

  return rotstepString;
}

int Render::setLDrawHeaderAndFooterMeta(QStringList &lines, const QString &_modelName, int _type, int displayType)
{
    QStringList tokens;
    Options::Mt imageType = static_cast<Options::Mt>(_type);
    DisplayType modelType = static_cast<DisplayType>(displayType);
    QString modelName = _modelName;
    QString baseName  = imageType == Options::SMI ? lpub->ldrawFile.description(_modelName) : QFileInfo(_modelName).completeBaseName();
    baseName          = QString("%1").arg(baseName.replace(baseName.indexOf(baseName.at(0)),1,baseName.at(0).toUpper()));
    bool isSpecial    = modelType >= DT_MODEL_DEFAULT;
    bool isMPD        = imageType == Options::SMI || imageType == Options::MON;  // always MPD if imageType is SMI or MON[o] image
    bool isModel      = isMPD || isSpecial || imageType == Options::CSI;         // all except Options::PLI

    QString type;
    // Test if lines contain submodel or inline unofficial part (i.e. isMPD)
    for (int i = 0; i < lines.size(); i++) {
        QString line = lines.at(i);
        split(line, tokens);
        if (tokens[0] == "1" && tokens.size() == 15) {
            type = tokens[tokens.size()-1];
            if (!isMPD) {
                if (Preferences::enableFadeSteps) {
                    QString fadeSfx = QString("%1.").arg(FADE_SFX);
                    if (type.contains(fadeSfx)) {
                        type = type.replace(fadeSfx,".");
                        if ((isMPD = lpub->ldrawFile.isSubmodel(type) || lpub->ldrawFile.isUnofficialPart(type)))
                            break;
                    }
                }
                if (Preferences::enableHighlightStep) {
                    QString highlightSfx = QString("%1.").arg(HIGHLIGHT_SFX);
                    if (type.contains(highlightSfx)) {
                        type = type.replace(highlightSfx,".");
                        if ((isMPD = lpub->ldrawFile.isSubmodel(type) || lpub->ldrawFile.isUnofficialPart(type)))
                            break;
                    }
                }
                if ((isMPD = lpub->ldrawFile.isSubmodel(type) || lpub->ldrawFile.isUnofficialPart(type)))
                    break;
            }
        }
    }

    if (!isMPD)
      isMPD = isModel;
    bool appendNameHeader = isMPD && type.toLower() == modelName.toLower();
    QFileInfo fileInfo(modelName);

    // special case where the modelName will match the line type name so we append '-Smi' to the modelName
    if (imageType == Options::SMI) {
         QString smi(SUBMODEL_IMAGE_BASENAME);
         baseName = baseName.append(QString("-%1").arg(smi.toUpper()));
         if (appendNameHeader)
            modelName = fileInfo.baseName().append(QString("-%1.%2").arg(smi.toUpper(), fileInfo.suffix()));
    }

    // case where PLI is an MPD - i.e. LDCad generated part, append name to workaround Visual Editor abend
    if (imageType == Options::PLI && isMPD) {
        modelName.prepend("Pli_");
        baseName.prepend("Pli_");
    }

    // special case where model file is a display model or final step in fade step document
    if (isSpecial) {
        baseName = baseName.append("_Display_Model");
        if (appendNameHeader)
           modelName = fileInfo.baseName().append(QString("_Display_Model.%1").arg(fileInfo.suffix()));
    }

    // description and name are already added to mono image
    if (imageType != Options::MON) {
        if (isMPD) {
            if (!isModel)
                lines.prepend(QString("0 BFC CERTIFY CCW"));
            lines.prepend(QString("0 !LICENSE %1 ").arg(VER_LDRAW_FILE_LICENSE_STR));
            lines.prepend(QString("0 !LDRAW_ORG %1").arg(isModel ? VER_UNOFFICIAL_MODEL_STR : VER_UNOFFICIAL_PART_STR));
        }
        lines.prepend(QString("0 Author: %1").arg(Preferences::defaultAuthor));
        lines.prepend(QString("0 Name: %1").arg(modelName));
        lines.prepend(QString("0 %1").arg(baseName));
    }

    if (isMPD) {
        lines.prepend(QString("0 FILE %1").arg(modelName));
        lines.append("0 NOFILE");
    }

    return isMPD;
}

bool Render::clipImage(QString const &pngName) {

    QImage toClip(QDir::toNativeSeparators(pngName));
    QRect clipBox;

    int minX = toClip.width(); int maxX = 0;
    int minY = toClip.height();int maxY = 0;

    for(int x=0; x < toClip.width(); x++)
        for(int y=0; y < toClip.height(); y++)
            if (qAlpha(toClip.pixel(x, y)))
            {
                minX = qMin(x, minX);
                minY = qMin(y, minY);
                maxX = qMax(x, maxX);
                maxY = qMax(y, maxY);
            }

    if (minX > maxX || minY > maxY) {
        emit gui->messageSig(LOG_STATUS, QObject::tr("No opaque content in ").arg(pngName));
        return false;
    } else {
        clipBox.setCoords(minX, minY, maxX, maxY);
    }

    //save clipBox;
    QImage clippedImage = toClip.copy(clipBox);
    QString clipMsg = QObject::tr("%1 (w:%2 x h:%3)")
                                  .arg(pngName)
                                  .arg(clippedImage.width())
                                  .arg(clippedImage.height());

    QImageWriter Writer(QDir::toNativeSeparators(pngName));
    if (Writer.format().isEmpty())
            Writer.setFormat("PNG");

    if (Writer.write(clippedImage)) {
        emit gui->messageSig(LOG_STATUS, QObject::tr("Clipped image saved '%1'")
                                                     .arg(clipMsg));
    } else {
        emit gui->messageSig(LOG_ERROR, QObject::tr("Failed to save clipped image '%1': %2")
                                                    .arg(clipMsg, Writer.errorString()));
        return false;
    }
    return true;
 }

// Shared calculations
float stdCameraDistance(Meta &meta, float scale) {
    float onexone;
    float factor;

    // Do the math in pixels
    onexone  = 20*meta.LPub.resolution.ldu(); // size of 1x1 in units
    onexone *= meta.LPub.resolution.value();  // size of 1x1 in pixels
    onexone *= scale;
    factor   = LPub::pageSize(meta.LPub.page, XX)/onexone; // in pixels;
//#ifdef QT_DEBUG_MODE
//    logTrace() << "\n" << QString("DEBUG - STANDARD CAMERA DISTANCE")
//               << "\n" << QString("PI [4*atan(1.0)]                    : %1").arg(double(pi))
//               << "\n" << QString("LduDistance [10.0/tan(0.005*pi/180)]: %1").arg(double(LduDistance))
//               << "\n" << QString("Page Width [pixels]                 : %1").arg(LPub::pageSize(meta.LPub.page, XX))
//               << "\n" << QString("Resolution [LDU]                    : %1").arg(QString::number(double(meta.LPub.resolution.ldu()), 'f' ,10))
//               << "\n" << QString("Resolution [pixels]                 : %1").arg(double(meta.LPub.resolution.value()))
//               << "\n" << QString("Scale                               : %1").arg(double(scale))
//               << "\n" << QString("1x1 [20*res.ldu*res.pix*scale]      : %1").arg(QString::number(double(onexone), 'f' ,10))
//               << "\n" << QString("Factor [Page size/OnexOne]          : %1").arg(QString::number(double(factor), 'f' ,10))
//               << "\n" << QString("Cam Distance [Factor*LduDistance]   : %1").arg(QString::number(double(factor*LduDistance), 'f' ,10))
//                  ;
//#endif
    return factor*LduDistance;
}

const QStringList Render::getImageAttributes(const QString &pngName)
{
    QFileInfo fileInfo(pngName);
    QString cleanString = fileInfo.completeBaseName();
    if (Preferences::enableFadeSteps && pngName.endsWith(FADE_SFX))
        cleanString.chop(QString(FADE_SFX).size());
    else
    if (Preferences::enableHighlightStep && pngName.endsWith(HIGHLIGHT_SFX))
        cleanString.chop(QString(HIGHLIGHT_SFX).size());

    QStringList cleanStringList = cleanString.split("_");

    // treat parts with '_' in the name - decode
    if (cleanStringList.at(nType).count(";"))
        cleanStringList[nType].replace(";", "_");

    // treat parts with renderer index prefix
    static QRegularExpression renderIdRx;
    QRegularExpressionMatch match;
    renderIdRx.setPattern("(?:~[0-9a-f]{8})?-([0-3])$"); // orientation tag and renderer index
    int rendererIndex = cleanStringList.at(nType).lastIndexOf(renderIdRx, -1, &match);
    if (rendererIndex > -1) {
        int rendererId = match.captured(1).toInt();
        bool rendererSuffix = rendererId == getRenderer();
        // get type name without renderer index
        if (rendererSuffix) {
            const QString type = cleanStringList[nType].left(rendererIndex);
            cleanStringList[nType] = type;
        }
    }

    return cleanStringList;
}

bool Render::compareImageAttributes(
    const QStringList &attributes,
    const QString &compareKey,
    bool pare)
{
    bool result;
    QString message;
    QStringList attributesList = attributes;
    if (attributesList.size() >= nBaseAttributes) {
        if (!compareKey.endsWith("SUB") &&
             attributes.endsWith("SUB"))
           attributesList.removeLast();
        if (pare) {
            attributesList.removeAt(nResType);
            attributesList.removeAt(nResolution);
            attributesList.removeAt(nPageWidth);
            attributesList.removeAt(nColorCode);
            attributesList.removeAt(nType);
        }
        const QString attributesKey = attributesList.join("_");
        result = compareKey != attributesKey;
        if (Preferences::debugLogging) {
            message = QObject::tr("Attributes compare: [%1], attributesKey [%2], compareKey [%3]")
                                  .arg(result ? "No Match - usingSnapshotArgs (attributes)" : "Match",
                                       attributesKey, compareKey);
            emit gui->messageSig(LOG_DEBUG, message);
        }
    } else {
        result = false;
        message = QObject::tr("Malformed image file attributes list [%1]")
                              .arg(attributesList.join("_"));
        emit gui->messageSig(LOG_NOTICE, message);
    }
    return result;
}

void Render::getStudStyleAndAutoEdgeSettings(
        StudStyleMeta *ssm, HighContrastColorMeta *hccm, AutoEdgeColorMeta *acm,
        QString &ss, QString &ae,  QString &ac, QString &ai,
        QString &hs, QString &hsd, QString &hp, QString &hpd,
        QString &hb, QString &hbd, QString &hd, QString &hdd)
{
    const bool ldv = true; // the Native renderer uses the LDView-style option names
    if (acm->enable.value())
    {
        ae = QString(ldv ? "-AutomateEdgeColor=1" : "-laA");
        if (acm->contrast.value() != EDGE_COLOR_CONTRAST_DEFAULT)
            ac = QString(ldv ? "-PartEdgeContrast=%1" : "-laC%1").arg(acm->contrast.value());
        if (acm->saturation.value() != LIGHT_DARK_INDEX_DEFAULT)
            ai = QString(ldv ? "-PartColorValueLDIndex=%1" : "-laI%1").arg(acm->saturation.value());
    }
    if (ssm->value())
    {
        ss = QString(ldv ? "-StudStyle=%1" : "-fss%1").arg(ssm->value());
        if (ssm->value() < 5)
            return;
        if (hccm->lightDarkIndex.value() != LIGHT_DARK_INDEX_DEFAULT)
            ac = QString(ldv ? "-PartColorValueLDIndex=%1" : "-laI%1").arg(hccm->lightDarkIndex.value());
        if (hccm->studCylinderColor.value() != hccm->studCylinderColor.getRGBAFromString(HIGH_CONTRAST_STUD_CYLINDER_DEFAULT))
            hs = QString(ldv ? "-StudCylinderColor=%1" : "-lhS%1")
                    .arg(hccm->studCylinderColor.validStringValue(HIGH_CONTRAST_STUD_CYLINDER_DEFAULT));
        if (!hccm->studCylinderColorEnabled.value())
            hsd = QString(ldv ? "-StudCylinderColorEnabled=0" : "-lhSd");
        if (hccm->partEdgeColor.value() != hccm->partEdgeColor.getRGBAFromString(HIGH_CONTRAST_PART_EDGE_DEFAULT))
            hp = QString(ldv ? "-PartEdgeColor=%1" : "-lhP%1")
                        .arg(hccm->partEdgeColor.validStringValue(HIGH_CONTRAST_PART_EDGE_DEFAULT));
        if (!hccm->partEdgeColorEnabled.value())
            hpd = QString(ldv ? "-PartEdgeColorEnabled=0" : "-lhPd");
        if (hccm->blackEdgeColor.value() != hccm->blackEdgeColor.getRGBAFromString(HIGH_CONTRAST_BLACK_EDGE_DEFAULT))
            hb = QString(ldv ? "-BlackEdgeColor=%1" : "-lhB%1")
                        .arg(hccm->blackEdgeColor.validStringValue(HIGH_CONTRAST_BLACK_EDGE_DEFAULT));
        if (!hccm->blackEdgeColorEnabled.value())
            hbd = QString(ldv ? "-BlackEdgeColorEnabled=0" : "-lhBd");
        if (hccm->darkEdgeColor.value() != hccm->darkEdgeColor.getRGBAFromString(HIGH_CONTRAST_DARK_EDGE_DEFAULT))
            hd = QString(ldv ? "-DarkEdgeColor=%1" : "-lhD%1")
                        .arg(hccm->darkEdgeColor.validStringValue(HIGH_CONTRAST_DARK_EDGE_DEFAULT));
        if (!hccm->darkEdgeColorEnabled.value())
            hdd = QString(ldv ? "-DarkEdgeColorEnabled=0" : "-lhDd");
    }
}

QStringList Render::splitParms(const QString &parms)
{
    QStringList values;
    if (parms.isEmpty())
        return values;
    static QRegularExpression rx;
    rx.setPattern("\"|'");
    bool quoted = QString(parms.at(0)).contains(rx);      // true if the first character is " or '
    if (!quoted)
        return parms.split(' ');                               // if not quoted split on space
    bool inside = true;
    QStringList list = parms.split(rx, SkipEmptyParts);   // Split by " or '
    if (list.size() == 1) {
        values << list.first();
    } else {
        for (QString &item : list) {
            if (inside) {                                       // If 's' is inside quotes ...
                values.append(item);                            // ... get the whole string
            } else {                                            // If 's' is outside quotes ...
                values.append(item.split(' ', SkipEmptyParts)); // ... get the split string
            }
            inside = !inside;
        }
    }
    return values;
}

/***************************************************************************
 *
 * The math for zoom factor.  1.0 is true size.
 *
 * 1 LDU is 1/64 of an inch
 *
 * LDGLite produces 72 DPI
 *
 * Camera default FoV angle is 0.01
 *
 * What distance do we need to put the camera, given a user chosen DPI,
 * to get zoom factor of 1.0?
 *
 **************************************************************************/

/***************************************************************************
 *
 * Native renderer
 *
 **************************************************************************/

float Native::cameraDistance(
    Meta &meta,
    float scale)
{
  return stdCameraDistance(meta,scale);
}

int Native::renderCsi(
  const QString     &addLine,
  const QStringList &csiParts,
  const QStringList &csiKeys,
  const QString     &pngName,
        Meta        &meta,
  int                nType)
{
  QString ldrName     = QDir::currentPath() + "/" + Paths::tmpDir + "/csi.ldr";

  // process native settings

  float camDistance    = meta.LPub.assem.cameraDistance.value();
  float cameraAngleX   = meta.LPub.assem.cameraAngles.value(XX);
  float cameraAngleY   = meta.LPub.assem.cameraAngles.value(YY);
  float modelScale     = meta.LPub.assem.modelScale.value();
  float cameraFoV      = meta.LPub.assem.cameraFoV.value();
  float cameraZNear    = meta.LPub.assem.cameraZNear.value();
  float cameraZFar     = meta.LPub.assem.cameraZFar.value();
  bool  isOrtho        = meta.LPub.assem.isOrtho.value();
  bool  customViewpoint= meta.LPub.assem.cameraAngles.customViewpoint();
  bool  fadeParts      = meta.LPub.assem.fadeSteps.enable.value();
  bool  highlightParts = meta.LPub.assem.highlightStep.enable.value();
  bool  lpubFade       = meta.LPub.assem.fadeSteps.lpubFade.value();
  bool  lpubHighlight  = meta.LPub.assem.highlightStep.lpubHighlight.value();
  QString cameraName   = meta.LPub.assem.cameraName.value();
  Vector3 position     = Vector3(meta.LPub.assem.position.x(),meta.LPub.assem.position.y(),meta.LPub.assem.position.z());
  Vector3 target       = Vector3(meta.LPub.assem.target.x(),meta.LPub.assem.target.y(),meta.LPub.assem.target.z());
  Vector3 upvector     = Vector3(meta.LPub.assem.upvector.x(),meta.LPub.assem.upvector.y(),meta.LPub.assem.upvector.z());
  StudStyleMeta* ssm   = meta.LPub.studStyle.value() ? &meta.LPub.studStyle : &meta.LPub.assem.studStyle;
  AutoEdgeColorMeta* aecm = meta.LPub.autoEdgeColor.enable.value() ? &meta.LPub.autoEdgeColor : &meta.LPub.assem.autoEdgeColor;
  HighContrastColorMeta* hccm = meta.LPub.studStyle.value() ? &meta.LPub.highContrast : &meta.LPub.assem.highContrast;
  CameraViews::CameraView cameraView = meta.LPub.assem.cameraAngles.cameraView();
  if (nType == NTypeCalledOut) {
    camDistance        = meta.LPub.callout.csi.cameraDistance.value();
    cameraAngleX       = meta.LPub.callout.csi.cameraAngles.value(XX);
    cameraAngleY       = meta.LPub.callout.csi.cameraAngles.value(YY);
    cameraView         = meta.LPub.callout.csi.cameraAngles.cameraView();
    customViewpoint    = meta.LPub.callout.csi.cameraAngles.customViewpoint();
    modelScale         = meta.LPub.callout.csi.modelScale.value();
    cameraFoV          = meta.LPub.callout.csi.cameraFoV.value();
    cameraZNear        = meta.LPub.callout.csi.cameraZNear.value();
    cameraZFar         = meta.LPub.callout.csi.cameraZFar.value();
    isOrtho            = meta.LPub.callout.csi.isOrtho.value();
    fadeParts          = meta.LPub.callout.csi.fadeSteps.enable.value();
    highlightParts     = meta.LPub.callout.csi.highlightStep.enable.value();
    lpubFade           = meta.LPub.callout.csi.fadeSteps.lpubFade.value();
    lpubHighlight      = meta.LPub.callout.csi.highlightStep.lpubHighlight.value();
    cameraName         = meta.LPub.callout.csi.cameraName.value();
    position           = Vector3(meta.LPub.callout.csi.position.x(),meta.LPub.callout.csi.position.y(),meta.LPub.callout.csi.position.z());
    target             = Vector3(meta.LPub.callout.csi.target.x(),meta.LPub.callout.csi.target.y(),meta.LPub.callout.csi.target.z());
    upvector           = Vector3(meta.LPub.callout.csi.upvector.x(),meta.LPub.callout.csi.upvector.y(),meta.LPub.callout.csi.upvector.z());
    ssm                = meta.LPub.studStyle.value() ? &meta.LPub.studStyle : &meta.LPub.callout.csi.studStyle;
    aecm               = meta.LPub.autoEdgeColor.enable.value() ? &meta.LPub.autoEdgeColor : &meta.LPub.callout.csi.autoEdgeColor;
    hccm               = meta.LPub.studStyle.value() ? &meta.LPub.highContrast : &meta.LPub.callout.csi.highContrast;
  } else if (nType == NTypeMultiStep) {
    camDistance        = meta.LPub.multiStep.csi.cameraDistance.value();
    cameraAngleX       = meta.LPub.multiStep.csi.cameraAngles.value(XX);
    cameraAngleY       = meta.LPub.multiStep.csi.cameraAngles.value(YY);
    cameraView         = meta.LPub.multiStep.csi.cameraAngles.cameraView();
    customViewpoint    = meta.LPub.multiStep.csi.cameraAngles.customViewpoint();
    modelScale         = meta.LPub.multiStep.csi.modelScale.value();
    cameraFoV          = meta.LPub.multiStep.csi.cameraFoV.value();
    cameraZNear        = meta.LPub.multiStep.csi.cameraZNear.value();
    cameraZFar         = meta.LPub.multiStep.csi.cameraZFar.value();
    isOrtho            = meta.LPub.multiStep.csi.isOrtho.value();
    fadeParts          = meta.LPub.multiStep.csi.fadeSteps.enable.value();
    highlightParts     = meta.LPub.multiStep.csi.highlightStep.enable.value();
    lpubFade           = meta.LPub.multiStep.csi.fadeSteps.lpubFade.value();
    lpubHighlight      = meta.LPub.multiStep.csi.highlightStep.lpubHighlight.value();
    cameraName         = meta.LPub.multiStep.csi.cameraName.value();
    position           = Vector3(meta.LPub.multiStep.csi.position.x(),meta.LPub.multiStep.csi.position.y(),meta.LPub.multiStep.csi.position.z());
    target             = Vector3(meta.LPub.multiStep.csi.target.x(),meta.LPub.multiStep.csi.target.y(),meta.LPub.multiStep.csi.target.z());
    upvector           = Vector3(meta.LPub.multiStep.csi.upvector.x(),meta.LPub.multiStep.csi.upvector.y(),meta.LPub.multiStep.csi.upvector.z());
    ssm                = meta.LPub.studStyle.value() ? &meta.LPub.studStyle : &meta.LPub.multiStep.csi.studStyle;
    aecm               = meta.LPub.autoEdgeColor.enable.value() ? &meta.LPub.autoEdgeColor : &meta.LPub.multiStep.csi.autoEdgeColor;
    hccm               = meta.LPub.studStyle.value() ? &meta.LPub.highContrast : &meta.LPub.multiStep.csi.highContrast;
  }

  // Camera Angles always passed to Native renderer except if ABS rotstep
  bool noCA            = !customViewpoint && meta.rotStep.value().type.toUpper() == QLatin1String("ABS");
  bool pp              = Preferences::perspectiveProjection;
  bool useImageSize    = meta.LPub.assem.imageSize.value(XX) > 0;

  // Renderer options
  NativeOptions *Options = lpub->currentStep->viewerOptions;
  const QString viewerStepKey = lpub->currentStep->viewerStepKey;
  if (Options) {
    Options->ViewerStepKey     = viewerStepKey;
    Options->CameraDistance    = camDistance > 0 ? camDistance : cameraDistance(meta,modelScale);
    Options->CameraName        = cameraName;
    Options->FoV               = cameraFoV;
	Options->HighlightNewParts = false; // Gui::suppressColourMeta();
    Options->ImageHeight       = useImageSize ? int(meta.LPub.assem.imageSize.value(YY)) : LPub::pageSize(meta.LPub.page, YY);
    Options->ImageType         = Options::CSI;
    Options->ImageWidth        = useImageSize ? int(meta.LPub.assem.imageSize.value(XX)) : LPub::pageSize(meta.LPub.page, XX);
    Options->InputFileName     = ldrName;
    Options->IsOrtho           = isOrtho;
    Options->Viewpoint         = static_cast<int>(cameraView);
    Options->CustomViewpoint   = customViewpoint;
    Options->Latitude          = noCA ? 0.0f : cameraAngleX;
    Options->LineWidth         = lcGetPreferences().mLineWidth;
    Options->Longitude         = noCA ? 0.0f : cameraAngleY;
    Options->ModelScale        = modelScale;
    Options->OutputFileName    = pngName;
    Options->PageHeight        = LPub::pageSize(meta.LPub.page, YY);
    Options->PageWidth         = LPub::pageSize(meta.LPub.page, XX);
    Options->Position          = position;
    Options->Resolution        = resolution();
    Options->Target            = target;
    Options->UpVector          = upvector;
    Options->ZFar              = cameraZFar;
    Options->ZNear             = cameraZNear;
    Options->ZoomExtents       = false;
    Options->FadeParts         = fadeParts || Preferences::enableFadeSteps;
    Options->HighlightParts    = highlightParts || Preferences::enableHighlightStep;
    Options->LPubFadeHighlight = lpubFade || lpubHighlight;
    Options->AutoEdgeColor     = aecm->enable.value();
    Options->EdgeContrast      = aecm->contrast.value();
    Options->EdgeSaturation    = aecm->saturation.value();
    Options->StudStyle         = ssm->value();
    Options->LightDarkIndex    = hccm->lightDarkIndex.value();
    Options->StudCylinderColor = hccm->studCylinderColor.value();
    Options->StudCylinderColorEnabled = hccm->studCylinderColorEnabled.value();
    Options->PartEdgeColor     = hccm->partEdgeColor.value();
    Options->PartEdgeColorEnabled = hccm->partEdgeColorEnabled.value();
    Options->BlackEdgeColor    = hccm->blackEdgeColor.value();
    Options->BlackEdgeColorEnabled = hccm->blackEdgeColorEnabled.value();
    Options->DarkEdgeColor     = hccm->darkEdgeColor.value();
    Options->DarkEdgeColorEnabled = hccm->darkEdgeColorEnabled.value();
    Options->DDF               = meta.LPub.cameraDDF.value();

#ifdef QT_DEBUG_MODE
    emit gui->messageSig(LOG_DEBUG,QObject::tr("Render CSI using viewer step key '%1' for image '%2'.")
                                               .arg(viewerStepKey, QFileInfo(pngName).fileName()));
#endif
  } else {
    emit gui->messageSig(LOG_ERROR,QObject::tr("Failed to retrieve CSI render options %1 for image '%2'.")
                                               .arg(viewerStepKey.isEmpty()
                                                   ? QObject::tr("and viewer step key")
                                                   : QObject::tr("using viewer step key '%1'").arg(viewerStepKey),
                                                    QFileInfo(pngName).fileName()));
    return -1;
  }

  // Update render image
  emit gui->messageSig(LOG_INFO_STATUS, QObject::tr("Executing Native %1 CSI image render - please wait...")
                                                    .arg(pp ? "Perspective" : "Orthographic"));

  if (Gui::exportingObjects()) {
      if (csiKeys.size()) {
          emit gui->messageSig(LOG_INFO_STATUS, QObject::tr("Rendering CSI Objects..."));
          QString baseName = csiKeys.first();
          QString outPath  = Gui::m_saveDirectoryName;

          switch (Options->ExportMode) {
          case EXPORT_3DS_MAX:
              Options->ExportMode = int(EXPORT_3DS_MAX);
              Options->ExportFileName = QDir::toNativeSeparators(outPath+"/"+baseName+".3ds");
              break;
          case EXPORT_POVRAY:
              Options->ExportMode = int(EXPORT_POVRAY);
              Options->ExportFileName = QDir::toNativeSeparators(outPath+"/"+baseName+".pov");
              break;
          case EXPORT_COLLADA:
              Options->ExportMode = int(EXPORT_COLLADA);
              Options->ExportFileName = QDir::toNativeSeparators(outPath+"/"+baseName+".dae");
              break;
          case EXPORT_WAVEFRONT:
              Options->ExportMode = int(EXPORT_WAVEFRONT);
              Options->ExportFileName = QDir::toNativeSeparators(outPath+"/"+baseName+".obj");
              break;
          default:
              emit gui->messageSig(LOG_ERROR,QObject::tr("Invalid CSI Object export option."));
              return -1;
          }
      } else {
          Options->ExportMode = EXPORT_NONE;
      }
  }

  if (!RenderNativeImage(Options)) {
      return -1;
  }

  return 0;
}

int Native::renderPli(
  const QStringList &ldrNames,
  const QString     &pngName,
  Meta              &meta,
  int               pliType,
  int               keySub)
{
  // Select meta type
  PliMeta &metaType = pliType == SUBMODEL ? static_cast<PliMeta&>(meta.LPub.subModel) :
                      pliType == BOM ? meta.LPub.bom : meta.LPub.pli;

  // Populate render attributes
  float camDistance    = metaType.cameraDistance.value();
  float modelScale     = metaType.modelScale.value();
  float cameraAngleX   = metaType.cameraAngles.value(XX);
  float cameraAngleY   = metaType.cameraAngles.value(YY);
  float cameraFoV      = metaType.cameraFoV.value();
  float cameraZNear    = metaType.cameraZNear.value();
  float cameraZFar     = metaType.cameraZFar.value();
  bool  isOrtho        = metaType.isOrtho.value();
  bool  customViewpoint= metaType.cameraAngles.customViewpoint();
  QString cameraName   = metaType.cameraName.value();
  Vector3 position     = Vector3(metaType.position.x(),metaType.position.y(),metaType.position.z());
  Vector3 target       = Vector3(metaType.target.x(),metaType.target.y(),metaType.target.z());
  Vector3 upvector     = Vector3(metaType.upvector.x(),metaType.upvector.y(),metaType.upvector.z());
  StudStyleMeta* ssm = meta.LPub.studStyle.value() ? &meta.LPub.studStyle : &metaType.studStyle;
  AutoEdgeColorMeta* aecm = meta.LPub.autoEdgeColor.enable.value() ? &meta.LPub.autoEdgeColor : &metaType.autoEdgeColor;
  HighContrastColorMeta* hccm = meta.LPub.studStyle.value() ? &meta.LPub.highContrast : &metaType.highContrast;
  CameraViews::CameraView cameraView = metaType.cameraAngles.cameraView();
  QString nameKey;

  bool useImageSize    = metaType.imageSize.value(XX) > 0;

  // Camera Angles always passed to Native renderer except if ABS rotstep
  bool noCA            = !customViewpoint && metaType.rotStep.value().type.toUpper() == QLatin1String("ABS");
  bool pp              = Preferences::perspectiveProjection;
  QString cleanPngName = pngName;
  QStringList attributes;

  if (keySub || pliType == BOM) {
      cleanPngName.replace(";", "_");
      attributes = getImageAttributes(pngName);
      if (attributes.size() >= nColorCode)
          nameKey = QString("%1_%2").arg(attributes.at(nType), attributes.at(nColorCode));
  }

  // Process substitute part attributes
  if (keySub) {
    bool hr;
    if ((hr = attributes.size() == nHasRotstep) || attributes.size() == nHasTargetAndRotstep)
      noCA = attributes.at(hr ? nRotTrans : nRot_Trans).toUpper() == QLatin1String("ABS");
    if (attributes.size() >= nHasTarget)
      target = Vector3(attributes.at(nTargetX).toFloat(),attributes.at(nTargetY).toFloat(),attributes.at(nTargetZ).toFloat());
    if (keySub > PliBeginSub2Rc) {
      modelScale   = attributes.at(nModelScale).toFloat();
      cameraFoV    = attributes.at(nCameraFoV).toFloat();
      cameraAngleX = attributes.at(nCameraAngleXX).toFloat();
      cameraAngleY = attributes.at(nCameraAngleYY).toFloat();
    }
  }

  // Update renderer options
  NativeOptions *Options = nullptr;
  QString viewerStepKey;
  switch(pliType) {
  case SUBMODEL:
      Options  = lpub->currentStep->subModel.viewerOptions;
      viewerStepKey = lpub->currentStep->subModel.viewerSubmodelKey;
      break;
  case PART:
      Options  = lpub->currentStep->pli.viewerOptions;
      viewerStepKey = lpub->currentStep->pli.viewerPliPartKey;
      break;
  case BOM:
      if (!nameKey.isEmpty()) {
        Options = lpub->page.pli.viewerOptsList[nameKey]; 
        viewerStepKey = QString("%1;%2;0").arg(attributes.at(nType), attributes.at(nColorCode));
      }
      break;
  }

  if (Options) {
    Options->ViewerStepKey  = viewerStepKey;
    Options->CameraDistance = camDistance > 0 ? camDistance : cameraDistance(meta,modelScale);
    Options->CameraName     = cameraName;
    Options->FoV            = cameraFoV;
    Options->ImageHeight    = useImageSize ? int(metaType.imageSize.value(YY)) : LPub::pageSize(meta.LPub.page, YY);
    Options->ImageType      = pliType == SUBMODEL ? Options::SMI : Options::PLI;
    Options->ImageWidth     = useImageSize ? int(metaType.imageSize.value(XX)) : LPub::pageSize(meta.LPub.page, XX);
    Options->InputFileName  = ldrNames.first();
    Options->IsOrtho        = isOrtho;
    Options->Viewpoint      = static_cast<int>(cameraView);
    Options->CustomViewpoint= customViewpoint;
    Options->Latitude       = noCA ? 0.0f : cameraAngleX;
    Options->Longitude      = noCA ? 0.0f : cameraAngleY;
    Options->LineWidth      = lcGetPreferences().mLineWidth;
    Options->ModelScale     = modelScale;
    Options->OutputFileName = cleanPngName;
    Options->PageHeight     = LPub::pageSize(meta.LPub.page, YY);
    Options->PageWidth      = LPub::pageSize(meta.LPub.page, XX);
    Options->Position       = position;
    Options->Resolution     = resolution();
    Options->Target         = target;
    Options->UpVector       = upvector;
    Options->ZFar           = cameraZFar;
    Options->ZNear          = cameraZNear;
    Options->ZoomExtents    = false;
    Options->AutoEdgeColor  = aecm->enable.value();
    Options->EdgeContrast   = aecm->contrast.value();
    Options->EdgeSaturation = aecm->saturation.value();
    Options->StudStyle      = ssm->value();
    Options->LightDarkIndex = hccm->lightDarkIndex.value();
    Options->StudCylinderColor = hccm->studCylinderColor.value();
    Options->StudCylinderColorEnabled = hccm->studCylinderColorEnabled.value();
    Options->PartEdgeColor  = hccm->partEdgeColor.value();
    Options->PartEdgeColorEnabled = hccm->partEdgeColorEnabled.value();
    Options->BlackEdgeColor = hccm->blackEdgeColor.value();
    Options->BlackEdgeColorEnabled = hccm->blackEdgeColorEnabled.value();
    Options->DarkEdgeColor  = hccm->darkEdgeColor.value();
    Options->DarkEdgeColorEnabled = hccm->darkEdgeColorEnabled.value();
    Options->DDF            = meta.LPub.cameraDDF.value();

#ifdef QT_DEBUG_MODE
    emit gui->messageSig(LOG_DEBUG,QObject::tr("Render %1 using viewer step key '%2' for image '%3'.")
                                               .arg(pliType == SUBMODEL ? "SMI" : pliType == BOM ? "BOM" : "PLI",
                                                    viewerStepKey,
                                                    QFileInfo(cleanPngName).fileName()));
#endif
  } else {
    emit gui->messageSig(LOG_ERROR,QObject::tr("Failed to retrieve %1 render options %2 for image '%3'.")
                                               .arg(pliType == SUBMODEL ? "SMI" : pliType == BOM ? "BOM" : "PLI",
                                                    viewerStepKey.isEmpty()
                                                        ? QObject::tr("and viewer step key")
                                                        : QObject::tr("using viewer step key '%1'").arg(viewerStepKey),
                                                    QFileInfo(cleanPngName).fileName()));
    return -1;
  }

  // Render image
  emit gui->messageSig(LOG_INFO_STATUS, QObject::tr("Executing Native %1 %2 image render - please wait...")
                                                    .arg(pp ? "Perspective" : "Orthographic")
                                                    .arg(pliType == SUBMODEL ? "SMI" : pliType == BOM ? "BOM" : "PLI"));

  if (!RenderNativeImage(Options)) {
      return -1;
  }

  return 0;
}

float Render::ViewerCameraDistance(
  Meta &meta,
  float scale)
{
    return stdCameraDistance(meta,scale);
}

/* The rectangles around the pieces that are placed in this step, in pixels of the image that
   the view has just drawn. A piece that a build modification moved counts where it ends up. */

static QList<QRectF> placedPiecesRects(const NativeOptions *O, const lcModel *Model, const lcView *View)
{
    // same conversion as in lcModel::LoadLDraw
    auto LineMatrix = [](const QVector<float> &V)
    {
        return lcMatrix44LDrawToLeoCAD(lcMatrix44(lcVector4(V[3], V[6], V[9],  0.0f), lcVector4(V[4], V[7], V[10], 0.0f),
                                                  lcVector4(V[5], V[8], V[11], 0.0f), lcVector4(V[0], V[1], V[2],  1.0f)));
    };

    QList<QRectF> Rects;
    for (const PlacedPiece &Placed : O->PlacedPieces)
    {
        for (const std::unique_ptr<lcPiece> &Piece : Model->GetPieces())
        {
            if (Piece->GetLineTypeIndex() != Placed.index)
                continue;

            // Not the line we expect: the step was merged into one file. A name may have a fade or highlight suffix.
            if (!Piece->GetID().startsWith(QFileInfo(Placed.name).completeBaseName(), Qt::CaseInsensitive))
                break;

            lcMatrix44 World = Piece->mModelWorld;
            if (Placed.drawnAt.size() == 12 && Placed.placedAt.size() == 12)
                World = lcMul(lcMul(LineMatrix(Placed.placedAt), lcMatrix44Inverse(LineMatrix(Placed.drawnAt))), World);

            std::vector<lcVector3> Points;
            Piece->mPieceInfo->AddSubModelBoundingBoxPoints(World, Points);
            QPolygonF Pixels;
            for (const lcVector3 &Point : Points)
                Pixels << View->ProjectPointToImage(Point);
            if (O->PlacedTogether && !Rects.isEmpty())
                Rects.first() |= Pixels.boundingRect();
            else
                Rects << Pixels.boundingRect();
            break;
        }
    }
    return Rects;
}

bool Render::RenderNativeView(const NativeOptions *O, bool RenderImage/*false*/)
{
    lcModel* ActiveModel = lcGetActiveProject()->GetMainModel();

    if (!ActiveModel)
    {
        emit gui->messageSig(LOG_ERROR,QObject::tr("Failed to retrieve active model."));
        return false;
    }

    lcView* ActiveView = nullptr;

    if (!RenderImage)
    {
        ActiveView = gui->GetActiveView();
        if (!ActiveView)
        {
            emit gui->messageSig(LOG_ERROR,QObject::tr("Failed to set active view."));
            return false;
        }
        gui->enableApplyLightAction();
        gui->GetPartSelectionWidget()->SetDefaultPart();
    }

    lcGetActiveProject()->SetRenderAttributes(
                getDistanceRendererIndex(),
                O->ImageType,
                O->ImageWidth,
                O->ImageHeight,
                O->PageWidth,
                O->PageHeight,
                O->ImageFileName,
                O->Resolution);

    lcPreferences& Preferences = lcGetPreferences();

    lcCamera* Camera      = nullptr;

    lcStep Step           = 1;
    lcViewpoint Viewpoint = lcViewpoint::Count;
    int ViewPointCompare  = static_cast<int>(Viewpoint);
    bool HasCameraView    = O->Viewpoint < ViewPointCompare;

    bool ZoomExtents      = O->ZoomExtents;
    bool DefaultCamera    = O->CameraName.isEmpty();
    bool IsOrtho          = DefaultCamera ? Preferences.mNativeProjection : O->IsOrtho;
    bool UsingViewpoint   = Preferences.mNativeViewpoint < ViewPointCompare || HasCameraView;
    bool UsingTransform   = O->Position.isPopulated() && O->UpVector.isPopulated();
    bool UsingTarget      = O->Target.isPopulated();
    bool IsNativeRenderer = Preferences::preferredRenderer == RENDERER_NATIVE;
    const float DefaultFoV = CAMERA_FOV_DEFAULT;
    float SavedDDF        = 0;
    float CameraFoV       = 0, CameraZFar = 0, CameraZNear = 0;

    if (IsNativeRenderer && notEqual(lcGetProfileFloat(LC_PROFILE_DEFAULT_DISTANCE_FACTOR),O->DDF,1))
    {
        SavedDDF = Preferences.mDDF;
        gApplication->mPreferences.mDDF = O->DDF;
    }

    if (DefaultCamera && ActiveView/*!RenderImage*/)
     {
         Camera = ActiveView->GetCamera();

         if (notEqual(Preferences.mCNear,O->ZNear,1))
             Camera->m_zNear = O->ZNear;

         if (notEqual(Preferences.mCFar,O->ZFar,1))
             Camera->m_zNear = O->ZFar;
     }
     else // Custom Camera or RenderImage
     {
         Camera = new lcCamera(false);

         if (notEqual(Camera->m_zNear, O->ZNear,1))
             Camera->m_zNear = O->ZNear;

         if (notEqual(Camera->m_zFar, O->ZFar,1))
             Camera->m_zFar = O->ZFar;
     }

    if (!UsingViewpoint || notEqual(Preferences.mCFoV,O->FoV))
    {
        if (IsNativeRenderer)
            Camera->m_fovy = O->FoV;
        else
            Camera->m_fovy = O->FoV + Camera->m_fovy - DefaultFoV;
    }

    if (UsingViewpoint)
    { // Using ViewPoints (Front, Back, Top, Bottom, Left, Right, Home, LatLon)

        if (HasCameraView)
            Viewpoint = static_cast<lcViewpoint>(O->Viewpoint);
        else
            Viewpoint = static_cast<lcViewpoint>(Preferences.mNativeViewpoint);

        bool ViewpointLatLon = Viewpoint == lcViewpoint::LatLon;

        ViewpointLatLon |= Viewpoint == lcViewpoint::Home && O->CustomViewpoint;

        if (!RenderImage)
        {
            if (ViewpointLatLon)
                ActiveView->SetViewpointLatLon(O->Latitude, O->Longitude, O->CameraDistance);
            else
                ActiveView->SetViewpoint(Viewpoint);
        }
        else
        {
            if (ViewpointLatLon)
                Camera->SetAngles(O->Latitude, O->Longitude, O->CameraDistance);
            else
                Camera->SetViewpoint(Viewpoint);
        }
    } // Using ViewPoints
    else
    { // Using Projection (Angles + Distance + Perspective|Orthographic)

        // Not sure why/if we need this adjustment?
        if (RenderImage)
            Camera->m_fovy += Preferences::nativeImageCameraFoVAdjust; // 15

        // Camera Target, Position and UpVector: Switch Y and Z axis with -Y(LC -Z) in the up direction (Reset)
        if (UsingTarget)
            Camera->SetTargetPosition(lcVector3LDrawToLeoCAD(lcVector3(O->Target.x, O->Target.y, O->Target.z)),Step,false);

        if (UsingTransform) {
            Camera->SetPosition(lcVector3LDrawToLeoCAD(lcVector3(O->Position.x, O->Position.y, O->Position.z)),Step,false);
            Camera->SetUpVector(lcVector3LDrawToLeoCAD(lcVector3(O->UpVector.x, O->UpVector.y, O->UpVector.z)),Step,false);

            Camera->UpdatePosition(Step);
        }
        else
        {
            Camera->SetAngles(O->Latitude, O->Longitude, O->CameraDistance);
        }

        if (!RenderImage)
        {
            if (!ZoomExtents)
            {
                int PreferedZoomExtents = Preferences.mZoomExtents;
                if (PreferedZoomExtents)
                    ZoomExtents = (PreferedZoomExtents == 1/*On Ortho*/ && IsOrtho) ||
                                   PreferedZoomExtents == 2/*Always*/;
            }

            if (ZoomExtents)
                ActiveView->ZoomExtents();

            ActiveView->SetProjection(IsOrtho);
        }
    } // Projection

    if (!DefaultCamera)
    {
        for (size_t CameraIndex = 0; CameraIndex < ActiveModel->GetCameras().size(); )
        {
            QString const Name = ActiveModel->GetCameras()[CameraIndex]->GetName();
            if (Name == O->CameraName)
            {
                ActiveModel->RemoveCameraIndex(CameraIndex);
                QStringList const keys = O->ViewerStepKey.split(";");
                emit gui->messageSig(LOG_NOTICE, QObject::tr("Existing camera %1%2 was removed.")
                                     .arg(O->CameraName, keys.size() > 2 ? QObject::tr(" in step %1").arg(keys.at(2)) : ""));
                break;
            }
            else
                CameraIndex++;
        }

        Camera->SetName(O->CameraName);

        CameraFoV = Camera->m_fovy;
        CameraZFar = Camera->m_zFar;
        CameraZNear = Camera->m_zNear;

        ActiveModel->AddCamera(Camera);

        Camera = nullptr;

        if (!RenderImage)
            ActiveView->SetCamera(O->CameraName);

    } // Custom Camera

    bool rc = true;

    bool UseImageSize = false;
    int  ImageWidth   = 0;
    int  ImageHeight  = 0;
    QString ImageType = O->ImageType == Options::CSI ? "CSI" :
                        O->ImageType == Options::PLI ? "PLI" :
                        O->ImageType == Options::SMI ? "SMI" : "MON";

    // Generate Image
    if (RenderImage)
    {
        ZoomExtents  = false;
        UseImageSize = O->ImageWidth != O->PageWidth || O->ImageHeight != O->PageHeight;
        ImageWidth   = int(O->PageWidth);
        ImageHeight  = int(UseImageSize ? O->PageHeight / 2 : O->PageHeight);

        const lcStep CurrentStep = ActiveModel->GetCurrentStep();
        const lcStep ImageStep   = ActiveModel->GetLastStep();

        std::unique_ptr<lcView> ImageView = std::unique_ptr<lcView>(new lcView(lcViewType::View, ActiveModel));

        if (DefaultCamera)
            ImageView->SetCamera(Camera, true);
        else
            ImageView->SetCamera(O->CameraName);
        ImageView->SetProjection(IsOrtho);
        ImageView->SetOffscreenContext();
        ImageView->MakeCurrent();

        if ((rc = ImageView->BeginRenderToImage(ImageWidth, ImageHeight)))
        {
            struct NativeImage
            {
                QImage RenderedImage;
                QRect Bounds;
            };
            NativeImage Image;

            ActiveModel->SetTemporaryStep(ImageStep);

            ImageView->OnDraw();

            Image.RenderedImage = ImageView->GetRenderImage();

            QList<QRectF> PlacedRects = placedPiecesRects(O, ActiveModel, ImageView.get());

            ImageView->EndRenderToImage();

            ActiveModel->SetTemporaryStep(CurrentStep);

            if (!ActiveModel->IsActive())
                ActiveModel->CalculateStep(LC_STEP_MAX);

            auto CalculateImageBounds = [&O, &UseImageSize](NativeImage& Image)
            {
                QImage& RenderedImage = Image.RenderedImage;
                int Width  = RenderedImage.width();
                int Height = RenderedImage.height();

                if (UseImageSize)
                {
                    int AdjX = (Width - O->ImageWidth) / 2;
                    int AdjY = (Height - O->ImageHeight) / 2;
                    Image.Bounds = QRect(QPoint(AdjX, AdjY), QPoint(QPoint(Width, Height) - QPoint(AdjX, AdjY)));
                }
                else
                {
                    int MinX = Width;
                    int MinY = Height;
                    int MaxX = 0;
                    int MaxY = 0;

                    for (int x = 0; x < Width; x++)
                    {
                        for (int y = 0; y < Height; y++)
                        {
                            if (qAlpha(RenderedImage.pixel(x, y)))
                            {
                                MinX = qMin(x, MinX);
                                MinY = qMin(y, MinY);
                                MaxX = qMax(x, MaxX);
                                MaxY = qMax(y, MaxY);
                            }
                        }
                    }

                    Image.Bounds = QRect(QPoint(MinX, MinY), QPoint(MaxX, MaxY));
                }
            };

            CalculateImageBounds(Image);

            QImageWriter Writer(O->OutputFileName);

            if (Writer.format().isEmpty())
                Writer.setFormat("PNG");

            QImage ClippedImage = Image.RenderedImage.copy(Image.Bounds);
            if (O->ImageType == Options::CSI)
            {
                for (QRectF &Rect : PlacedRects)
                    Rect.translate(-Image.Bounds.topLeft());
                AssemBurst::setPlaces(ClippedImage, PlacedRects);
            }

            if (!Writer.write(ClippedImage))
            {
                QString const message = QObject::tr("Could not write to Native %1 %2 file:<br>[%3].<br>Reason: %4.")
                                            .arg(ImageType,
                                                 (O->ExportMode == EXPORT_PDF ||
                                                  O->ExportMode == EXPORT_PNG ||
                                                  O->ExportMode == EXPORT_JPG ||
                                                  O->ExportMode == EXPORT_BMP)
                                                     ? QObject::tr("image")
                                                     : QObject::tr("%1 object")
                                                         .arg(nativeExportNames[O->ExportMode]),
                                                  O->OutputFileName,
                                                  Writer.errorString());
                emit gui->messageSig(LOG_ERROR,message);
                return false;
            }
            else
            {
                emit gui->messageSig(LOG_INFO,QObject::tr("Native %1 image file rendered '%2'")
                                     .arg(ImageType, O->OutputFileName));
            }

            lcGetActiveProject()->SetImageSize(Image.Bounds.width(), Image.Bounds.height());

        }
        else
        {
            emit gui->messageSig(LOG_ERROR,QObject::tr("Begin Native %1 image render returned code %2 - "
                                                       "Unable to bind render framebuffer.").arg(ImageType).arg(rc));
            return false;
        }

        // Only object exports (3DS, Collada, Wavefront, POV...) need a native export here.
        // Page processing (PAGE_PROCESS = 0, e.g. cycling pages after an edit), printing,
        // image exports and BOM generation do not; treating them as an export made the
        // CSI render fail with 'export is not supported'.
        bool DoNativeExport = O->ExportMode >  EXPORT_BMP &&
                              O->ExportMode != GENERATE_BOM;
        if (DoNativeExport)
        {
            if (!NativeExport(O))
            {
                emit gui->messageSig(LOG_ERROR,QObject::tr("%1 Objects render failed.").arg(ImageType));
                return false;
            }
        }
    }

    if (Preferences::debugLogging)
    {
        const QString studStyleNames[] =
        {
            QLatin1String("0 Plain"),
            QLatin1String("1 Thin Line Logo"),
            QLatin1String("2 Outline Logo"),
            QLatin1String("3 Sharp Top Logo"),
            QLatin1String("4 Rounded Top Logo"),
            QLatin1String("5 Flattened Logo"),
            QLatin1String("6 High Contrast"),
            QLatin1String("7 High Contrast with Logo")
        };
        lcPreferences& Preferences = lcGetPreferences();
        QStringList arguments;
        if (RenderImage)
        {
            arguments << (O->InputFileName.isEmpty()   ? QString() : QString("InputFileName: %1,").arg(O->InputFileName));
            arguments << (O->OutputFileName.isEmpty()  ? QString() : QString("OutputFileName: %1,").arg(O->OutputFileName));
            arguments << (O->ExportFileName.isEmpty()  ? QString() : QString("ExportFileName: %1,").arg(O->ExportFileName));
            arguments << (O->ImageFileName.isEmpty()   ? QString() : QString("ImageFileName: %1,").arg(O->ImageFileName));
            arguments << (O->IniFlag == -1             ? QString() : QString("IniFlag: %1,").arg(O->IniFlag));
            arguments << (O->ExportMode == EXPORT_NONE ? QString() : QString("ExportMode: %1,").arg(nativeExportNames[O->ExportMode]));
            arguments << (O->ExportArgs.size() == 0    ? QString() : QString("ExportArgs: %1,").arg(O->ExportArgs.join(" ")));
            arguments << QString("TransBackground: %1,").arg(O->TransBackground ? "True" : "False");
            arguments << QString("HighlightNewParts: %1,").arg(O->HighlightNewParts ? "True" : "False");
            arguments << QString("UseImageSize: %1,").arg(UseImageSize ? "True" : "False");
        }
        else
        {
            arguments << QString("ViewerStepKey: %1,").arg(O->ViewerStepKey);
            if (O->RotStep.isPopulated())
                arguments << QString("RotStep: X(%1) Y(%2) Z(%3) %4,").arg(double(O->RotStep.x)).arg(double(O->RotStep.y)).arg(double(O->RotStep.z)).arg(O->RotStepType);
        }
        arguments << QString("LineWidth: %1,").arg(double(O->LineWidth));
        arguments << QString("Resolution: %1,").arg(double(O->Resolution));
        arguments << QString("ImageWidth: %1,").arg(RenderImage ? ImageWidth : O->ImageWidth);
        arguments << QString("ImageHeight: %1,").arg(RenderImage ? ImageHeight : O->ImageHeight);
        arguments << QString("PageWidth: %1,").arg(O->PageWidth);
        arguments << QString("PageHeight: %1,").arg(O->PageHeight);
        if (RenderImage)
        {
            arguments << QString("PreferencesFoV: %1,").arg(double(Preferences.mCFoV));
            arguments << QString("OptionsFoV: %1,").arg(double(O->FoV));
        }
        arguments << QString("CameraFoVy: %1,").arg(double(DefaultCamera ? Camera->m_fovy : CameraFoV));
        arguments << QString("CameraZNear: %1,").arg(double(DefaultCamera ? Camera->m_zNear : CameraZNear));
        arguments << QString("CameraZFar: %1,").arg(double(DefaultCamera ? Camera->m_zFar : CameraZFar));
        arguments << QString("CameraDDF: %1,").arg(Preferences.mDDF);
        arguments << QString("CameraDistance (Scale: %1): %2,").arg(double(O->ModelScale)).arg(double(O->CameraDistance),0,'f',0);
        arguments << QString("CameraName: %1,").arg(DefaultCamera ? "Default" : O->CameraName);
        arguments << QString("CameraProjection: %1,").arg(IsOrtho ? "Orthographic" : "Perspective");
        arguments << QString("UsingViewpoint: %1,").arg(UsingViewpoint ? "True" : "False");
        if (UsingViewpoint)
        {
            arguments << QString("CameraViewPoint: %1,").arg(CameraViews::cameraViewNames[O->Viewpoint]);
            arguments << QString("CustomViewpoint: %1,").arg(O->CustomViewpoint ? "True" : "False");
        }
        arguments << QString("CameraLatitude: %1,").arg(double(O->Latitude));
        arguments << QString("CameraLongitude: %1,").arg(double(O->Longitude));
        arguments << QString("ZoomExtents: %1,").arg(ZoomExtents ? "True" : "False");
        arguments << QString("CameraTarget: X(%1) Y(%2) Z(%3),").arg(double(O->Target.x)).arg(double(O->Target.y)).arg(double(O->Target.z));
        if (O->Position.isPopulated())
            arguments << QString("CameraPosition: X(%1) Y(%2) Z(%3),").arg(double(O->Position.x)).arg(double(O->Position.y)).arg(double(O->Position.z));
        if (O->UpVector.isPopulated())
            arguments << QString("CameraUpVector: X(%1) Y(%2) Z(%3),").arg(double(O->UpVector.x)).arg(double(O->UpVector.y)).arg(double(O->UpVector.z));
        arguments << QString("LPubFadeHighlight: %1,").arg(O->LPubFadeHighlight ? "True" : "False");
        arguments << QString("FadeParts: %1,").arg(O->FadeParts ? "True" : "False");
        arguments << QString("HighlightParts: %1,").arg(O->HighlightParts ? "True" : "False");
        if (O->AutoEdgeColor || O->AutoEdgeColor != lpub->GetAutomateEdgeColor())
        {
            arguments << QString("AutomateEdgeColor: True,");
            if (O->EdgeContrast != Preferences.mPartEdgeContrast)
                arguments << QString("EdgeContrast: %1,").arg(O->EdgeContrast);
            if (O->EdgeSaturation != Preferences.mPartColorValueLDIndex)
                arguments << QString("Saturation: %1,").arg(O->EdgeSaturation);
        }
        bool IsHighContrastStudStyle = O->StudStyle >= static_cast<int>(lcStudStyle::HighContrast);
        bool StudStyleChanged = (O->StudStyle != lpub->GetStudStyle() ||
                                (IsHighContrastStudStyle && O->StudCylinderColorEnabled != lpub->GetStudCylinderColorEnabled()));
        if (O->StudStyle || StudStyleChanged)
            arguments << QString("StudStyle: %1,").arg(studStyleNames[O->StudStyle]);
        if (IsHighContrastStudStyle)
        {
            if (O->LightDarkIndex != Preferences.mPartColorValueLDIndex)
                arguments << QString("LightDarkIndex: %1,").arg(O->LightDarkIndex);
            if (!O->StudCylinderColorEnabled)
                arguments << QString("StudCylinderColorEnabled: False,");
            if (O->StudCylinderColor != Preferences.mStudCylinderColor)
                arguments << QString("StudCylinderColor: %1,%2,%3,%4,").arg(LC_RGBA_RED(O->StudCylinderColor)).arg(LC_RGBA_GREEN(O->StudCylinderColor)).arg(LC_RGBA_BLUE(O->StudCylinderColor)).arg(LC_RGBA_ALPHA(O->StudCylinderColor));
            if (!O->PartEdgeColorEnabled)
                arguments << QString("PartEdgeColorEnabled: False,");
            if (O->PartEdgeColor != Preferences.mPartEdgeColor)
                arguments << QString("PartEdgeColor: %1,%2,%3,%4,").arg(LC_RGBA_RED(O->PartEdgeColor)).arg(LC_RGBA_GREEN(O->PartEdgeColor)).arg(LC_RGBA_BLUE(O->PartEdgeColor)).arg(LC_RGBA_ALPHA(O->PartEdgeColor));
            if (!O->BlackEdgeColorEnabled)
                arguments << QString("BlackEdgeColorEnabled: False,");
            if (O->BlackEdgeColor != Preferences.mBlackEdgeColor)
                arguments << QString("BlackEdgeColor: %1,%2,%3,%4,").arg(LC_RGBA_RED(O->BlackEdgeColor)).arg(LC_RGBA_GREEN(O->BlackEdgeColor)).arg(LC_RGBA_BLUE(O->BlackEdgeColor)).arg(LC_RGBA_ALPHA(O->BlackEdgeColor));
            if (!O->DarkEdgeColorEnabled)
                arguments << QString("DarkEdgeColorEnabled: False,");
            if (O->DarkEdgeColor != Preferences.mDarkEdgeColor)
                arguments << QString("DarkEdgeColor: %1,%2,%3,%4,").arg(LC_RGBA_RED(O->DarkEdgeColor)).arg(LC_RGBA_GREEN(O->DarkEdgeColor)).arg(LC_RGBA_BLUE(O->DarkEdgeColor)).arg(LC_RGBA_ALPHA(O->DarkEdgeColor));
        }
        removeEmptyStrings(arguments);

        if (arguments.last().endsWith(","))
            arguments.last().chop(1);

        QString message = QObject::tr("%1 %2 Arguments: %3%4")
                                      .arg(RenderImage ? QObject::tr("Native Renderer") : QObject::tr("Visual Editor"),
                                           ImageType,
                                           arguments.join(" "));
#ifdef QT_DEBUG_MODE
      qDebug() << qUtf8Printable(message.arg(QLatin1String(".\r\n")));
#else
      emit gui->messageSig(LOG_INFO, message.arg(QLatin1String("\r\n")));
#endif
    }

    if (SavedDDF > 0)
        Preferences.mDDF = SavedDDF;

    if (!DefaultCamera)
        delete Camera;

    return rc;
}

bool Render::RenderNativeImage(const NativeOptions *Options)
{

    bool IsHighContrastStudStyle = Options->StudStyle >= static_cast<int>(lcStudStyle::HighContrast);
    //bool StudStyleChanged = (Options->StudStyle != lpub->GetStudStyle() ||
    //                        (IsHighContrastStudStyle && Options->StudCylinderColorEnabled != lpub->GetStudCylinderColorEnabled()));
    //if(StudStyleChanged)
    lpub->SetStudStyle(Options, true/*reload*/);

    if(Options->AutoEdgeColor != lpub->GetAutomateEdgeColor()) {
        if (Options->AutoEdgeColor && IsHighContrastStudStyle)
            emit gui->messageSig(LOG_NOTICE,QObject::tr("High contrast stud and edge color settings are ignored when automate edge color is enabled."));
        lpub->SetAutomateEdgeColor(Options);
    }

    bool Loaded = false;

    Loaded = lpub->OpenProject(Options, NATIVE_IMAGE, true/*UseFile*/);
    if (!Loaded) {
        emit gui->messageSig(LOG_ERROR, QObject::tr("Could not open Loader for ViewerStepKey: '%1', FileName: '%2', [Use File]")
                                                    .arg(Options->ViewerStepKey, QFileInfo(Options->InputFileName).fileName()));
    }

    return Loaded;
}

bool Render::LoadViewer(const NativeOptions *Options) {

    if (!lpub->currentStep)
        return false;

    if (!Preferences::modeGUI)
        return true;

    bool Loaded = false;

    bool keyMatch = Options->ViewerStepKey == lpub->viewerStepKey;

    if (!keyMatch) {
        QString const currentStepKey = lpub->currentStep->viewerStepKey;
        emit gui->messageSig(LOG_ERROR, QObject::tr("The specified step key: '%1' does not match the current step key: '%2'")
                                                    .arg(Options->ViewerStepKey, currentStepKey));
        if (Gui::abortProcess())
            return Loaded;
    }

    gui->clearBuildModRange();

    gui->clearVisualEditUndoRedoText();

    bool IsHighContrastStudStyle = Options->StudStyle >= static_cast<int>(lcStudStyle::HighContrast);
    //bool StudStyleChanged = (Options->StudStyle != lpub->GetStudStyle() ||
    //                        (IsHighContrastStudStyle && Options->StudCylinderColorEnabled != lpub->GetStudCylinderColorEnabled()));
    //if(StudStyleChanged)
    lpub->SetStudStyle(Options, true/*reload*/);

    if(Options->AutoEdgeColor != lpub->GetAutomateEdgeColor()) {
        if (Options->AutoEdgeColor && IsHighContrastStudStyle) {
            QString message = QObject::tr("High contrast stud and edge color settings are ignored when automate edge color is enabled.");
            if (Preferences::getShowMessagePreference(Preferences::ParseErrors)) {
                Where file(QFileInfo(lpub->ldrawFile.getViewerStepFilePath(Options->ViewerStepKey)).fileName());
                QString parseMessage = QString("%1<br>(file: %2)").arg(message, file.modelName);
                Preferences::MsgID msgID(Preferences::AnnotationErrors,file.nameToString());
                Preferences::showMessage(msgID, parseMessage, "Model File", QObject::tr("parse model file warning"));
            } else {
                emit gui->messageSig(LOG_NOTICE,message);
            }
        }

        lpub->SetAutomateEdgeColor(Options);
    }
    Loaded = lpub->OpenProject(Options);
    if (!Loaded) {
        emit gui->messageSig(LOG_ERROR, QObject::tr("Could not open Loader for ViewerStepKey: '%1', FileName: '%2', [Use Key]")
                                                    .arg(Options->ViewerStepKey, QFileInfo(Options->InputFileName).fileName()));
    }

    return Loaded;
}

bool Render::NativeExport(const NativeOptions *Options) {

    bool Exported = false;

    const QString mode = nativeExportNames[Options->ExportMode];

    lcHTMLExportOptions HTMLOptions;

    if (Options->ExportMode == EXPORT_HTML_STEPS ||
        Options->ExportMode == EXPORT_WAVEFRONT  ||
        Options->ExportMode == EXPORT_COLLADA    ||
        Options->ExportMode == EXPORT_CSV        ||
        Options->ExportMode == EXPORT_BRICKLINK  ||
        Options->ExportMode == EXPORT_POVRAY     ||
        Options->ExportMode == EXPORT_3DS_MAX) {

        emit gui->messageSig(LOG_INFO_STATUS, QObject::tr("Native %1 Export...").arg(mode));

        if (Options->ExportMode == EXPORT_HTML_STEPS) {

            HTMLOptions = lcHTMLExportOptions(lcGetActiveProject());

            HTMLOptions.PathName = Options->ExportFileName;

            if (Preferences::modeGUI) {
                lcQHTMLDialog Dialog(gui, &HTMLOptions);

                if (Dialog.exec() == QDialog::Accepted)
                    emit gui->messageSig(LOG_INFO_STATUS, QObject::tr("%1 export configuration completed.").arg(mode));
                else {
                    emit gui->messageSig(LOG_NOTICE, QObject::tr("%1 export cancelled!").arg(mode));
                    return !Exported;
                }
            }
        }

        bool IsHighContrastStudStyle = Options->StudStyle >= static_cast<int>(lcStudStyle::HighContrast);
        //bool StudStyleChanged = (Options->StudStyle != lpub->GetStudStyle() ||
        //                        (IsHighContrastStudStyle && Options->StudCylinderColorEnabled != lpub->GetStudCylinderColorEnabled()));
        //if(StudStyleChanged)
        lpub->SetStudStyle(Options, true/*reload*/);

        if(Options->AutoEdgeColor != lpub->GetAutomateEdgeColor()) {
            if (Options->AutoEdgeColor && IsHighContrastStudStyle)
                emit gui->messageSig(LOG_NOTICE,QObject::tr("High contrast stud and edge color settings are ignored when automate edge color is enabled."));
            lpub->SetAutomateEdgeColor(Options);
        }

        Exported = lpub->OpenProject(Options, NATIVE_EXPORT, true/*UseFile*/);

        if (!Exported) {
            emit gui->messageSig(LOG_ERROR, QObject::tr("Could not open Loader for ViewerStepKey: '%1', Export: %2, FileName: '%3', [Use File]")
                                                        .arg(Options->ViewerStepKey, mode, QFileInfo(Options->InputFileName).fileName()));
            return Exported;
        }
    }
    else
    {
        emit gui->messageSig(LOG_ERROR, QObject::tr("%1 export is not supported.").arg(mode));
        return Exported;
    }

    if (Options->ExportMode == EXPORT_CSV)
    {
        Exported = lcGetActiveProject()->ExportCSV(Options->ExportFileName);
        if (Exported) {
            emit gui->messageSig(LOG_INFO_STATUS, QObject::tr("%1 export completed.").arg(mode, mode));
        } else {
            emit gui->messageSig(LOG_ERROR, QObject::tr("%1 export failed!").arg(mode, mode));
        }
    }
    else
    if (Options->ExportMode == EXPORT_BRICKLINK)
    {
        Exported = lcGetActiveProject()->ExportBrickLink();
        if (Exported) {
            emit gui->messageSig(LOG_INFO_STATUS, QObject::tr("%1 export completed.").arg(mode));
        } else {
            emit gui->messageSig(LOG_ERROR, QObject::tr("%1 export failed!").arg(mode));
        }
    }
    else
    if (Options->ExportMode == EXPORT_WAVEFRONT)
    {
        Exported = lcGetActiveProject()->ExportWavefront(Options->ExportFileName);
        if (Exported) {
            emit gui->messageSig(LOG_INFO_STATUS, QObject::tr("%1 export completed. File: '%2'")
                                                   .arg(mode, Options->ExportFileName));
        } else {
            emit gui->messageSig(LOG_ERROR, QObject::tr("%1 export failed!"));
        }
    }
    else
    if (Options->ExportMode == EXPORT_COLLADA)
    {
        Exported = lcGetActiveProject()->ExportCOLLADA(Options->ExportFileName);
        if (Exported) {
           emit gui->messageSig(LOG_INFO_STATUS, QObject::tr("%1 export completed. File: '%2'")
                                                  .arg(mode, Options->ExportFileName));
        } else {
            emit gui->messageSig(LOG_ERROR, QObject::tr("%1 export failed!").arg(mode));
        }
    }
    else
    if (Options->ExportMode == EXPORT_HTML_STEPS)
    {
        HTMLOptions.SaveDefaults();

        Exported = lcGetActiveProject()->ExportHTML(HTMLOptions);

        if (Exported) {
            QString htmlIndex = QDir::fromNativeSeparators(
                        HTMLOptions.PathName + "/" +
                        QFileInfo(Options->InputFileName).baseName() +
                        "-index.html");
            if (Preferences::modeGUI) {
                gui->setExportedFile(htmlIndex);

                gui->showExportedFile();
            } else {
                emit gui->messageSig(LOG_INFO_STATUS, QObject::tr("%1 export completed. Index: '%2'")
                                                                  .arg(mode, htmlIndex));
            }
        } else {
            emit gui->messageSig(LOG_ERROR, QObject::tr("%1 export failed!").arg(mode));
        }
    }
    else
    if (Options->ExportMode == EXPORT_POVRAY)
    {
        auto [Success, ErrorMessage] = lcGetActiveProject()->ExportPOVRay(Options->ExportFileName);
        Exported = Success;
        if (!Success && !ErrorMessage.isEmpty())
            emit gui->messageSig(LOG_ERROR, ErrorMessage);
    }
    else
    if (Options->ExportMode == EXPORT_3DS_MAX)
    {
        Exported = lcGetActiveProject()->Export3DStudio(Options->ExportFileName);
    }

    return Exported;
}

bool Render::isSingleSubfile(const QStringList &partLines)
{
    int lineIndex = 0;
    bool singleSubfile = false;
    if (partLines.isEmpty())
        return false;
    else if (partLines.count() == 1) {
        singleSubfile = lpub->ldrawFile.isSingleSubfileLine(partLines.first());
    } else {
        // Exactly one part line and it is a submodel. One other line (e.g. a fade or
        // highlight meta) is allowed. Do not take a list with more parts for a single
        // subfile: that would leave only this submodel in the image and the viewer.
        int partCount = 0, otherCount = 0;
        static QRegularExpression rx;
        rx.setPattern("^[1-5]\\s+");
        for (int i = 0; i < partLines.count(); i++) {
            const QString &partLine = partLines[i];
            if (partLine.contains(rx)) {
                partCount++;
                singleSubfile = lpub->ldrawFile.isSingleSubfileLine(partLine);
                lineIndex = i;
            } else {
                otherCount++;
            }
            if (partCount > 1 || otherCount > 1)
                return false;
        }
    }
    if (singleSubfile) {
        QStringList tokens;
        split(partLines[lineIndex], tokens);
        const QString type = tokens[tokens.size()-1].toLower();
        if (lpub->ldrawFile.topLevelFile() == type)
            if (lpub->ldrawFile.isMpd())
                return false;
        const QStringList &contents = lpub->ldrawFile.contents(type);
        for (const QString &line : contents) {
            if (line.startsWith("0 "))
                if (!isGhost(line) && !isSubstitute(line))
                    continue;
            if (lpub->ldrawFile.isSingleSubfileLine(line))
                return false;
        }
    }
    return singleSubfile;
}

bool Render::pruneNativeParts(QStringList &rotatedParts)
{
    //rotatedParts.takeFirst();
    bool singleSubfile = false;
    int mpdFileIndx = -1, mpdNoFileIndx = -1;
    for (int i = 0; i < rotatedParts.count(); i++) {
        if (!singleSubfile) {
            singleSubfile = rotatedParts[i].startsWith("0 FILE");
            mpdFileIndx = singleSubfile ? i : -1;
        }
        if (singleSubfile && rotatedParts[i].startsWith("0 FILE")) {
            singleSubfile = false;
            break;
        }
        if (singleSubfile) {
            if (rotatedParts[i].startsWith("0 NOFILE")) {
                mpdNoFileIndx = i;
                break;
            }
        }
    }
    if (singleSubfile) {
        rotatedParts.removeAt(mpdFileIndx);
        if (mpdNoFileIndx >= 0)
            rotatedParts.removeAt(mpdNoFileIndx);
    }
    return singleSubfile;
}

// create Native version of the CSI/PLI file - consolidate subfiles and parts into single file
int Render::createNativeModelFile(
    QStringList &rotatedParts,
    bool         doFadeStep,
    bool         doHighlightStep,
    int          type,
    bool         singleSubfile)
{
  Options::Mt imageType = static_cast<Options::Mt>(type);
  const QLatin1String mpdModelMeta("0 FILE ");
  bool mpdModel = rotatedParts.at(0).startsWith(mpdModelMeta);
  QStringList argv, nativeParts, nativeSubfiles, nativeSubfileParts;
  if (mpdModel || !singleSubfile)
      nativeParts = rotatedParts;

  int         rc;

  if (rotatedParts.size()) {
      /* Parse the rotated parts looking for subModels,
       * renaming fade and highlight step parts - so we can test - and
       * merging and formatting submodels by calling mergeNativeSubfiles and
       * returning all parts by reference
      */
      for (int index = 0; index < rotatedParts.size(); index++) {

          QString nativeLine = rotatedParts[index];
          split(nativeLine, argv);
          if (argv.size() == 15 && argv[0] == "1") {

              /* process subfiles in nativeRotatedParts */
              QString type = argv[argv.size()-1];

              bool isCustomSubModel = false;
              bool isCustomPart = false;
              QString customType;

              // Custom part types
              if (doFadeStep) {
                  QString fadeSfx = QString("%1.").arg(FADE_SFX);
                  bool isFadedItem = type.contains(fadeSfx);
                  // Fade file
                  if (isFadedItem) {
                      customType = type;
                      customType = customType.replace(fadeSfx,".");
                      isCustomSubModel = lpub->ldrawFile.isSubmodel(customType);
                      isCustomPart = lpub->ldrawFile.isUnofficialPart(customType);
                    }
                }

              if (doHighlightStep) {
                  QString highlightSfx = QString("%1.").arg(HIGHLIGHT_SFX);
                  bool isHighlightItem = type.contains(highlightSfx);
                  // Highlight file
                  if (isHighlightItem) {
                      customType = type;
                      customType = customType.replace(highlightSfx,".");
                      isCustomSubModel = lpub->ldrawFile.isSubmodel(customType);
                      isCustomPart = lpub->ldrawFile.isUnofficialPart(customType);
                    }
                }

              if (imageType == Options::MON) {
                  if (type.startsWith("mono_"))
                      isCustomSubModel = true;
              }

              if (lpub->ldrawFile.isSubmodel(type) || lpub->ldrawFile.isUnofficialPart(type) || isCustomSubModel || isCustomPart) {
                  /* capture subfiles (full string) to be processed when finished */
                  if (!nativeSubfiles.contains(type.toLower()))
                       nativeSubfiles << type.toLower();
                }
            }
        } //end for

      /* process extracted submodels and unofficial files */
      if (nativeSubfiles.size()) {
          nativeSubfiles.removeDuplicates();
          if ((rc = mergeNativeSubfiles(nativeSubfiles, nativeSubfileParts, doFadeStep, doHighlightStep,imageType)) != 0) {
              emit gui->messageSig(LOG_ERROR,QObject::tr("Failed to process viewer submodels"));
              return rc;
            }
        }

      /* add sub model content to nativeRotatedParts file */
      if (! nativeSubfileParts.empty()) {
          QString rotStepLine;
          int rotStepLineIndex = -1;
          // check if main model and submodel shares the same name
          if (!singleSubfile)
              mpdModel = nativeParts.at(0).startsWith(mpdModelMeta);
          if (mpdModel && nativeParts.at(0) == nativeSubfileParts.at(0)) {
              int typeCount = 0;
              bool mpdModelNotTransformed = false;
              for (int i = 0; i < nativeParts.count(); i++) {
                  const QString &line = nativeParts.at(i);
                  if (line[0] != '0') {
                      typeCount++;
                      if (typeCount == 1)
                          mpdModelNotTransformed = line.contains(QLatin1String(" 0 0 0 1 0 0 0 1 0 0 0 1 "));
                  } else if (line.startsWith("0 // ROTSTEP ")) {
                      rotStepLine = line;
                      rotStepLineIndex = i;
                  }
              }
              if (mpdModelNotTransformed && nativeSubfiles.size() == 1) {
                  nativeParts.clear();
                  nativeSubfiles.clear();
              }
          }

          for (int i = 0; i < nativeSubfileParts.size(); i++) {
              QString smLine = nativeSubfileParts[i];
              nativeParts << smLine;
          }

          if (singleSubfile && !rotStepLine.isEmpty())
              nativeParts.insert(rotStepLineIndex,rotStepLine);
      }

      /* remove scenario where main model and submodel share the same name*/
      auto tc = [] (const QString &s)
      {
          return QString(s).replace(s.indexOf(s.at(0)),1,s.at(0).toUpper());
      };
      if (mpdModel) {
          QFileInfo fi(nativeParts[0].split(mpdModelMeta).last());
          if (nativeSubfiles.contains(fi.fileName())) {
              QString baseName  = fi.completeBaseName();
              QString modelName = QString(fi.fileName()).replace(baseName, QString("%1-main").arg(baseName));
              nativeParts[0]    = QString("0 FILE %1").arg(modelName);
              nativeParts[1]    = QString("0 %1").arg(tc(baseName));
              nativeParts[2]    = QString("0 Name: %1").arg(modelName);
          }
      }

      /* prune FILE and NOFILE from single subfile  */
      if (singleSubfile)
          pruneNativeParts(nativeParts);

      /* return rotated parts by reference */
      rotatedParts = nativeParts;
    }

  return 0;
}

int Render::mergeNativeSubfiles(QStringList &subFiles,
                                QStringList &subFileParts,
                                bool doFadeStep,
                                bool doHighlightStep,
                                int imageType)
{
  QStringList nativeSubfiles     = subFiles;
  QStringList nativeSubfileParts = subFileParts;
  QStringList newSubfiles;
  QStringList argv;

  if (nativeSubfiles.size()) {
      /* read in all detected sub model file content */
      for (int index = 0; index < nativeSubfiles.size(); index++) {

          QString ldrName(QDir::currentPath() + QDir::separator() +
                          Paths::tmpDir + QDir::separator() +
                          nativeSubfiles[index]);

          /* initialize the working submodel file - define header. */
          QString modelName = QFileInfo(nativeSubfiles[index]).completeBaseName()/*.toLower()*/;
          modelName = modelName.replace(
                      modelName.indexOf(modelName.at(0)),1,modelName.at(0).toUpper());

          /* read the actual submodel file */
          QFile ldrfile(ldrName);
          if ( ! ldrfile.open(QFile::ReadOnly | QFile::Text)) {
              emit gui->messageSig(LOG_ERROR,QString("Could not read submodel file %1: %2")
                                   .arg(ldrName, ldrfile.errorString()));
              return -1;
          }

          /* populate file contents into working submodel native parts */
          QStringList nativeContent;
          QTextStream in(&ldrfile);
          while ( ! in.atEnd()) {
              QString nativeLine = in.readLine(0);
              split(nativeLine, argv);

              if (argv.size() == 15 && argv[0] == "1") {
                  /* check and process any subfiles in nativeRotatedParts */
                  QString type = argv[argv.size()-1];

                  bool isCustomSubModel = false;
                  bool isCustomPart = false;
                  QString customType;

                  // Custom part types
                  if (doFadeStep) {
                      QString fadeSfx = QString("%1.").arg(FADE_SFX);
                      bool isFadedItem = type.contains(fadeSfx);
                      // Fade file
                      if (isFadedItem) {
                          customType = type;
                          customType = customType.replace(fadeSfx,".");
                          isCustomSubModel = lpub->ldrawFile.isSubmodel(customType);
                          isCustomPart = lpub->ldrawFile.isUnofficialPart(customType);
                      }
                  }

                  if (doHighlightStep) {
                      QString highlightSfx = QString("%1.").arg(HIGHLIGHT_SFX);
                      bool isHighlightItem = type.contains(highlightSfx);
                      // Highlight file
                      if (isHighlightItem) {
                          customType = type;
                          customType = customType.replace(highlightSfx,".");
                          isCustomSubModel = lpub->ldrawFile.isSubmodel(customType);
                          isCustomPart = lpub->ldrawFile.isUnofficialPart(customType);
                      }
                  }

                  if (imageType == Options::MON) {
                      if (type.startsWith("mono_"))
                          isCustomSubModel = true;
                  }

                  if (lpub->ldrawFile.isSubmodel(type) || lpub->ldrawFile.isUnofficialPart(type) || isCustomSubModel || isCustomPart) {
                      /* capture all subfiles (full string) to be processed when finished */
                      if (!newSubfiles.contains(type.toLower()))
                              newSubfiles << type.toLower();
                  }
              }
              if (isGhost(nativeLine))
                  argv.prepend(GHOST_META);
              nativeLine = argv.join(" ");
              nativeContent << nativeLine;
          }

          nativeSubfileParts << QString("0 FILE %1").arg(nativeSubfiles[index]);
          if (imageType != Options::MON) {
              bool isModel = lpub->ldrawFile.isSubmodel(nativeSubfiles[index]);
              nativeSubfileParts << QString("0 %1").arg(modelName);
              nativeSubfileParts << QString("0 Name: %1").arg(nativeSubfiles[index]);
              nativeSubfileParts << QString("0 Author: %1").arg(Preferences::defaultAuthor);
              nativeSubfileParts << QString("0 !LDRAW_ORG %1").arg(isModel ? VER_UNOFFICIAL_MODEL_STR : VER_UNOFFICIAL_PART_STR);
              nativeSubfileParts << QString("0 !LICENSE %1").arg(VER_LDRAW_FILE_LICENSE_STR);
              if (!isModel)
                  nativeSubfileParts << QString("0 BFC CERTIFY CCW");
          }
          nativeSubfileParts << nativeContent;
          nativeSubfileParts << QLatin1String("0 NOFILE");
      }

      /* recurse and process any identified submodel files */
      if (newSubfiles.size() > 0) {
          newSubfiles.removeDuplicates();
          int rc;
          if ((rc = mergeNativeSubfiles(newSubfiles, nativeSubfileParts, doFadeStep, doHighlightStep,imageType)) != 0) {
              emit gui->messageSig(LOG_ERROR,QObject::tr("Failed to recurse viewer submodels"));
              return rc;
          }
      }
      subFileParts = nativeSubfileParts;
    }
  return 0;
}

int Render::mergeSubmodelContent(QStringList &submodelParts)
{
    auto writeContent = [] (const QStringList &content, QStringList &submodels) {
        if (content.size()) {
            for (int i = 0; i < content.size(); i++) {
                QString line = content[i];
                QStringList tokens;
                split(line,tokens);
                if (tokens.size() == 15) {
                    if (lpub->ldrawFile.isSubmodel(tokens[14])) {
                        submodels << tokens[14];
                    }
                }
            }
            return 0;
        }
        return 1;
    };

    QStringList submodels, parsedModels;
    if (writeContent(submodelParts, submodels) != 0)
        return 1;

    while (!submodels.isEmpty()) {
        const QString submodel = submodels.takeFirst();
        if (! parsedModels.contains(submodel)) {
            const QStringList &content = lpub->ldrawFile.smiContents(submodel);
            if (content.size()) {
                QString modelName = QFileInfo(submodel).completeBaseName();
                modelName = modelName.replace(
                            modelName.indexOf(modelName.at(0)),1,modelName.at(0).toUpper());
                bool isModel = lpub->ldrawFile.isSubmodel(submodel);
                submodelParts << QString("0 FILE %1").arg(submodel);
                submodelParts << QString("0 %1").arg(modelName);
                submodelParts << QString("0 Name: %1").arg(submodel);
                submodelParts << QString("0 Author: %1").arg(Preferences::defaultAuthor);
                submodelParts << QString("0 !LDRAW_ORG %1").arg(isModel ? VER_UNOFFICIAL_MODEL_STR : VER_UNOFFICIAL_PART_STR);
                submodelParts << QString("0 !LICENSE %1").arg(VER_LDRAW_FILE_LICENSE_STR);
                if (!isModel)
                    submodelParts << QString("0 BFC CERTIFY CCW");
                submodelParts << content;
                submodelParts << QLatin1String("0 NOFILE");
                if (writeContent(content, submodels) != 0)
                    return 1;
            }
        }
        parsedModels << submodel;
    }
    return 0;
}
