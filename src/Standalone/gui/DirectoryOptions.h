#pragma once
#include "gui/ListenUrlCheck.h"
#include "gui/ListenColors.h"
#include "MainController.h"
#include "gui/MainWindow.h"
#include "loginserver/LoginService.h"
#include <QtWidgets>

namespace standalone {
struct DirectorySettings : QSettings
{
    DirectorySettings() : QSettings(IniFormat, UserScope, "JamTaba Revival", "Standalone") {}
};

inline void installDirectory(MainWindow* window, QMenu* menu, QAction* remember, login::LoginService* service)
{
    DirectorySettings settings;
    service->setCockosOnlyForSession(settings.value("cockosOnly", false).toBool());
    service->setProfilePicturesEnabled(settings.value("pictures", false).toBool());
    window->setProperty("vst3ListenUrls", settings.value("listenUrls").toMap());
    window->setProperty("showMapCountries", settings.value("showMapCountries", true).toBool());
    auto* edit = new QAction(QObject::tr("Room directory and Listen..."), menu);
    const auto actions = menu->actions();
    menu->insertAction(actions.value(actions.indexOf(remember) + 1), edit);
    edit->setObjectName("vst3EditListenUrl");
    edit->setProperty("standaloneDirectory", true);
    QObject::connect(edit, &QAction::triggered, window, [=] {
        const auto selected = edit->data().toString();
        edit->setData(QVariant());
        QDialog dialog(window);
        dialog.setWindowTitle(QObject::tr("Room directory and Listen"));
        dialog.setObjectName("standaloneDirectory");
        const auto c = listenColors(window->getMainController()->getTheme());
        dialog.setStyleSheet(QStringLiteral(
            "QDialog#standaloneDirectory { background: %1; color: %3; }"
            "#standaloneDirectory QLabel, #standaloneDirectory QCheckBox { background: transparent; color: %3; }"
            "#standaloneDirectory QLineEdit, #standaloneDirectory QComboBox,"
            "#standaloneDirectory QComboBox QAbstractItemView, #standaloneDirectory QPushButton {"
            "background: %2; color: %3; border-image: none; border: 1px solid %4;"
            "selection-background-color: %5; selection-color: white; padding: 4px; }"
            "#standaloneDirectory QPushButton:enabled:hover, #standaloneDirectory QPushButton:pressed {"
            "background: %5; color: white; }"
            "#standaloneDirectory QPushButton:disabled, #standaloneDirectory QCheckBox:disabled { color: %4; }"
            "#standaloneDirectory QLineEdit:focus { border-color: %3; }")
            .arg(c.panel, c.field, c.ink, c.edge, c.accent));
        dialog.resize(540, 400);
        auto* form = new QFormLayout(&dialog);
        auto* status = new QLabel(&dialog);
        status->setTextFormat(Qt::PlainText);
        auto* refresh = new QPushButton(QObject::tr("Refresh room list"), &dialog);
        form->addRow(status, refresh);
        auto* cockos = new QCheckBox(QObject::tr("Use Cockos only"), &dialog);
        cockos->setChecked(service->cockosOnlyForSession());
        form->addRow(cockos);
        auto* help = new QLabel(QObject::tr("Automatic mode uses Ninbot first and falls back to Cockos. Cockos has no map photos."), &dialog);
        help->setWordWrap(true);
        form->addRow(help);
        auto* pictures = new QCheckBox(QObject::tr("Show Ninbot profile pictures on maps"), &dialog);
        pictures->setToolTip(QObject::tr("Hover over a musician's name on a Ninbot map to see their picture."));
        pictures->setChecked(service->profilePicturesEnabled());
        form->addRow(pictures);
        auto* countries = new QCheckBox(QObject::tr("Show country names when hovering over room maps"), &dialog);
        countries->setChecked(window->property("showMapCountries").toBool());
        form->addRow(countries);
        auto* photoStatus = new QLabel(&dialog);
        photoStatus->setTextFormat(Qt::PlainText);
        photoStatus->setWordWrap(true);
        auto* retry = new QPushButton(QObject::tr("Retry pictures"), &dialog);
        form->addRow(photoStatus, retry);
        QObject::connect(refresh, &QPushButton::clicked, service, &login::LoginService::refreshRoomList);
        QObject::connect(retry, &QPushButton::clicked, service, &login::LoginService::retryPictures);
        auto update = [=] {
            status->setText(service->directoryStatus());
            refresh->setEnabled(!service->refreshingRooms());
            pictures->setEnabled(!cockos->isChecked());
            photoStatus->setText(service->avatarStatus());
            retry->setEnabled(!cockos->isChecked() && pictures->isChecked() && service->canRetryPictures());
        };
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, &dialog, update);
        QObject::connect(cockos, &QCheckBox::toggled, &dialog, update);
        update();
        timer.start(500);
        auto* rooms = new QComboBox(&dialog);
        auto* source = new QLabel(&dialog);
        auto* advertised = new QLineEdit(&dialog);
        advertised->setReadOnly(true);
        auto* manual = new QLineEdit(&dialog);
        manual->setPlaceholderText(QObject::tr("Leave blank to use the directory stream"));
        auto* test = new QPushButton(QObject::tr("Test URL"), &dialog);
        auto* reset = new QPushButton(QObject::tr("Reset URL"), &dialog);
        auto* hint = new QLabel(&dialog);
        hint->setWordWrap(true);
        hint->setTextFormat(Qt::PlainText);
        form->addRow(QObject::tr("Listen room"), rooms);
        form->addRow(source, advertised);
        form->addRow(QObject::tr("Custom MP3 URL"), manual);
        form->addRow(reset, test);
        form->addRow(hint);
        auto* probe = new ListenUrlCheck(hint, test);
        auto urls = window->property("vst3ListenUrls").toMap();
        auto populate = [=,&urls] {
            const QString key = rooms->count() ? rooms->currentText() : selected;
            QSignalBlocker block(rooms);
            rooms->clear();
            for (const auto& room : service->cachedPublicRooms()) {
                rooms->addItem(room.getUniqueName().toLower(), room.getStreamUrl());
                rooms->setItemData(rooms->count()-1, room.hasCachedStream(), Qt::UserRole+1);
            }
            for (const auto& id : urls.keys())
                if (rooms->findText(id) < 0) rooms->addItem(id);
            rooms->setCurrentIndex(qMax(0, rooms->findText(key)));
        };
        auto show = [=,&urls] {
            probe->cancel();
            hint->clear();
            source->setText(rooms->currentData(Qt::UserRole+1).toBool() ? QObject::tr("Saved Ninbot URL") : QObject::tr("Directory URL"));
            advertised->setText(rooms->currentData().toString());
            manual->setText(urls.value(rooms->currentText()).toString());
            manual->setEnabled(rooms->count() > 0);
            reset->setEnabled(manual->isEnabled());
            test->setEnabled(!manual->text().isEmpty() || !advertised->text().isEmpty());
        };
        populate();
        show();
        QObject::connect(service, &login::LoginService::roomsListAvailable, &dialog, [=] { populate(); show(); });
        QObject::connect(rooms, QOverload<int>::of(&QComboBox::currentIndexChanged), &dialog, show);
        QObject::connect(manual, &QLineEdit::textEdited, &dialog, [=,&urls](const QString& text) {
            probe->cancel();
            hint->clear();
            if (text.trimmed().isEmpty()) urls.remove(rooms->currentText());
            else urls.insert(rooms->currentText(), text.trimmed());
        });
        QObject::connect(reset, &QPushButton::clicked, &dialog, [=,&urls] { urls.remove(rooms->currentText()); show(); });
        QObject::connect(test, &QPushButton::clicked, &dialog, [=] {
            probe->start(manual->text().trimmed().isEmpty() ? advertised->text() : manual->text());
        });
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
        form->addRow(buttons);
        QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
            for (auto it = urls.cbegin(); it != urls.cend(); ++it) {
                if (!validListenUrl(QUrl(it.value().toString(), QUrl::StrictMode))) {
                    rooms->setCurrentText(it.key());
                    hint->setText(QObject::tr("Enter an HTTP or HTTPS URL without credentials."));
                    return;
                }
            }
            dialog.accept();
        });
        if (dialog.exec() != QDialog::Accepted) return;
        DirectorySettings saved;
        saved.setValue("cockosOnly", cockos->isChecked());
        saved.setValue("pictures", pictures->isChecked());
        saved.setValue("listenUrls", urls);
        saved.setValue("showMapCountries", countries->isChecked());
        window->setProperty("showMapCountries", countries->isChecked());
        service->setCockosOnlyForSession(cockos->isChecked());
        service->setProfilePicturesEnabled(pictures->isChecked());
        window->setProperty("vst3ListenUrls", urls);
        window->restoreCachedPublicRooms();
    });
}
}
