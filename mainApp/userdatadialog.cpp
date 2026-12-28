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

#include "userdatadialog.h"

#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

QString UserDataDialog::chooseVersion(const UserDataFolder::Versions &versions)
{
    // Closing this dialog, the only window so far, must not end the program
    const bool quit = QApplication::quitOnLastWindowClosed();
    QApplication::setQuitOnLastWindowClosed(false);

    QString result;
    {
        QDialog dialog;
        dialog.setWindowTitle(QObject::tr("Keep Your Settings"));
        QVBoxLayout *layout = new QVBoxLayout(&dialog);

        QLabel *label = new QLabel(QObject::tr("From now on LPub3D-BB keeps your settings in one place, so every "
                                               "new version uses them.\n"
                                               "Choose the version whose settings you want to keep. "
                                               "This is asked only once."), &dialog);
        label->setWordWrap(true);
        layout->addWidget(label);

        QTreeWidget *list = new QTreeWidget(&dialog);
        list->setRootIsDecorated(false);
        list->setHeaderLabels(QStringList() << QObject::tr("Last used") << QObject::tr("Settings")
                                            << QObject::tr("Folder"));
        auto add = [list] (const UserDataFolder::Version &version) {
            QTreeWidgetItem *item = new QTreeWidgetItem(list);
            item->setText(0, QLocale().toString(version.lastUsed, QLocale::ShortFormat));
            item->setText(1, QString::number(version.settings));
            item->setText(2, QDir::toNativeSeparators(version.path));
            item->setToolTip(2, item->text(2));
            item->setData(0, Qt::UserRole, version.path);
            return item;
        };
        for (const UserDataFolder::Version &version : versions)
            add(version);
        list->setCurrentItem(list->topLevelItem(0));
        for (int column = 0; column < 3; column++)
            list->resizeColumnToContents(column);
        layout->addWidget(list);

        QDialogButtonBox *buttons = new QDialogButtonBox(&dialog);
        QPushButton *keep = buttons->addButton(QObject::tr("Keep These Settings"), QDialogButtonBox::AcceptRole);
        QPushButton *other = buttons->addButton(QObject::tr("Other Folder..."), QDialogButtonBox::ActionRole);
        buttons->addButton(QObject::tr("Use Default Settings"), QDialogButtonBox::RejectRole);
        keep->setDefault(true);
        layout->addWidget(buttons);

        QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        QObject::connect(list, &QTreeWidget::itemDoubleClicked, &dialog, &QDialog::accept);
        QObject::connect(other, &QPushButton::clicked, &dialog, [&] () {
            const QString folder = QFileDialog::getExistingDirectory(
                &dialog, QObject::tr("Select the Folder of an Earlier Version"),
                QFileInfo(versions.first().path).absolutePath());
            if (folder.isEmpty())
                return;
            const UserDataFolder::Version version = UserDataFolder::version(folder);
            if (version.path.isEmpty())
                QMessageBox::information(&dialog, dialog.windowTitle(),
                                         QObject::tr("This folder has no LPub3D-BB settings:\n%1")
                                             .arg(QDir::toNativeSeparators(folder)));
            else
                list->setCurrentItem(add(version));
        });

        dialog.resize(680, 300);
        if (dialog.exec() == QDialog::Accepted && list->currentItem())
            result = list->currentItem()->data(0, Qt::UserRole).toString();
    }
    QApplication::setQuitOnLastWindowClosed(quit);
    return result;
}
