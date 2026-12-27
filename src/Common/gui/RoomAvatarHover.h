#pragma once

#include "loginserver/LoginService.h"
#include <QEvent>
#include <QLabel>
#include <QPointer>
#include <QTimer>
#include <functional>

// One hover target per musician, including the header and all channel strips.
// Keep the preview inside the host window and out of its layout and hit testing.
class RoomAvatarHover final : public QObject
{
public:
    RoomAvatarHover(QWidget* group,
                    std::function<login::ProfileAvatar()> lookup)
        : QObject(group), group(group), lookup(std::move(lookup))
    {
        group->installEventFilter(this);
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
    bool inside = false;

    bool eventFilter(QObject*, QEvent* event) override
    {
        switch (event->type()) {
        case QEvent::Enter:
            inside = true;
            delay.start(250);
            break;
        case QEvent::Hide:
        case QEvent::Leave:
            inside = false;
            delay.stop();
            clear();
            break;
        case QEvent::Move:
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
            photo = new QLabel(group->window());
            photo->setObjectName("roomAvatarPreview");
            photo->setAttribute(Qt::WA_TransparentForMouseEvents);
            photo->setFixedSize(84,84);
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
        auto* host = group->window();
        const auto top = group->mapTo(host, QPoint());
        const int right = top.x() + group->width() + 4;
        const int maxX = qMax(0,host->width()-photo->width());
        const int x = right <= maxX ? right : top.x()-photo->width()-4;
        photo->move(qBound(0,x,maxX),qBound(0,top.y(),qMax(0,host->height()-photo->height())));
    }

    void display()
    {
        if (!photo || !group->isVisible()) return;
        photo->setPixmap(QPixmap::fromImage(avatar.frame(index)));
        if (!avatar.extra.isEmpty() && (index < avatar.extra.size() || loops))
            frameTimer.start(avatar.delays.at(index));
    }
};
