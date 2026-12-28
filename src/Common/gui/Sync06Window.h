#pragma once
#include "SyncPhone.h"
#include "ninjam/client/Sync06.h"
#include "ninjam/client/Service.h"
#include "ninjam/client/ServerInfo.h"
#include <QDateTime>
#include <QDialog>
#include <QInputDialog>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

class Sync06Window final : public QDialog {
    struct Sample {
        QJsonObject tag;
        qint64 boundaryMs = 0;
        bool received = false;
    };
    QMap<QString,Sample> samples;
    QPlainTextEdit *logBox;
    SyncPhone *phone = new SyncPhone;
    QLabel *status;
    ninjam::client::Service *service;
    int tags = 0, matches = 0;

    void line(const QString &text) {
        logBox->appendPlainText(QTime::currentTime().toString("HH:mm:ss.zzz  ") + text.left(350).simplified());
    }
    void resetSession() {
        samples.clear(); tags = matches = 0;
        phone->reset();
        logBox->clear();
        status->setText("Waiting for room timing");
    }
    void track(const QString &who, const QString &id, const QJsonObject &tag) {
        const auto key=sync06::guid(id);
        if (key.isEmpty()) return;
        if (samples.size()>=1024) samples.clear();
        auto &s=samples[who+"|"+key];
        if (tag.isEmpty()) s.received=true;
        else s.tag=tag;
        report(who+"|"+key,s);
    }
    void report(const QString &key, Sample &s) {
        if (!s.boundaryMs || s.tag.isEmpty()) return;
        ++matches;
        const qint64 delay=sync06::estimate(s.tag,s.boundaryMs);
        phone->measured(key.left(key.size()-33),int(delay));
        line(key.section('|',0,0)+"  GUID "+key.right(8)+" matched  "+
             (delay<0 ? QString("no usable capture time") :
              QString("estimated %1 ms to next beat 1").arg(delay)));
        s.tag=QJsonObject();
    }
public:
    explicit Sync06Window(ninjam::client::Service *svc, QWidget *parent)
        : QDialog(parent),service(svc) {
        using ninjam::client::Service;
        setWindowTitle("Classic • Experimental sync monitor 07");
        resize(830,650);
        auto *layout=new QVBoxLayout(this);
        status=new QLabel(this);
        layout->addWidget(status);
        layout->addWidget(phone);
        auto *note=new QLabel("Listening only. A probe sends one private request to a selected NINJAMplus user. "
            "Delay uses the first local interval after audio download starts and your PC clock. "
            "It is an estimate, not measured playback. Phone settings stay unchanged.",this);
        note->setWordWrap(true);
        layout->addWidget(note);
        logBox=new QPlainTextEdit(this);
        logBox->setReadOnly(true);
        logBox->setMaximumBlockCount(300);
        layout->addWidget(logBox);
        auto *probe=new QPushButton("Choose musician for one private sync probe…",this);
        layout->addWidget(probe);
        resetSession();
        connect(probe,&QPushButton::clicked,this,[this,probe] {
            auto *server=service->getCurrentServer();
            if (!server || service->isOffline()) { line("Join a room first."); return; }
            QStringList peers;
            for (const auto &u:server->getUsers())
                if (!u.getFullName().isEmpty() && u.getFullName()!=service->getConnectedUserName())
                    peers.append(u.getFullName());
            if (peers.isEmpty()) { line("No other musicians found."); return; }
            bool ok=false;
            const auto who=QInputDialog::getItem(this,"Send one private probe",
                "Choose a consenting NINJAMplus musician. Other clients may show raw text.",
                peers,0,false,&ok);
            if (!ok || who.isEmpty() || service->isOffline() || service->getCurrentServer()!=server ||
                !server->containsUser(who)) return;
            service->sendPrivateChatMessage(sync06::probe(),who);
            line("Probe requested for "+who);
            probe->setEnabled(false);
            QTimer::singleShot(10000,probe,[probe]{probe->setEnabled(true);});
        });
        connect(service,&Service::connectedInServer,this,[this]{resetSession();});
        connect(service,&Service::disconnectedFromServer,this,[this]{resetSession();});
        connect(service,&Service::sync06Audio,this,[this](QString who,QString id){
            track(who,id,QJsonObject());
        });
        connect(service,&Service::sync06Received,this,[this](QString who,QString route,QByteArray data){
            const auto obj=QJsonDocument::fromJson(data).object();
            const QString type=obj.value("type").toString();
            QString detail;
            if (type=="vdoRoom" && !service->isOffline())
                phone->announce(who,obj.value("room").toString(),service->getConnectedUserName());
            if (type=="intervalSyncTag") {
                ++tags;
                const auto id=obj.value("audioGuid").toString();
                detail=QString("  interval %1  beat index %2  %3 BPM / %4 BPI  GUID %5")
                    .arg(obj.value("intervalIndex").toInt(-1)).arg(obj.value("beatIndex").toInt(-1))
                    .arg(obj.value("bpm").toDouble()).arg(obj.value("bpi").toInt())
                    .arg(id.isEmpty()?QString("missing"):id.right(8));
                track(who,id,obj);
            }
            line(route+"  "+who+"  "+type+detail);
        });
    }
    void boundary() {
        const auto now=QDateTime::currentMSecsSinceEpoch();
        for (auto it=samples.begin();it!=samples.end();) {
            auto &s=it.value();
            if (s.boundaryMs && now-s.boundaryMs>120000) { it=samples.erase(it); continue; }
            if (s.received && !s.boundaryMs) { s.boundaryMs=now; report(it.key(),s); }
            ++it;
        }
        auto *server=service->getCurrentServer();
        if (server) status->setText(QString("%1 BPM / %2 BPI    •    %3 timing tags    •    %4 GUID matches    •    Beat 1 at %5")
            .arg(server->getBpm()).arg(server->getBpi()).arg(tags).arg(matches)
            .arg(QTime::currentTime().toString("HH:mm:ss.zzz")));
    }
};
