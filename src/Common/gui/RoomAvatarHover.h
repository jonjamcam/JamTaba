#pragma once

#include "loginserver/LoginService.h"
#include <QEvent>
#include <QLabel>
#include <QPointer>
#include <QTimer>
#include <functional>

// Only the name and flag trigger the preview. Parenting it to the group
// keeps it clipped to the musician even while scrolling or resizing.
class RoomAvatarHover final : public QObject
{
public:
    RoomAvatarHover(QWidget* group, QWidget* name, QWidget* flag,
                    std::function<login::ProfileAvatar()> lookup)
        : QObject(group), group(group), lookup(std::move(lookup))
    {
        group->installEventFilter(this);
        name->installEventFilter(this);
        if (flag) flag->installEventFilter(this);
        delay.setSingleShot(true);
        frameTimer.setSingleShot(true);
        connect(&delay, &QTimer::timeout, this, [this]{ refresh(); });
        connect(&frameTimer, &QTimer::timeout, this, [this] {
            if (index == avatar.extra.size()) {
                if (!loops) return;
                if (loops > 0) --loops;
                index = 0;
            } else ++index;
            display();
        });
    }

    void bind(login::LoginService* directory)
    {
        auto changed = [this] { if (inside && !delay.isActive()) refresh(); };
        connect(directory, &login::LoginService::avatarReady, this, changed);
        connect(directory, &login::LoginService::profilePicturesChanged, this, changed);
        connect(directory, &login::LoginService::roomsListAvailable, this, changed);
        connect(directory, &QObject::destroyed, this, [this]{ this->lookup = {}; clear(); });
    }

    ~RoomAvatarHover() override { delete photo.data(); }

private:
    QWidget* group;
    std::function<login::ProfileAvatar()> lookup;
    QPointer<QLabel> photo;
    QTimer delay, frameTimer;
    login::ProfileAvatar avatar;
    int index = 0, loops = 0;
    QPointer<QObject> inside;

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        switch (event->type()) {
        case QEvent::Enter:
            if (watched == group) break;
            inside = watched;
            delay.start(250);
            break;
        case QEvent::Hide:
        case QEvent::Leave:
            if (watched != group && watched != inside) break;
            inside.clear();
            delay.stop();
            clear();
            break;
        case QEvent::ToolTip:
            if (watched == inside && photo && photo->isVisible()) {
                event->accept();
                return true;
            }
            break;
        case QEvent::Resize:
            if (photo && photo->isVisible()) position();
            break;
        default: break;
        }
        return false;
    }

    void clear()
    {
        frameTimer.stop();
        avatar = {};
        if (photo) {
            photo->hide();
            photo->clear();
        }
    }

    void refresh()
    {
        if (!inside || !lookup || !group->isVisible()) return;
        const auto next = lookup();
        if (next.first.cacheKey() == avatar.first.cacheKey()) return;
        clear();
        if (next.isNull()) return;
        avatar = next;
        index = 0;
        loops = avatar.repeats;
        if (!photo) {
            photo = new QLabel(group);
            photo->setObjectName("roomAvatarPreview");
            photo->setAttribute(Qt::WA_TransparentForMouseEvents);
            photo->setScaledContents(true);
            photo->setAlignment(Qt::AlignCenter);
            photo->setStyleSheet("QLabel#roomAvatarPreview { background: #202020; border: 1px solid #888; padding: 0; }");
        }
        position();
        display();
        photo->show();
        photo->raise();
    }

    void position()
    {
        const auto bounds = group->contentsRect();
        const int side = qMin(82, qMin(bounds.width(), bounds.height()));
        photo->setFixedSize(side,side);
        photo->move(bounds.left() + (bounds.width()-side)/2, bounds.top());
    }

    void display()
    {
        if (!photo || !group->isVisible()) return;
        photo->setPixmap(QPixmap::fromImage(avatar.frame(index)));
        if (!avatar.extra.isEmpty() && (index < avatar.extra.size() || loops))
            frameTimer.start(avatar.delays.at(index));
    }
};
