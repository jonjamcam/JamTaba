#pragma once
#include <QLabel>
#include <QPushButton>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QTimer>

static bool validListenUrl(const QUrl& url)
{
    return url.isValid() && !url.host().isEmpty() && url.userInfo().isEmpty() &&
           url.port() != 0 && (url.scheme() == "http" || url.scheme() == "https");
}

// A one-shot check, independent of playback and of the directory client.
class ListenUrlCheck final : public QObject {
    QNetworkAccessManager network;
    QPointer<QNetworkReply> active;
    QLabel* hint;
    QPushButton* button;
    QTimer timeout;
    void finish(const QString& message) {
        cancel();
        hint->setText(message);
    }
    void inspect(QNetworkReply* reply) {
        if (active != reply) return;
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (code >= 300 && code < 400)
            return finish(tr("Redirect received. Enter the direct stream URL."));
        if (code >= 400)
            return finish(tr("Server returned HTTP %1.").arg(code));
        if (reply->error() != QNetworkReply::NoError)
            return finish(tr("Connection failed. %1").arg(reply->errorString().left(100)));
        if (reply->bytesAvailable() && code >= 200 && code < 300) {
            const auto mime = reply->rawHeader("Content-Type").split(';').first().trimmed().toLower();
            if (mime == "audio/mpeg" || mime == "audio/mp3")
                return finish(tr("Received data labeled as MP3. Click OK to save."));
            if (mime == "text/html")
                return finish(tr("The server returned a web page. Enter a direct MP3 URL."));
            return finish(tr("Received data. MP3 format unconfirmed."));
        }
        if (reply->isFinished()) finish(tr("No stream data received."));
    }
public:
    ~ListenUrlCheck() override { if (active) active->disconnect(this); }
    ListenUrlCheck(QLabel* label, QPushButton* test)
        : QObject(test), hint(label), button(test) {
        timeout.setSingleShot(true);
        connect(&timeout, &QTimer::timeout, this, [this] { finish(tr("No stream data within 8 seconds.")); });
    }
    void cancel() {
        timeout.stop();
        if (auto* reply = active.data()) {
            active.clear();
            reply->disconnect(this);
            if (reply->isRunning()) reply->abort();
            reply->deleteLater();
        }
        button->setEnabled(true);
    }
    void start(const QString& text) {
        cancel();
        const QUrl url(text.trimmed(), QUrl::StrictMode);
        if (!validListenUrl(url))
            return finish(tr("Enter an HTTP or HTTPS URL without login credentials."));
        QNetworkRequest request(url);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
        request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
        button->setEnabled(false);
        hint->setText(tr("Checking for MP3 stream data..."));
        auto* reply = network.get(request);
        active = reply;
        reply->setReadBufferSize(4096);
        connect(reply, &QNetworkReply::readyRead, this, [this, reply] { inspect(reply); });
        connect(reply, &QNetworkReply::finished, this, [this, reply] { inspect(reply); });
        timeout.start(8000);
    }
};
