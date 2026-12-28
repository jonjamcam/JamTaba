#pragma once
#include "Sync08Clock.h"
#include "ninjam/client/Service.h"
#include "ninjam/client/ServerInfo.h"
#include "ninjam/client/Sync06.h"
#include <QSet>
#include <QHash>

// Runs only on the UI thread. No network or JSON work in the audio callback.
class Sync08Exchange final : public QObject {
    using Service = ninjam::client::Service;
    Service *service;
    std::function<void(QString)> logLine;
    Sync08Clock clock;
    QTimer discovery;
    QSet<QString> peers, probed;
    QHash<QString,qint64> replies;
    QString session, upload;
    qint64 started=0;
    int index=0, channel=256, tempo=0, beats=0;
    static QString uuid() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
    QString me() const { return service->getConnectedUserName().section('@',0,0); }
    bool valid(const QString &who) const {
        auto *server=service->getCurrentServer();
        return discovery.isActive() && server && !who.isEmpty() && server->containsUser(who)
            && who!=service->getConnectedUserName() && !Service::isBotName(who);
    }
    void discover() {
        auto *server=service->getCurrentServer();
        if (!server || !discovery.isActive()) return;
        for (const auto &u:server->getUsers()) {
            const auto name=u.getFullName();
            if (!valid(name) || peers.contains(name) || probed.contains(name) || probed.size()>=32) continue;
            for (const auto &c:u.getChannels()) {
                if (c.getIndex()!=1 || !c.isActive()) continue;
                if ((c.getFlags()&16) || c.getName()=="NJ+ Opus" ||
                    (c.getName()=="NJ+ Voice" && (c.getFlags()&2))) {
                    probed.insert(name);
                    service->sendPrivateChatMessage(sync06::probe(),name);
                    logLine("Auto probe sent to "+name);
                    return;
                }
            }
        }
    }
    void send(const QString &who,const QString &type,QJsonObject obj) {
        if (!valid(who)) return;
        obj.insert("type",type);
        obj.insert("userId",me());
        obj.insert("eventId",type+":"+uuid());
        const auto message=sync06::prefix()+sync06::json({{"type",type},{"payload",sync06::json(obj)}});
        service->sendPrivateChatMessage(message,who);
    }
public:
    Sync08Exchange(Service *svc,std::function<void(QString)> log)
        : service(svc),logLine(log),clock(log) {
        connect(&discovery,&QTimer::timeout,this,[this]{discover();});
        connect(service,&Service::sync08Upload,this,[this](QString id,int slot){
            if (!started || slot>=channel || sync06::guid(id).isEmpty()) return;
            upload=id; channel=slot;
        });
        connect(service,&Service::userExited,this,[this](const ninjam::client::User &user){
            peers.remove(user.getFullName()); probed.remove(user.getFullName());
        });
    }
    void enable(bool on) {
        discovery.stop(); clock.enable(on);
        session=uuid(); peers.clear(); probed.clear(); replies.clear();
        started=0; index=0; upload.clear(); channel=256;
        if (on) {
            discovery.start(3000);
            logLine("Exchange enabled. Waiting for a compatible peer and music upload.");
            discover();
        }
    }
    qint64 adjusted(qint64 now) const { return clock.adjust(now); }
    void receive(const QString &who,const QString &route,const QJsonObject &obj) {
        if (route=="MSG" || !valid(who)) return;
        const QString type=obj.value("type").toString();
        if (peers.size()>=16 && !peers.contains(who)) return;
        if (!peers.contains(who)) {
            peers.insert(who);
            logLine("Timing peer: "+who);
        }
        if (type!="intervalSyncTag" && type!="intervalTransportProbe") return;
        const bool marker=type=="intervalSyncTag";
        const QString id=obj.value(marker?"eventId":"probeId").toString();
        const QString key=who+"|"+type;
        const qint64 now=QDateTime::currentMSecsSinceEpoch();
        if (id.isEmpty() || id.size()>160 || now-replies.value(key)<1000) return;
        replies[key]=now;
        if (marker)
            send(who,"intervalSyncAck",{{"targetUserId",obj.value("userId").toString(who)},{"ackEventId",id}});
        else send(who,"intervalTransportProbeAck",{{"probeId",id}});
    }
    void boundary(qint64 now,int bpm,int bpi) {
        if (!discovery.isActive() || !service->getCurrentServer() || bpm<=0 || bpi<=0) return;
        ++index;
        const auto elapsed=now-started;
        if (started && !upload.isEmpty() && !peers.isEmpty() && bpm==tempo && bpi==beats &&
            qAbs(elapsed-60000.0*bpi/bpm)<500) {
            const int late=int(qBound<qint64>(0,QDateTime::currentMSecsSinceEpoch()-now,3000));
            QJsonObject tag{{"syncSessionId",session},{"intervalIndex",index},{"intervalAbsolute",index},
                {"tag",me()+":"+QString::number(index)+":"+QString::number(bpi)},
                {"bpm",bpm},{"bpi",bpi},{"beatIndex",0},{"intervalProgress",0},{"sendOffsetMs",late},
                {"audioGuid",upload},{"audioBpm",bpm},{"audioBpi",bpi},{"ntpSynced",clock.ready()}};
            if (clock.ready()) {
                tag.insert("ntpBpi1TimeMs",double(adjusted(now)));
                tag.insert("audioNtpStartTimeMs",double(adjusted(started)));
                tag.insert("audioNtpEndTimeMs",double(adjusted(now)));
            }
            for (const auto &who:peers) if (valid(who)) {
                send(who,"intervalSyncTag",tag);
                logLine("Sent intervalSyncTag to "+who+" GUID "+upload.right(8)+
                        (clock.ready()?" (NTP)":" (interval only)"));
            }
        }
        started=now; tempo=bpm; beats=bpi;
        upload.clear(); channel=256;
    }
};
