#include "LoginService.h"
#include <QSettings>
#include "natmap.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QUrlQuery>
#include <QNetworkAccessManager>
#include <QTimer>
#include <QBuffer>
#include <QImageReader>
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include <QRegularExpression>
#include <QSet>
#include <QDebug>
#include <QApplication>
#include "ninjam/client/ServerInfo.h"
#include "ninjam/client/Service.h"
#include "log/Logging.h"
#include "Configurator.h" // just to use VERSION
#include "Version.h"
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <winhttp.h>
#include <QElapsedTimer>
#ifdef _MSC_VER
#pragma comment(lib, "winhttp.lib")
#endif
#endif

using login::LoginService;
using login::UserInfo;
using login::RoomInfo;

const QString LoginService::LOGIN_SERVER_URL = "http://ninbot.com/app/servers.php";
const QString LoginService::VERSION_SERVER_URL = "http://jamtaba2.appspot.com/version";

UserInfo::UserInfo(const QString &name, const QString &ip, const QString &countryName, const QString &countryCode, float latitude, float longitude) :
    name(name),
    ip(ip)
{
    location.latitude = latitude;
    location.longitude = longitude;
    location.countryCode = countryCode;
    location.countryName = countryName;
}

RoomInfo::RoomInfo(const QString &roomName, int roomPort,
                   int maxUsers, const QList<UserInfo> &users, int maxChannels, int bpi, int bpm, const QString &streamUrl) :
    name(roomName),
    port(roomPort),
    maxUsers(maxUsers),
    maxChannels(maxChannels),
    users(users),
    bpi(bpi),
    bpm(bpm),
    streamUrl(streamUrl),
    isPrivate(false)
{
    //
}

RoomInfo::RoomInfo(const QString &roomName, int roomPort, int maxUsers, int maxChannels) :
    RoomInfo(roomName, roomPort, maxUsers, QList<login::UserInfo>(), maxChannels, 0, 0, "")
{
    isPrivate = true;
}

void RoomInfo::setPreferredUserCredentials(const QString userName, const QString userPass)
{
    userCredentials.name = userName;
    userCredentials.pass = userPass;
}

bool RoomInfo::hasPreferredUserCredentials() const
{
    return !userCredentials.name.isEmpty();
}

QString RoomInfo::getUniqueName() const {
    return QString("%1:%2")
            .arg(getName())
            .arg(QString::number(getPort()));
}

int RoomInfo::getNonBotUsersCount() const
{
    int nonBots = 0;
    for (const UserInfo &userInfo : users) {
        if (!ninjam::client::Service::isBotName(userInfo.getName()))
            nonBots++;
    }
    return nonBots;
}

bool RoomInfo::isEmpty() const
{
    return activityCount() == 0;
}

// +++++++++++++++++++++++++++++++++++++++++++++++++++++

LoginService::LoginService(QObject *parent) :
    QObject(parent),
    httpClient(this),
    refreshTimer(new QTimer(this))
{
    connect(refreshTimer, &QTimer::timeout, this, [this] {
        refreshTimer->start(directoryPeriod());
        if (!roomRequest)
            requestRooms(Directory::Ninbot);
    });
#ifdef JT_VST3_DEFER_DIRECTORY
    // Wait for the editor to restore preferences and return to the UI event loop.
    retryStartupNinbot = true;
#else
    startRoomDirectory();
#endif

    auto* version = httpClient.get(QNetworkRequest(QUrl(VERSION_SERVER_URL)));
    connect(version, &QNetworkReply::finished, this, [this, version] {
        version->deleteLater();
        if (version->error() != QNetworkReply::NoError) return;
        const auto root = QJsonDocument::fromJson(version->readAll()).object();
        if (root.contains("version")) handleVersionJson(root);
    });
}

QString LoginService::directoryStatus() const
{
    if (roomRequest) return tr("Refreshing room list...");
    if (!lastListReceived.isValid()) return tr("No public room list received yet.");
    const auto received = tr("%1 list received at %2").arg(lastListSource, lastListReceived.toString("HH:mm:ss"));
    return lastRefreshFailed ? tr("Refresh failed. %1").arg(received) : received;
}

void LoginService::startRoomDirectory()
{
    if (directoryStarted) return;
    directoryStarted = true;
    if (roomRefreshPaused || roomRequest) return;
    refreshTimer->start(directoryPeriod());
    requestRooms(Directory::Ninbot);
}

void LoginService::setRoomRefreshPaused(bool paused)
{
    if (roomRefreshPaused == paused) return;
    roomRefreshPaused = paused;
    if (!directoryStarted) return;
    if (paused) {
        refreshTimer->stop();
        auto* previous = roomRequest;
        roomRequest = nullptr;
        if (previous) previous->abort();
    } else {
        refreshTimer->start(directoryPeriod());
        // Refresh once on leaving a room, unless a manual refresh is still running.
        if (!roomRequest)
            requestRooms(Directory::Ninbot);
    }
}

void LoginService::refreshRoomList()
{
    if (roomRequest) return;
    directoryStarted = true;
    retryStartupNinbot = false;
    if (!roomRefreshPaused) refreshTimer->start(directoryPeriod());
    requestRooms(Directory::Ninbot, true);
}

void LoginService::setCockosOnlyForSession(bool enabled)
{
    if (enabled == skipNinbot) return;
    skipNinbot = enabled;
    if (enabled) retryStartupNinbot = false;
    noticePending = false;
    retryAfterManual = !enabled && usingFallback;
    auto* previous = roomRequest;
    roomRequest = nullptr; // abort() can emit finished synchronously.
    if (previous) previous->abort();
    if (!directoryStarted || roomRefreshPaused) return;
    refreshTimer->start(directoryPeriod());
    requestRooms(Directory::Ninbot);
}

void LoginService::requestRooms(Directory source, bool manual)
{
    if (roomRefreshPaused && !manual) return;
    if (source == Directory::Ninbot && skipNinbot) source = Directory::CockosText;
    if (source == Directory::CockosText && (!usingFallback || retryAfterManual)) {
        usingFallback = true;
        retryAfterManual = false;
        noticePending = !skipNinbot;
        if (!roomRefreshPaused) refreshTimer->start(directoryPeriod());
        emit directoryFallbackChanged(true);
    }
    QString url = LOGIN_SERVER_URL;
    if (source == Directory::CockosText)
        url = QStringLiteral("http://autosong.ninjam.com/serverlist.php");
    else if (source == Directory::CockosHtml)
        url = QStringLiteral("http://autosong.ninjam.com/server-list.php");

    auto* reply = httpClient.get(QNetworkRequest(QUrl(url)));
    roomRequest = reply;
    reply->setReadBufferSize(1048577);
    connect(reply, &QNetworkReply::readyRead, reply, [reply] {
        if (reply->bytesAvailable() > 1048576) reply->abort();
    });
    QTimer::singleShot(8000, reply, [reply] {
        if (reply->isRunning()) reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, source, reply, manual] {
        reply->deleteLater();
        if (reply != roomRequest) return;
        roomRequest = nullptr;
        QList<RoomInfo> rooms;
        if (reply->error() == QNetworkReply::NoError &&
            reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200 &&
            reply->bytesAvailable() <= 1048576)
            rooms = parseRooms(source, reply->readAll());

        // A stalled host can deliver the timeout before a pending network reply.
        // Require a second failed request before announcing a startup outage.
        if (source == Directory::Ninbot && retryStartupNinbot) {
            retryStartupNinbot = false;
            if (rooms.isEmpty()) {
                refreshTimer->start(3000);
                return;
            }
        }
        if (rooms.isEmpty() && source != Directory::CockosHtml) {
            requestRooms(source == Directory::Ninbot ? Directory::CockosText : Directory::CockosHtml, manual);
            return;
        }
        lastRefreshFailed = rooms.isEmpty();
        if (lastRefreshFailed) return; // Keep the last good list during a total outage.
        lastListReceived = QDateTime::currentDateTime();
        lastListSource = source == Directory::Ninbot ? QStringLiteral("Ninbot") : QStringLiteral("Cockos");
        if (source == Directory::Ninbot && usingFallback) {
            usingFallback = false;
            retryAfterManual = false;
            noticePending = false;
            if (!roomRefreshPaused) refreshTimer->start(directoryPeriod());
            emit directoryFallbackChanged(false);
        }
        // Only the Ninbot directory can populate the local stream cache.
        // Cockos lookups are local, and never trigger network probes.
        QSettings links(QSettings::IniFormat, QSettings::UserScope,
                        QStringLiteral("JamTaba Revival"), QStringLiteral("ListenCache"));
        links.setFallbacksEnabled(false);
        auto streams = links.value("streams").toMap();
        bool dirty = false;
        for (auto &room : rooms) {
            if (room.isPrivateServer()) continue;
            const auto key = room.getUniqueName().toLower();
            const auto value = (source == Directory::Ninbot ? room.getStreamUrl() : streams.value(key).toString()).trimmed();
            if (value.isEmpty() || value.size() > 4096) continue;
            const QUrl link(value);
            if (!link.isValid() || link.host().isEmpty() || !link.userInfo().isEmpty() ||
                link.port() == 0 || (link.scheme() != "http" && link.scheme() != "https")) continue;
            if (source != Directory::Ninbot) {
                room.setCachedStream(value);
            } else if (streams.value(key).toString() != value) {
                if (streams.size() >= 1024 && !streams.contains(key)) streams.erase(streams.begin());
                streams.insert(key, value);
                dirty = true;
            }
        }
        if (dirty) links.setValue("streams", streams);
        lastPublicRooms = rooms;
        if (source == Directory::Ninbot) {
            lastAvatarError.clear();
            QSet<QString> active;
            for (const auto &room : rooms)
                for (const auto &user : room.getUsers())
                    if (!user.avatarPath.isEmpty()) active.insert(user.avatarPath);
            for (const auto &path : thumbnails.keys())
                if (!active.contains(path) || thumbnails.value(path).isNull()) thumbnails.remove(path);
            fetchAvatars();
        }
        emit roomsListAvailable(rooms);
    });
}

QList<RoomInfo> LoginService::parseRooms(Directory source, const QByteArray &data)
{
    QList<RoomInfo> rooms;
    QSet<QString> seen;
    static const QRegularExpression endpoint(QStringLiteral(
        R"rx(\A((?:[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?\.)+[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?):([0-9]{1,5})\z)rx"));
    auto append = [&](const QString &address, const QJsonObject &json) {
        if (address.size() > 259 || rooms.size() >= 512) return;
        const auto match = endpoint.match(address);
        if (!match.hasMatch()) return;
        const int port = match.captured(2).toInt();
        const auto host = match.captured(1);
        const auto key = host.toLower() + ":" + QString::number(port);
        if (port < 1 || port > 65535 || seen.contains(key)) return;
        seen.insert(key);
        if (source == Directory::Ninbot)
            rooms.append(buildRoomInfoFromJson(json));
        else
            // Public room with unknown capacity. No synthetic users, map or stream.
            rooms.append(RoomInfo(host, port, -1, QList<UserInfo>(), 0, 0, 0, QString()));
    };
    if (source == Directory::Ninbot) {
        const auto servers = QJsonDocument::fromJson(data).object()["servers"].toArray();
        for (const auto &server : servers) {
            const auto json = server.toObject();
            append(json["name"].toString(), json);
        }
        return rooms;
    }
    if (source == Directory::CockosText && !data.trimmed().endsWith("END")) return rooms;
    static const QRegularExpression record(QStringLiteral(R"rx(^SERVER\s+"([^"]+)"(?:\s|$))rx"));
    static const QRegularExpression header(QStringLiteral(R"rx(^(?:</ul>)?([^\s<>]+)\s+<font\b)rx"),
                                           QRegularExpression::CaseInsensitiveOption);
    for (const auto &raw : data.split('\n')) {
        const auto line = QString::fromUtf8(raw).trimmed();
        if (source == Directory::CockosText && line == "END") break;
        if (source == Directory::CockosHtml && !line.contains("query time was")) continue;
        const auto match = (source == Directory::CockosText ? record : header).match(line);
        if (!match.hasMatch()) continue;
        const int before = rooms.size();
        append(match.captured(1), QJsonObject());
        if (rooms.size() == before || source != Directory::CockosText) continue;
        static const QRegularExpression details(QStringLiteral(
            R"rx(^SERVER\s+"[^"]+"\s+"([0-9]{1,3}) BPM/([0-9]{1,3})"\s+"([0-9]{1,3})/([0-9]{1,3}):([^"]*)"$)rx"));
        const auto info = details.match(line);
        if (!info.hasMatch()) continue;
        const int count = info.captured(3).toInt(), capacity = info.captured(4).toInt();
        const auto names = info.captured(5).split(',');
        if (count > capacity || (count && names.size() != count)) continue;
        RoomInfo summary(rooms.last().getName(), rooms.last().getPort(), -1, QList<UserInfo>(), 0,
                         info.captured(2).toInt(), info.captured(1).toInt(), QString());
        summary.cockosCapacity = capacity;
        if (count) {
            for (const auto &name : names) {
                if (ninjam::client::Service::isBotName(name)) --summary.cockosCapacity;
                else summary.cockosPlayers.append(name.trimmed());
            }
        }
        rooms.last() = summary;
    }
    return rooms;
}

static QImage decodeAvatar(QByteArray bytes)
{
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    const auto format = reader.format();
    if (format != "png" && format != "jpeg") return {};
    const auto size = reader.size();
    if (size.isEmpty() || size.width() > 4096 || size.height() > 4096 ||
        size.width() * size.height() > 8000000) return {};
    reader.setAutoTransform(true);
    reader.setScaledSize(size.scaled(96, 96, Qt::KeepAspectRatio));
    const auto image = reader.read();
    if (image.isNull()) return {};
    const int side = qMin(image.width(), image.height());
    return image.copy((image.width()-side)/2, (image.height()-side)/2, side, side)
        .scaled(80, 80, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

bool LoginService::canRetryPictures() const
{
    if (!picturesEnabled || usingFallback || skipNinbot || !pendingAvatars.isEmpty()) return false;
    for (const auto& image : thumbnails)
        if (image.isNull()) return true;
    return false;
}

void LoginService::retryPictures()
{
    if (!canRetryPictures()) return;
    for (const auto& path : thumbnails.keys())
        if (thumbnails.value(path).isNull()) thumbnails.remove(path);
    lastAvatarError.clear();
    fetchAvatars();
}

QString LoginService::avatarStatus() const
{
    if (usingFallback) return tr("Cockos has no profile pictures. Enable Ninbot to see photos.");
    if (!picturesEnabled) return tr("Profile pictures are off.");
    if (lastPublicRooms.isEmpty()) return tr("Waiting for the Ninbot room list.");
    QSet<QString> paths;
    for (const auto &room : lastPublicRooms)
        for (const auto &user : room.getUsers())
            if (!user.avatarPath.isEmpty()) paths.insert(user.avatarPath);
    if (paths.isEmpty()) return tr("No picture links in the current list.");
    int loaded = 0;
    for (const auto &path : paths)
        if (!avatar(path).isNull()) ++loaded;
    QString status = tr("Pictures loaded: %1 / %2").arg(loaded).arg(paths.size());
    if (!pendingAvatars.isEmpty()) status += tr(" (loading)");
    if (loaded < paths.size() && !lastAvatarError.isEmpty()) status += " - " + lastAvatarError;
    return status;
}

LoginService::~LoginService()
{
#ifdef Q_OS_WIN
    cancelPhotos->store(true);
    photoPool.waitForDone();
#endif
}

#ifdef Q_OS_WIN
namespace {
struct PhotoResult {
    QImage image;
    QString error;
};
struct PhotoHandle {
    HINTERNET handle;
    explicit PhotoHandle(HINTERNET value) : handle(value) {}
    PhotoHandle(const PhotoHandle&) = delete;
    PhotoHandle& operator=(const PhotoHandle&) = delete;
    ~PhotoHandle() { if (handle) WinHttpCloseHandle(handle); }
};

// Only the validated relative Ninbot avatar path reaches this worker.
// Keep normal Windows TLS validation and never follow a redirect.
PhotoResult downloadPhoto(const QString& path, const std::shared_ptr<std::atomic_bool>& cancelled)
{
    auto failure = [] {
        const DWORD code = GetLastError();
        return PhotoResult{QImage(), QObject::tr("Windows HTTPS error %1").arg(qulonglong(code))};
    };
    QElapsedTimer elapsed;
    elapsed.start();
    if (cancelled->load()) return {};
    PhotoHandle session(WinHttpOpen(L"JamTaba/1.2", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                   WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session.handle || !WinHttpSetTimeouts(session.handle, 2000, 3000, 3000, 3000)) return failure();
    PhotoHandle server(WinHttpConnect(session.handle, L"ninbot.com", INTERNET_DEFAULT_HTTPS_PORT, 0));
    if (!server.handle) return failure();
    const auto target = (QStringLiteral("/") + path).toStdWString();
    PhotoHandle request(WinHttpOpenRequest(server.handle, L"GET", target.c_str(), nullptr,
                                         WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
    if (!request.handle) return failure();
    DWORD disabled = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    if (!WinHttpSetOption(request.handle, WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled)))
        return failure();
    if (cancelled->load()) return {};
    if (!WinHttpSendRequest(request.handle, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                            WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.handle, nullptr)) return failure();
    DWORD status = 0, size = sizeof(status);
    if (!WinHttpQueryHeaders(request.handle, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX))
        return failure();
    if (status != 200) return {QImage(), QObject::tr("HTTP %1").arg(qulonglong(status))};
    QByteArray bytes;
    char block[16384];
    while (!cancelled->load()) {
        if (elapsed.elapsed() >= 8000) return {QImage(), QObject::tr("Picture download timed out")};
        DWORD received = 0;
        if (!WinHttpReadData(request.handle, block, sizeof(block), &received)) return failure();
        if (!received) break;
        if (bytes.size() + int(received) > 1048576)
            return {QImage(), QObject::tr("Picture exceeds 1 MiB")};
        bytes.append(block, int(received));
    }
    if (cancelled->load()) return {};
    const auto image = decodeAvatar(bytes);
    return {image, image.isNull() ? QObject::tr("Image decoding failed") : QString()};
}
}

void LoginService::fetchWindowsPhoto(const QString& path, unsigned generation)
{
    photoPool.setMaxThreadCount(2);
    auto* watcher = new QFutureWatcher<PhotoResult>(this);
    connect(watcher, &QFutureWatcher<PhotoResult>::finished, this, [this, watcher, path, generation] {
        watcher->deleteLater();
        if (generation != avatarGeneration) return;
        const auto result = watcher->result();
        pendingAvatars.remove(path);
        thumbnails.insert(path, result.image);
        if (result.image.isNull()) lastAvatarError = result.error;
        else emit avatarReady(path);
        fetchAvatars();
    });
    const auto cancel = cancelPhotos;
    watcher->setFuture(QtConcurrent::run(&photoPool, [path, cancel] {
        return downloadPhoto(path, cancel);
    }));
}
#endif

void LoginService::setProfilePicturesEnabled(bool enabled)
{
    if (picturesEnabled == enabled) return;
    picturesEnabled = enabled;
    lastAvatarError.clear();
    ++avatarGeneration;
    if (!enabled) {
#ifdef Q_OS_WIN
        cancelPhotos->store(true);
        cancelPhotos = std::make_shared<std::atomic_bool>(false);
#endif
        thumbnails.clear();
        pendingAvatars.clear();
        const auto requests = avatarRequests;
        for (auto* reply : requests) reply->abort();
    }
    emit profilePicturesChanged();
    if (enabled) fetchAvatars();
}

void LoginService::fetchAvatars()
{
    if (!picturesEnabled || usingFallback) return;
    const auto generation = avatarGeneration;
    // Bound both memory and the number of concurrent transfers/decodes.
    for (const auto &room : lastPublicRooms) {
        for (const auto &user : room.getUsers()) {
            if (pendingAvatars.size() >= 2) return;
            const auto path = user.avatarPath;
            if (path.isEmpty() || thumbnails.contains(path) || pendingAvatars.contains(path)) continue;
            if (thumbnails.size() + pendingAvatars.size() >= 128) return;
            pendingAvatars.insert(path);
            QNetworkRequest request(QUrl("https://ninbot.com/" + path));
            request.setRawHeader("User-Agent", "JamTaba/1.2");
            request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
            request.setMaximumRedirectsAllowed(2);
            auto* reply = httpClient.get(request);
            avatarRequests.insert(reply);
            reply->setReadBufferSize(1048577);
            connect(reply, &QNetworkReply::readyRead, reply, [reply] {
                if (reply->bytesAvailable() > 1048576) reply->abort();
            });
            QTimer::singleShot(8000, reply, [reply] { if (reply->isRunning()) reply->abort(); });
            connect(reply, &QNetworkReply::finished, this, [this, path, reply, generation] {
                avatarRequests.remove(reply);
                reply->deleteLater();
                if (generation != avatarGeneration) return;
#ifdef Q_OS_WIN
                if (reply->error() == QNetworkReply::ProtocolUnknownError && !usingFallback && !skipNinbot) {
                    fetchWindowsPhoto(path, generation);
                    return;
                }
#endif
                QByteArray data;
                if (reply->error() == QNetworkReply::NoError &&
                    reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200 &&
                    reply->bytesAvailable() <= 1048576)
                    data = reply->readAll();
                if (data.isEmpty()) {
                    lastAvatarError = tr("%1 (HTTP %2)").arg(reply->errorString().left(90))
                        .arg(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt());
                    pendingAvatars.remove(path);
                    thumbnails.insert(path, QImage());
                    fetchAvatars();
                    return;
                }
                auto* watcher = new QFutureWatcher<QImage>(this);
                connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, watcher, path, generation] {
                    const auto image = watcher->result();
                    watcher->deleteLater();
                    if (generation != avatarGeneration) return;
                    pendingAvatars.remove(path);
                    thumbnails.insert(path, image);
                    if (!image.isNull()) emit avatarReady(path);
                    else lastAvatarError = tr("Image decoding failed");
                    fetchAvatars();
                });
                watcher->setFuture(QtConcurrent::run(decodeAvatar, data));
            });
        }
    }
}

void LoginService::handleVersionJson(const QJsonObject &root)
{
    auto versionTag = root.contains("version") ? root["version"].toString() : "error";
    auto versionDetails = root.contains("details") ? root["details"].toString() : "error";
    auto publicationDate = root.contains("published_at") ? root["published_at"].toString() : "";

    auto currentVersion = loginserver::Version::fromString(VERSION);
    auto latestVersion = loginserver::Version::fromString(versionTag);

    if (latestVersion.isNewerThan(currentVersion))
        emit newVersionAvailableForDownload(versionTag, publicationDate, versionDetails);

}

int getServerPort(const QString &serverName) {
    auto port = 2049;
    auto index = serverName.lastIndexOf(":");

    if (index) {
        return serverName.right(serverName.size() - (index + 1)).toInt();
    }

    return port;
}

QString getServerName(const QString &serverText) {
    auto index = serverText.lastIndexOf(":");

    if (index) {
        return serverText.left(index);
    }

    return serverText;
}

int getServerGuessedMaxUsers(const QString &serverName, int serverPort) {
    if (serverName.contains("discordonlinejammingcentral"))
        return 10;

    if (serverName.contains("ninbot") && serverPort == 2051)
        return 16;

    if (serverName.contains("musicorner") || serverName.contains("cockos"))
        return 4;

    return 8;
}

RoomInfo LoginService::buildRoomInfoFromJson(const QJsonObject &jsonObject)
{
    auto serverNameText = jsonObject.contains("name") ? jsonObject["name"].toString() : QString("Error");
    auto name =  getServerName(serverNameText);
    int port = getServerPort(serverNameText);
    // The directory sends counts as strings or numbers. user_count can be
    // stale and cannot tell us how many musicians are in the users array.
    const int advertised = jsonObject.value("user_max").toVariant().toInt();
    const int limit = jsonObject.value("user_limit").toVariant().toInt();
    int maxUsers = advertised > 0 ? advertised :
                   limit > 0 ? limit : getServerGuessedMaxUsers(name, port);
    auto streamLink = jsonObject.contains("stream") ? jsonObject["stream"].toString() : QString("");
    int bpi = jsonObject.contains("bpi") ? jsonObject["bpi"].toString().toInt() : 16;
    int bpm = jsonObject.contains("bpm") ? jsonObject["bpm"].toString().toInt() : 120;

    auto usersArray = jsonObject.contains("users") ? jsonObject["users"].toArray() : QJsonArray();
    QList<UserInfo> users;
    bool listedBot = false;
    for (int i = 0; i < usersArray.size(); ++i) {
        auto userObject = usersArray[i].toObject();
        auto userName = userObject.contains("name") ? userObject["name"].toString() : QString("Error");
        listedBot = listedBot || ninjam::client::Service::isBotName(userName);
        auto userIp = userObject.contains("ip") ? userObject["ip"].toString() : QString("Error");
        float latitude = userObject.contains("lat") ? userObject["lat"].toString().toFloat() : 0;
        float longitude = userObject.contains("lon") ? userObject["lon"].toString().toFloat() : 0;
        auto countryName = userObject.contains("country") ? userObject["country"].toString() : QString("");
        auto countryCode = userObject.contains("co") ? userObject["co"].toString() : QString("");
        users.append(login::UserInfo(userName, userIp, countryName, countryCode, latitude, longitude));
        const auto path = userObject["avatar"].toString();
        // The directory uses HTTP. Only accept relative image paths on Ninbot.
        static const QRegularExpression allowed(QStringLiteral(
            R"rx(\Afiles/(?:pictures/|users/[A-Za-z0-9_ .-]+/uploads/)[A-Za-z0-9_ .()~-]+\.(?:png|jpe?g)\z)rx"),
            QRegularExpression::CaseInsensitiveOption);
        if (path.size() <= 300 && !path.contains("..") && allowed.match(path).hasMatch())
            users.last().avatarPath = path;
    }
    // Ninbot omits the resident bot from these rosters but includes it in
    // user_max. Cockos lists the bot explicitly and has its own parser.
    const auto host = name.toLower();
    const bool residentBot =
        (host == "ninbot.com" && port >= 2049 && port <= 2054) ||
        (host == "ninbot.rootsociety.nl" && port == 8001) ||
        (host == "ninjamer.com" && port >= 2049 && port <= 2052) ||
        host.contains("discordonlinejammingcentral") || host.contains("mutant");
    // Listed bots already occupy a slot in isFull() and are deducted by
    // JamRoomViewPanel. A lower user_limit may already exclude the bot.
    if (residentBot && !listedBot && (advertised > 0 || limit <= 0))
        --maxUsers;
    if (limit > 0 && !listedBot)
        maxUsers = qMin(maxUsers, limit);

    return RoomInfo(name, port, maxUsers, users, 0, bpi, bpm, streamLink);
}
