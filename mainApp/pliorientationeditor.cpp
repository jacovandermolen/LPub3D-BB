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

/*
 * PLI orientation editor: all parts of the model and of pli.mpd with their
 * picture as in the parts list, to see at a glance which parts have to be
 * turned. Parts that are
 * not in the model can be added by number. See pliorientation.h for where the
 * orientations are stored.
 */

#include "pliorientation.h"

#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGridLayout>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSet>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <QVBoxLayout>

#include "lpub.h"
#include "pli.h"
#include "render.h"
#include "resolution.h"
#include "lpub_preferences.h"
#include "lc_application.h"
#include "lc_library.h"
#include "pieceinf.h"

namespace
{
typedef PliOrientation::Matrix Matrix;

const int kTypeRole = Qt::UserRole;
const int kDrawnRole = Qt::UserRole + 1; // the picture is up to date
const int kCategoryRole = Qt::UserRole + 2;
const int kWordsRole = Qt::UserRole + 3;
const int kIconSize = 88;
const int kImageSize = 1200;
const int kPreviewSize = 340;

// The parts of the model with the first colour they are used in
QMap<QString, QString> modelParts()
{
    QMap<QString, QString> parts;
    auto add = [&parts](const QString &type, const QString &colour) {
        const QString key = type.toLower();
        if (parts.contains(key) || lpub->ldrawFile.isSubmodel(key) || key.startsWith(QLatin1String("lpub3d-bb-arrow-")))
            return;
        // 16 is the colour of the parent model
        parts.insert(key, colour == QLatin1String("16") ? QStringLiteral("71") : colour);
    };
    for (const QString &file : lpub->ldrawFile.subFileOrder()) {
        if (!lpub->ldrawFile.isSubmodel(file))
            continue; // the lines of a part made in the model
        for (const QString &line : lpub->ldrawFile.contents(file)) {
            QStringList tokens;
            split(line, tokens);
            if (tokens.size() == 15 && tokens.at(0) == QLatin1String("1")) {
                add(tokens.at(14), tokens.at(1));
            } else if (tokens.size() > 5 && tokens.at(1) == QLatin1String("!LPUB") && tokens.at(2) == QLatin1String("PLI") &&
                       tokens.at(3) == QLatin1String("BEGIN") && tokens.at(4) == QLatin1String("SUB")) {
                add(tokens.at(5), tokens.size() > 6 ? tokens.at(6) : QStringLiteral("71"));
            }
        }
    }
    return parts;
}

// The kind of part: the first word of its name (Brick, Plate, Slope), or the
// first two words for the large Technic group (Technic Beam, Technic Axle)
QString partCategory(const QString &description)
{
    QString name = description.trimmed();
    while (!name.isEmpty() && QStringLiteral("~=_|").contains(name.at(0)))
        name.remove(0, 1);
    const QStringList words = name.split(' ', Qt::SkipEmptyParts);
    if (words.isEmpty() || !words.first().at(0).isLetter() || name.startsWith(QLatin1String("Moved to")))
        return QObject::tr("Other");
    if (words.first() == QLatin1String("Technic") && words.size() > 1 && words.at(1).at(0).isLetter())
        return QString("%1 %2").arg(words.at(0), words.at(1));
    return words.first();
}

// Lower case words, with sizes such as "2 x  4" as one word "2x4"
QStringList searchWords(const QString &text)
{
    static const QRegularExpression sizeRx("(\\d) x (?=\\d)");
    QString result = text.toLower().replace(QChar(0x00D7), 'x').simplified();
    result.replace(sizeRx, "\\1x");
    return result.split(' ', Qt::SkipEmptyParts);
}

// Every searched word must start a word of the part name, or be in its number
bool matches(const QStringList &searched, const QString &type, const QStringList &name)
{
    for (const QString &word : searched) {
        bool found = type.startsWith(word) || (word.size() > 2 && type.contains(word));
        for (int i = 0; i < name.size() && !found; i++)
            found = name.at(i).startsWith(word);
        if (!found)
            return false;
    }
    return true;
}

enum ShowParts { ShowAll, ShowModel, ShowControlFile, ShowUser };

// Draws one part with the camera and studs of the parts list
class PartRenderer
{
public:
    QPixmap render(const QString &type, const QString &colour, const Matrix &matrix, float scale)
    {
        QPixmap pixmap = renderAtScale(type, colour, matrix, scale);
        // large parts, such as baseplates, do not fit in the image
        while (scale > 0.4f && (pixmap.width() > kImageSize - 10 || pixmap.height() > kImageSize - 10)) {
            scale /= 2.0f;
            pixmap = renderAtScale(type, colour, matrix, scale);
        }
        return pixmap;
    }

private:
    QPixmap renderAtScale(const QString &type, const QString &colour, const Matrix &matrix, float scale)
    {
        if (!folder.isValid())
            return QPixmap();
        const QString ldrName = QDir::toNativeSeparators(folder.filePath("part.ldr"));
        const QString imageName = QDir::toNativeSeparators(folder.filePath("part.png"));
        QFile::remove(imageName);

        QStringList lines;
        lines << QStringLiteral("0 FILE part.ldr") << QStringLiteral("0 Name: part.ldr")
              << QString("1 %1 0 0 0 %2 %3").arg(colour, PliOrientation::toString(matrix), type)
              << QStringLiteral("0 NOFILE");
        QSet<QString> added;
        addPartsFromModel(type, lines, added);

        QFile file(ldrName);
        if (!file.open(QFile::WriteOnly | QFile::Text | QFile::Truncate))
            return QPixmap();
        file.write(lines.join("\n").toUtf8() + "\n");
        file.close();

        Meta &meta = lpub->page.meta;
        PliMeta &pliMeta = meta.LPub.pli;
        StudStyleMeta *ssm = meta.LPub.studStyle.value() ? &meta.LPub.studStyle : &pliMeta.studStyle;
        AutoEdgeColorMeta *aecm = meta.LPub.autoEdgeColor.enable.value() ? &meta.LPub.autoEdgeColor : &pliMeta.autoEdgeColor;
        HighContrastColorMeta *hccm = meta.LPub.studStyle.value() ? &meta.LPub.highContrast : &pliMeta.highContrast;

        NativeOptions options;
        options.ViewerStepKey  = QStringLiteral("pliorientation");
        options.ImageType      = Options::PLI;
        options.InputFileName  = ldrName;
        options.OutputFileName = imageName;
        options.ImageFileName  = imageName;
        options.PageWidth      = kImageSize;
        options.PageHeight     = kImageSize;
        options.ImageWidth     = options.PageWidth;
        options.ImageHeight    = options.PageHeight;
        options.CameraDistance = Render::ViewerCameraDistance(meta, scale);
        options.ModelScale     = scale;
        options.FoV            = pliMeta.cameraFoV.value();
        options.ZNear          = pliMeta.cameraZNear.value();
        options.ZFar           = pliMeta.cameraZFar.value();
        options.Latitude       = pliMeta.cameraAngles.value(0);
        options.Longitude      = pliMeta.cameraAngles.value(1);
        options.IsOrtho        = pliMeta.isOrtho.value();
        options.LineWidth      = lcGetPreferences().mLineWidth;
        options.Resolution     = resolution();
        options.AutoEdgeColor  = aecm->enable.value();
        options.EdgeContrast   = aecm->contrast.value();
        options.EdgeSaturation = aecm->saturation.value();
        options.StudStyle      = ssm->value();
        options.LightDarkIndex = hccm->lightDarkIndex.value();
        options.StudCylinderColor = hccm->studCylinderColor.value();
        options.StudCylinderColorEnabled = hccm->studCylinderColorEnabled.value();
        options.PartEdgeColor  = hccm->partEdgeColor.value();
        options.PartEdgeColorEnabled = hccm->partEdgeColorEnabled.value();
        options.BlackEdgeColor = hccm->blackEdgeColor.value();
        options.BlackEdgeColorEnabled = hccm->blackEdgeColorEnabled.value();
        options.DarkEdgeColor  = hccm->darkEdgeColor.value();
        options.DarkEdgeColorEnabled = hccm->darkEdgeColorEnabled.value();
        options.DDF            = meta.LPub.cameraDDF.value();

        QPixmap pixmap;
        if (Render::RenderNativeImage(&options))
            pixmap.load(imageName);
        return pixmap;
    }

    // Parts that are defined in the model file itself
    static void addPartsFromModel(const QString &type, QStringList &lines, QSet<QString> &added)
    {
        const QString key = type.toLower();
        if (added.contains(key) || !lpub->ldrawFile.isUnofficialPart(key))
            return;
        added.insert(key);
        const QStringList contents = lpub->ldrawFile.contents(key);
        lines << QString("0 FILE %1").arg(type) << contents << QStringLiteral("0 NOFILE");
        for (const QString &line : contents) {
            QStringList tokens;
            split(line, tokens);
            if (tokens.size() == 15 && tokens.at(0) == QLatin1String("1"))
                addPartsFromModel(tokens.at(14), lines, added);
        }
    }

    QTemporaryDir folder;
};

// Fit a picture in a square
QPixmap fitted(const QPixmap &pixmap, int size)
{
    QPixmap square(size, size);
    square.fill(Qt::white);
    if (pixmap.isNull())
        return square;
    const int room = size - 8;
    const QPixmap image = pixmap.width() > room || pixmap.height() > room
                              ? pixmap.scaled(room, room, Qt::KeepAspectRatio, Qt::SmoothTransformation) : pixmap;
    QPainter painter(&square);
    painter.drawPixmap((size - image.width()) / 2, (size - image.height()) / 2, image);
    return square;
}
} // namespace

bool PliOrientation::editParts()
{
    QMap<QString, QString> colours = modelParts();
    const QSet<QString> inModel(colours.keyBegin(), colours.keyEnd());
    const QStringList supplied = suppliedTypes();
    const QSet<QString> inControlFile(supplied.cbegin(), supplied.cend());
    for (const QString &type : supplied + userTypes())
        if (!colours.contains(type))
            colours.insert(type, QStringLiteral("71"));

    QHash<QString, Matrix> edited; // not saved yet
    auto orientation = [&edited](const QString &type) {
        const auto it = edited.constFind(type);
        return it == edited.constEnd() ? matrix(type) : it.value();
    };

    PartRenderer renderer;

    QDialog dialog(gui);
    dialog.setWindowTitle(QObject::tr("PLI Orientation Editor"));
    QVBoxLayout *layout = new QVBoxLayout(&dialog);
    QHBoxLayout *columns = new QHBoxLayout();
    layout->addLayout(columns);

    // left: all parts
    QVBoxLayout *left = new QVBoxLayout();
    columns->addLayout(left, 1);
    QHBoxLayout *searchRow = new QHBoxLayout();
    left->addLayout(searchRow);
    QLineEdit *search = new QLineEdit(&dialog);
    search->setPlaceholderText(QObject::tr("Search by number or name"));
    search->setClearButtonEnabled(true);
    searchRow->addWidget(search, 1);
    QPushButton *addPart = new QPushButton(QObject::tr("Add Part"), &dialog);
    addPart->setToolTip(QObject::tr("Add the part with this number, for parts that are not in the model"));
    addPart->setAutoDefault(false);
    addPart->setEnabled(false);
    searchRow->addWidget(addPart);
    QHBoxLayout *filterRow = new QHBoxLayout();
    left->addLayout(filterRow);
    QComboBox *show = new QComboBox(&dialog);
    show->setObjectName("pliOrientationShow");
    show->addItem(QObject::tr("All parts"), ShowAll);
    show->addItem(QObject::tr("Parts in this model"), ShowModel);
    show->addItem(QObject::tr("Parts in the supplied pli.mpd"), ShowControlFile);
    show->addItem(QObject::tr("Parts that you turned"), ShowUser);
    filterRow->addWidget(show, 1);
    QComboBox *category = new QComboBox(&dialog);
    category->setObjectName("pliOrientationCategory");
    filterRow->addWidget(category, 1);
    QLabel *count = new QLabel(&dialog);
    filterRow->addWidget(count);

    QListWidget *list = new QListWidget(&dialog);
    list->setObjectName("pliOrientationList");
    list->setViewMode(QListView::IconMode);
    list->setMovement(QListView::Static);
    list->setResizeMode(QListView::Adjust);
    list->setUniformItemSizes(true);
    list->setIconSize(QSize(kIconSize, kIconSize));
    list->setGridSize(QSize(kIconSize + 32, kIconSize + 28));
    list->setMinimumSize(5 * (kIconSize + 32) + 30, 460);
    left->addWidget(list, 1);

    // right: the selected part
    QVBoxLayout *right = new QVBoxLayout();
    columns->addLayout(right);
    QLabel *title = new QLabel(&dialog);
    title->setWordWrap(true);
    title->setFixedWidth(kPreviewSize);
    title->setMinimumHeight(2 * title->fontMetrics().lineSpacing());
    right->addWidget(title);
    QLabel *preview = new QLabel(&dialog);
    preview->setAlignment(Qt::AlignCenter);
    preview->setFixedSize(kPreviewSize, 280);
    preview->setStyleSheet(QStringLiteral("background-color: white; border: 1px solid gray;"));
    right->addWidget(preview);
    QWidget *turnBox = new QWidget(&dialog);
    QGridLayout *grid = new QGridLayout(turnBox);
    grid->setContentsMargins(0, 0, 0, 0);
    right->addWidget(turnBox);
    QLabel *status = new QLabel(&dialog);
    right->addWidget(status);
    QPushButton *defaults = new QPushButton(QObject::tr("Restore Default of This Part"), &dialog);
    defaults->setAutoDefault(false);
    right->addWidget(defaults);
    right->addStretch(1);

    QLabel *note = new QLabel(QObject::tr("Rotations apply to the parts lists and bill of materials of all your models. "
                                          "The models themselves do not change."), &dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(buttons);

    auto isTurned = [&](const QString &type) {
        return toString(orientation(type)) != toString(suppliedMatrix(type));
    };
    auto updateItem = [&](QListWidgetItem *item) {
        const QString type = item->data(kTypeRole).toString();
        QFont font = list->font();
        font.setBold(isTurned(type));
        item->setFont(font);
    };
    auto addItem = [&](const QString &type) {
        QListWidgetItem *item = new QListWidgetItem(QIcon(fitted(QPixmap(), kIconSize)), QFileInfo(type).completeBaseName());
        item->setData(kTypeRole, type);
        item->setData(kDrawnRole, false);
        const QString description = Pli::titleDescription(type);
        item->setData(kCategoryRole, partCategory(description));
        item->setData(kWordsRole, searchWords(description));
        item->setToolTip(QString("%1\n%2").arg(type, description));
        item->setTextAlignment(Qt::AlignHCenter);
        list->addItem(item);
        updateItem(item);
        return item;
    };
    auto filter = [&]() {
        const QString text = search->text().trimmed();
        const QStringList words = searchWords(text);
        const int showParts = show->currentData().toInt();
        const QString wantedCategory = category->currentData().toString();
        int shown = 0;
        QListWidgetItem *firstShown = nullptr;
        for (int i = 0; i < list->count(); i++) {
            QListWidgetItem *item = list->item(i);
            const QString type = item->data(kTypeRole).toString();
            bool match = (wantedCategory.isEmpty() || item->data(kCategoryRole).toString() == wantedCategory) &&
                         matches(words, type, item->data(kWordsRole).toStringList());
            if (match && showParts == ShowModel)
                match = inModel.contains(type);
            else if (match && showParts == ShowControlFile)
                match = inControlFile.contains(type);
            else if (match && showParts == ShowUser)
                match = isTurned(type);
            item->setHidden(!match);
            shown += match;
            if (match && !firstShown)
                firstShown = item;
        }
        // keep a part of the list selected
        if (!list->currentItem() || list->currentItem()->isHidden())
            list->setCurrentItem(firstShown);
        count->setText(QObject::tr("%1 parts").arg(shown));
        QString type = text.toLower();
        if (!type.isEmpty() && QFileInfo(type).suffix().isEmpty())
            type += QLatin1String(".dat");
        addPart->setEnabled(!text.isEmpty() && !colours.contains(type) &&
                            lcGetPiecesLibrary()->FindPiece(type.toUpper().toLatin1().constData(), nullptr, false, false));
    };

    // the categories of all parts in the list, with the chosen one kept
    auto fillCategories = [&]() {
        QMap<QString, int> categories;
        for (int i = 0; i < list->count(); i++)
            categories[list->item(i)->data(kCategoryRole).toString()]++;
        const QString chosen = category->currentData().toString();
        const QSignalBlocker blocker(category);
        category->clear();
        category->addItem(QObject::tr("All categories"), QString());
        for (auto it = categories.constBegin(); it != categories.constEnd(); ++it)
            category->addItem(QString("%1 (%2)").arg(it.key()).arg(it.value()), it.key());
        category->setCurrentIndex(qMax(0, category->findData(chosen)));
    };

    // Drawing handles events, so a click can arrive while a part is being drawn
    bool drawing = false;
    bool previewWanted = false;
    QTimer drawTimer;
    auto drawNext = [&]() {
        if (drawing)
            return;
        drawing = true;
        QListWidgetItem *current = list->currentItem();
        if (previewWanted && current) {
            previewWanted = false;
            const QString type = current->data(kTypeRole).toString();
            const QPixmap pixmap = renderer.render(type, colours.value(type), orientation(type), 3.0f);
            if (pixmap.isNull()) {
                preview->setText(QObject::tr("No preview available."));
            } else {
                const QSize room = preview->size() - QSize(16, 16);
                preview->setPixmap(pixmap.width() > room.width() || pixmap.height() > room.height()
                                       ? pixmap.scaled(room, Qt::KeepAspectRatio, Qt::SmoothTransformation) : pixmap);
            }
            current->setIcon(QIcon(fitted(pixmap, kIconSize)));
            current->setData(kDrawnRole, true);
        } else {
            // the visible pictures first
            QListWidgetItem *next = nullptr;
            const QRect visible = list->viewport()->rect();
            for (int i = 0; i < list->count(); i++) {
                QListWidgetItem *item = list->item(i);
                if (item->isHidden() || item->data(kDrawnRole).toBool())
                    continue;
                if (list->visualItemRect(item).intersects(visible)) {
                    next = item;
                    break;
                }
            }
            if (next) {
                const QString type = next->data(kTypeRole).toString();
                next->setIcon(QIcon(fitted(renderer.render(type, colours.value(type), orientation(type), 2.0f), kIconSize)));
                next->setData(kDrawnRole, true);
            } else {
                drawTimer.stop();
            }
        }
        drawing = false;
    };
    drawTimer.setInterval(0);
    QObject::connect(&drawTimer, &QTimer::timeout, &dialog, drawNext);

    auto showCurrent = [&]() {
        QListWidgetItem *item = list->currentItem();
        turnBox->setEnabled(item);
        defaults->setEnabled(item && isTurned(item->data(kTypeRole).toString()));
        if (!item) {
            title->clear();
            status->clear();
            preview->clear();
            return;
        }
        const QString type = item->data(kTypeRole).toString();
        title->setText(QString("<b>%1</b><br>%2").arg(type.toHtmlEscaped(), Pli::titleDescription(type).toHtmlEscaped()));
        QString text = isTurned(type) ? QObject::tr("Turned by you")
                     : toString(suppliedMatrix(type)) != toString(identity()) ? QObject::tr("Turned by the supplied pli.mpd")
                                                                             : QObject::tr("Not turned");
        if (!inModel.contains(type))
            text += QObject::tr(", not in this model");
        status->setText(text);
        updateItem(item);
        previewWanted = true;
        drawTimer.start();
    };

    addTurnButtons(grid, [&](const Matrix &turn) {
        if (QListWidgetItem *item = list->currentItem()) {
            const QString type = item->data(kTypeRole).toString();
            edited.insert(type, multiply(turn, orientation(type)));
            showCurrent();
        }
    });
    QObject::connect(defaults, &QPushButton::clicked, &dialog, [&]() {
        if (QListWidgetItem *item = list->currentItem()) {
            const QString type = item->data(kTypeRole).toString();
            edited.insert(type, suppliedMatrix(type));
            showCurrent();
        }
    });
    QObject::connect(list, &QListWidget::currentItemChanged, &dialog, showCurrent);
    QObject::connect(list->verticalScrollBar(), &QScrollBar::valueChanged, &dialog, [&]() { drawTimer.start(); });
    QObject::connect(list->verticalScrollBar(), &QScrollBar::rangeChanged, &dialog, [&]() { drawTimer.start(); });
    QObject::connect(search, &QLineEdit::textChanged, &dialog, [&]() { filter(); drawTimer.start(); });
    for (QComboBox *box : { show, category })
        QObject::connect(box, QOverload<int>::of(&QComboBox::currentIndexChanged), &dialog, [&]() { filter(); drawTimer.start(); });
    QObject::connect(addPart, &QPushButton::clicked, &dialog, [&]() {
        QString type = search->text().trimmed().toLower();
        if (QFileInfo(type).suffix().isEmpty())
            type += QLatin1String(".dat");
        colours.insert(type, QStringLiteral("71"));
        QListWidgetItem *item = addItem(type);
        fillCategories();
        show->setCurrentIndex(show->findData(ShowAll));
        category->setCurrentIndex(0);
        filter();
        list->setCurrentItem(item);
        list->scrollToItem(item);
    });
    // wait for a picture that is being drawn before the dialog goes away
    auto finish = [&](int result) {
        drawTimer.stop();
        dialog.done(result);
    };
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&]() { finish(QDialog::Accepted); });
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, [&]() { finish(QDialog::Rejected); });

    for (const QString &type : colours.keys())
        addItem(type);
    fillCategories();
    filter();
    if (list->count())
        list->setCurrentRow(0);
    showCurrent();

    const bool accepted = dialog.exec() == QDialog::Accepted;
    drawTimer.stop();
    if (!accepted)
        return false;

    bool changed = false;
    for (auto it = edited.constBegin(); it != edited.constEnd(); ++it) {
        if (toString(it.value()) == toString(matrix(it.key())))
            continue;
        if (!save(it.key(), it.value()))
            break;
        // the Visual Editor must not keep the earlier orientation
        lpub->ldrawFile.deleteViewerPartSteps(QFileInfo(it.key()).completeBaseName());
        changed = true;
    }
    return changed;
}
