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

inline void installDirectory(MainWindow* window, QMenu* menu, QAction* audio, login::LoginService* service)
{
    DirectorySettings settings;
    service->setCockosOnlyForSession(settings.value("cockosOnly", false).toBool());
    service->setProfilePicturesEnabled(settings.value("pictures", false).toBool());
    window->setProperty("vst3ListenUrls", settings.value("listenUrls").toMap());
    window->setProperty("showMapCountries", settings.value("showMapCountries", true).toBool());
    auto* edit = new QAction(QObject::tr("Interface..."), menu);
    const auto actions = menu->actions();
    menu->insertAction(actions.value(actions.indexOf(audio) + 1), edit);
    edit->setObjectName("vst3EditListenUrl");
    edit->setProperty("standaloneDirectory", true);
}

// Keep edits local until the main preferences dialog is accepted.
inline std::function<bool()> addDirectoryOptions(MainWindow* window, QDialog* prefs,
                                                QScrollArea* scroll, QVBoxLayout* layout)
{
    auto* service = window->getMainController()->getLoginService();
    auto* edit = window->findChild<QAction*>("vst3EditListenUrl");
    const auto selected = edit ? edit->data().toString() : QString();
    if (edit) edit->setData(QVariant());
    auto* panel = new QWidget;
    layout->addWidget(panel);
    // Theme the entire scroll page, including the video checkbox and unused space.
    auto* page = scroll->widget();
    page->setObjectName("standaloneDirectory");
    page->setAttribute(Qt::WA_StyledBackground);
    const auto c = listenColors(window->getMainController()->getTheme());
    page->setStyleSheet(QStringLiteral(
        "QWidget#standaloneDirectory { background: %1; color: %3; }"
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

    auto* form = new QFormLayout(panel);
    form->addRow(new QLabel(QObject::tr("<b>Room directory</b>"), panel));
    auto* status = new QLabel(panel);
    status->setTextFormat(Qt::PlainText);
    auto* refresh = new QPushButton(QObject::tr("Refresh room list"), panel);
    form->addRow(status, refresh);
    auto* cockos = new QCheckBox(QObject::tr("Use Cockos only"), panel);
    cockos->setChecked(service->cockosOnlyForSession());
    form->addRow(cockos);
    auto* help = new QLabel(QObject::tr("Automatic mode uses Ninbot first and falls back to Cockos. Cockos has no map photos."), panel);
    help->setWordWrap(true);
    form->addRow(help);
    auto* pictures = new QCheckBox(QObject::tr("Show Ninbot profile pictures on maps"), panel);
    pictures->setToolTip(QObject::tr("Hover over a musician's name on a Ninbot map to see their picture."));
    pictures->setChecked(service->profilePicturesEnabled());
    form->addRow(pictures);
    auto* countries = new QCheckBox(QObject::tr("Show country names when hovering over room maps"), panel);
    countries->setChecked(window->property("showMapCountries").toBool());
    form->addRow(countries);
    auto* photoStatus = new QLabel(panel);
    photoStatus->setTextFormat(Qt::PlainText);
    photoStatus->setWordWrap(true);
    auto* retry = new QPushButton(QObject::tr("Retry pictures"), panel);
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
    auto* timer = new QTimer(panel);
    QObject::connect(timer, &QTimer::timeout, panel, update);
    QObject::connect(cockos, &QCheckBox::toggled, panel, update);
    update();
    timer->start(500);
    QObject::connect(prefs, &QDialog::finished, timer, &QTimer::stop);
    form->addRow(new QLabel(QObject::tr("<b>Listen</b>"), panel));
    auto* rooms = new QComboBox(panel);
    auto* source = new QLabel(panel);
    auto* advertised = new QLineEdit(panel);
    advertised->setReadOnly(true);
    auto* manual = new QLineEdit(panel);
    manual->setPlaceholderText(QObject::tr("Leave blank to use the directory stream"));
    auto* test = new QPushButton(QObject::tr("Test URL"), panel);
    auto* reset = new QPushButton(QObject::tr("Reset URL"), panel);
    auto* hint = new QLabel(panel);
    hint->setWordWrap(true);
    hint->setTextFormat(Qt::PlainText);
    form->addRow(QObject::tr("Listen room"), rooms);
    form->addRow(source, advertised);
    form->addRow(QObject::tr("Custom MP3 URL"), manual);
    form->addRow(reset, test);
    form->addRow(hint);
    auto* probe = new ListenUrlCheck(hint, test);
    auto urls = QSharedPointer<QVariantMap>::create(window->property("vst3ListenUrls").toMap());
    auto populate = [=] {
        const QString key = rooms->count() ? rooms->currentText() : selected;
        QSignalBlocker block(rooms);
        rooms->clear();
        for (const auto& room : service->cachedPublicRooms()) {
            rooms->addItem(room.getUniqueName().toLower(), room.getStreamUrl());
            rooms->setItemData(rooms->count()-1, room.hasCachedStream(), Qt::UserRole+1);
        }
        for (const auto& id : urls->keys())
            if (rooms->findText(id) < 0) rooms->addItem(id);
        rooms->setCurrentIndex(qMax(0, rooms->findText(key)));
    };
    auto show = [=] {
        probe->cancel();
        hint->clear();
        source->setText(rooms->currentData(Qt::UserRole+1).toBool() ? QObject::tr("Saved Ninbot URL") : QObject::tr("Directory URL"));
        advertised->setText(rooms->currentData().toString());
        manual->setText(urls->value(rooms->currentText()).toString());
        manual->setEnabled(rooms->count() > 0);
        reset->setEnabled(manual->isEnabled());
        test->setEnabled(!manual->text().isEmpty() || !advertised->text().isEmpty());
    };
    populate();
    show();
    const auto updates = QObject::connect(service, &login::LoginService::roomsListAvailable, panel, [=] { populate(); show(); });
    QObject::connect(prefs, &QDialog::finished, panel, [updates, probe] {
        QObject::disconnect(updates);
        probe->cancel();
    });
    QObject::connect(rooms, QOverload<int>::of(&QComboBox::currentIndexChanged), panel, show);
    QObject::connect(manual, &QLineEdit::textEdited, panel, [=](const QString& text) {
        probe->cancel();
        hint->clear();
        if (text.trimmed().isEmpty()) urls->remove(rooms->currentText());
        else urls->insert(rooms->currentText(), text.trimmed());
    });
    QObject::connect(reset, &QPushButton::clicked, panel, [=] { urls->remove(rooms->currentText()); show(); });
    QObject::connect(test, &QPushButton::clicked, panel, [=] {
        probe->start(manual->text().trimmed().isEmpty() ? advertised->text() : manual->text());
    });
    if (!selected.isEmpty())
        QTimer::singleShot(0, manual, [=] { manual->setFocus(); scroll->ensureWidgetVisible(manual); });
    QObject::connect(prefs, &QDialog::accepted, panel, [=] {
        if (cockos->isChecked() == service->cockosOnlyForSession()
            && pictures->isChecked() == service->profilePicturesEnabled()
            && countries->isChecked() == window->property("showMapCountries").toBool()
            && *urls == window->property("vst3ListenUrls").toMap())
            return;
        DirectorySettings saved;
        saved.setValue("cockosOnly", cockos->isChecked());
        saved.setValue("pictures", pictures->isChecked());
        saved.setValue("listenUrls", *urls);
        saved.setValue("showMapCountries", countries->isChecked());
        window->setProperty("showMapCountries", countries->isChecked());
        service->setCockosOnlyForSession(cockos->isChecked());
        service->setProfilePicturesEnabled(pictures->isChecked());
        window->setProperty("vst3ListenUrls", *urls);
        window->restoreCachedPublicRooms();
    });
    return [=] {
        for (auto it = urls->cbegin(); it != urls->cend(); ++it) {
            if (!validListenUrl(QUrl(it.value().toString(), QUrl::StrictMode))) {
                rooms->setCurrentText(it.key());
                hint->setText(QObject::tr("Enter an HTTP or HTTPS URL without credentials."));
                manual->setFocus();
                scroll->ensureWidgetVisible(hint);
                return false;
            }
        }
        return true;
    };
}
}
