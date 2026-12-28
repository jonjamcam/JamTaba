#ifndef LOGIN_SERVICE_H
#define LOGIN_SERVICE_H

#include <QObject>
#include "ProfileAvatar.h"
#include <QDateTime>
#ifdef Q_OS_WIN
#include <QThreadPool>
#include <atomic>
#include <memory>
#endif
#include <QStringList>
#include <QHash>
#include <QSet>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include "ninjam/client/ServerInfo.h"

class NatMap;
class QTimer;

namespace login {

struct Location {
    float latitude = 0;
    float longitude = 0;
    QString countryName;
    QString countryCode;
};

class UserInfo
{

public:
    UserInfo(const QString &name, const QString &ip, const QString &countryName, const QString &countryCode, float latitude, float longitude);
    QString avatarPath;
    inline QString getIp() const { return ip; }
    inline QString getName() const { return name; }
    inline Location getLocation() const { return location; }

private:
    QString name;
    QString ip;
    Location location;
};

// +++++++++++++++++++++++++++++++++++++++++++++++++++

enum class RoomTYPE {
    NINJAM, REALTIME
};


class RoomInfo
{

public:
    RoomInfo(const QString &roomName, int roomPort, int maxUsers,
             const QList<UserInfo> &users, int maxChannels, int bpi, int bpm, const QString &streamUrl);

    RoomInfo(const QString &roomName, int roomPort, int maxUsers, int maxChannels = 0);

    QString getName() const;

    bool isEmpty() const;
    bool isFull() const;
    bool isPrivateServer() const { return isPrivate; }

    int getPort() const;

    QList<UserInfo> getUsers() const;

    bool hasStream() const;
    void setListenOverride(const QString &url) { streamUrl = url; manualStream = true; }
    void setCachedStream(const QString &url) { streamUrl = url; cachedStream = true; }
    bool hasCachedStream() const { return cachedStream && !manualStream; }
    bool hasListenOverride() const { return manualStream; }
    QString getStreamUrl() const;

    int getMaxChannels() const;

    int getNonBotUsersCount() const;
    // Cockos supplies names without locations. Keep them separate from map users.
    int cockosCapacity = -1;
    QStringList cockosPlayers;
    int activityCount() const { return cockosCapacity >= 0 ? cockosPlayers.size() : getNonBotUsersCount(); }
    int getMaxUsers() const;

    int getBpm() const;
    int getBpi() const;

    QString getUniqueName() const;

    void setPreferredUserCredentials(const QString userName, const QString userPass = QString());

    bool hasPreferredUserCredentials() const;

    QString getPreferredUserName() const { return userCredentials.name; }
    QString getPreferredUserPass() const { return userCredentials.pass; }

protected:

    QString name;

    int port;

    int maxUsers;
    int maxChannels;

    QList<UserInfo> users;

    QString streamUrl;
    bool manualStream = false;
    bool cachedStream = false;

    int bpi;
    int bpm;

    struct UserCredentials {
        QString name;
        QString pass;
    };

    UserCredentials userCredentials;

    bool isPrivate;
};

inline bool RoomInfo::isFull() const
{
    return maxUsers >= 0 && users.size() >= maxUsers;
}

inline int RoomInfo::getPort() const
{
    return port;
}

inline QList<UserInfo> RoomInfo::getUsers() const
{
    return users;
}

inline bool RoomInfo::hasStream() const
{
    return !streamUrl.isEmpty();
}

inline QString RoomInfo::getStreamUrl() const
{
    return streamUrl;
}

inline int RoomInfo::getMaxChannels() const
{
    return maxChannels;
}

inline int RoomInfo::getMaxUsers() const
{
    return maxUsers;
}

inline int RoomInfo::getBpm() const
{
    return bpm;
}

inline int RoomInfo::getBpi() const
{
    return bpi;
}

inline QString RoomInfo::getName() const
{
    return name;
}

// +++++++++++++++++++++++++++++++++++++++++++++++++++

class LoginService : public QObject
{
    Q_OBJECT

public:

    explicit LoginService(QObject *parent = 0);
    ~LoginService() override;
    QList<RoomInfo> cachedPublicRooms() const { return lastPublicRooms; }

    void setProfilePicturesEnabled(bool enabled);
    QString avatarStatus() const;
    bool canRetryPictures() const;
    void retryPictures();
    bool profilePicturesEnabled() const { return picturesEnabled; }
    QImage avatar(const QString &path) const { return thumbnails.value(path).first; }
    ProfileAvatar mapAvatar(const QString &path) const { return thumbnails.value(path); }
    ProfileAvatar roomAvatar(const QString& roomKey, const QString& name) const {
        if (!picturesEnabled || name.isEmpty()) return {};
        for (const auto& room : lastPublicRooms) {
            if (room.getUniqueName().compare(roomKey, Qt::CaseInsensitive)) continue;
            QString path;
            int matches = 0;
            for (const auto& user : room.getUsers()) {
                if (user.getName() != name) continue;
                if (++matches > 1) return {};
                path = user.avatarPath;
            }
            if (!path.isEmpty()) return mapAvatar(path);
        }
        return {};
    }
    bool takeFallbackNotice() {
        if (!noticePending) return false;
        noticePending = false;
        return true;
    }
    bool cockosOnlyForSession() const { return skipNinbot; }
    void setCockosOnlyForSession(bool enabled);
    void startRoomDirectory();
    void refreshRoomList();
    void setInJamRoom(bool joined);
    QString directoryStatus() const;
    QString directoryStamp() const {
        if(!lastListReceived.isValid() || (inJamRoom && lastListSource=="Ninbot"))return QString();
        return lastListSource+" "+lastListReceived.toString("HH:mm:ss");
    }
    bool refreshingRooms() const { return roomRequest != nullptr; }

signals:
    void directoryStampChanged();
    void profilePicturesChanged();
    void avatarReady(const QString &path);
    void directoryFallbackChanged(bool active);
    void roomsListAvailable(const QList<login::RoomInfo> &publicRooms);
    void newVersionAvailableForDownload(const QString &newVersion, const QString &publicationDate, const QString &versionDetails);

private:

    QList<RoomInfo> lastPublicRooms;
    QNetworkAccessManager httpClient;
    static const QString LOGIN_SERVER_URL;
    static const QString VERSION_SERVER_URL;

    static const int REFRESH_PERIOD = 60000;
    static const int COCKOS_REFRESH_PERIOD = 30000;
    int directoryPeriod() const { return usingFallback && !skipNinbot ? COCKOS_REFRESH_PERIOD : REFRESH_PERIOD; }
    QTimer *refreshTimer;
    bool inJamRoom = false;
    bool automaticRefreshPaused() const { return inJamRoom && skipNinbot; }
    bool directoryStarted = false;
    bool retryStartupNinbot = false;

    enum class Directory { Ninbot, CockosText, CockosHtml };
    void requestRooms(Directory source, bool manual = false);
    QList<RoomInfo> parseRooms(Directory source, const QByteArray &data);
    QDateTime lastListReceived;
    QString lastListSource;
    bool lastRefreshFailed = false;
    bool usingFallback = false;
    bool noticePending = false;
    bool retryAfterManual = false;
    QHash<QString, ProfileAvatar> thumbnails;
    void cacheAvatar(const QString& path, ProfileAvatar image);
    QString lastAvatarError;
    bool picturesEnabled = false;
    unsigned avatarGeneration = 0;
    QSet<QNetworkReply*> avatarRequests;
    QSet<QString> pendingAvatars;
#ifdef Q_OS_WIN
    QThreadPool photoPool;
    std::shared_ptr<std::atomic_bool> cancelPhotos = std::make_shared<std::atomic_bool>(false);
    void fetchWindowsPhoto(const QString &path, unsigned generation);
#endif
    void fetchAvatars();
    bool skipNinbot = false;
    Directory pendingSource = Directory::Ninbot;
    QNetworkReply *roomRequest = nullptr;
    void handleVersionJson(const QJsonObject &root);

    RoomInfo buildRoomInfoFromJson(const QJsonObject &json);
};

} // namespace

#endif
