#pragma once
#include "qr/qrcodegen.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QUrl>
#include <QVBoxLayout>
#include <QMap>
#include <QSet>

// Generate a fixed link locally. Never open a URL supplied by another client.
class SyncPhone final : public QWidget {
    QComboBox *rooms = new QComboBox(this);
    QCheckBox *estimate = new QCheckBox("Use estimated delay",this);
    QLabel *qr = new QLabel(this);
    QLabel *details = new QLabel(this);
    QPushButton *refresh = new QPushButton("Refresh QR",this);
    QMap<QString,int> delays;
    QSet<QString> derived;
    QString nickname;
    int shown = -1;

    void render() {
        qr->clear();
        const QString who=rooms->currentData().toString();
        const int delay=delays.value(who,-1);
        estimate->setEnabled(delay>=0);
        estimate->setText(delay>=0 ? QString("Use estimated delay (%1 ms)").arg(delay) : QString("Use estimated delay (waiting for a match)"));
        refresh->setEnabled(!who.isEmpty());
        if (who.isEmpty()) {
            qr->setText("Waiting for a VDO room");
            details->setText("Join a jam. For an IP address, enter the VDO room or wait for an announcement.");
            return;
        }
        shown=estimate->isChecked() && delay>=0 ? delay : 0;
        const auto room=rooms->currentData(Qt::UserRole+1).toString();
        const QByteArray link=QByteArray("https://vdo.ninja/alpha/?room=")+QUrl::toPercentEncoding(room)
            +"&label="+QUrl::toPercentEncoding(nickname)
            +"&audiodevice=0&noaudio=1&chunkcodec=h264&chunked=1000&chunkbitrate=1000"
             "&bitrate=1000&quality=1&mfr=30&chunkindex=1&chunknack=1&chunknackattempts=8"
             "&chunknackdelay=250&chunkchunksize=4096&chunkcache=30000&chunkedbuffer=500"
             "&chunkbufferadaptive=0&chunkbufferfloor=0&chunkbufferceil=180000&buffer2=0&buffer="
            +QByteArray::number(shown);
        using qrcodegen::QrCode;
        const auto code=QrCode::encodeText(link.constData(),QrCode::Ecc::LOW);
        const int side=code.getSize()+8, step=qr->width()/side;
        QPixmap image(side*step,side*step);
        image.fill(Qt::white);
        QPainter paint(&image);
        for (int y=0;y<code.getSize();++y)
            for (int x=0;x<code.getSize();++x)
                if (code.getModule(x,y)) paint.fillRect((x+4)*step,(y+4)*step,step,step,Qt::black);
        paint.end();
        qr->setPixmap(image);
        details->setText(QString("Phone camera + receive  |  H.264  |  %1\nLabel: %2")
            .arg(shown ? QString("Requested delay %1 ms").arg(shown) : QString("Live"),nickname));
    }
public:
    QString selectedRoom() const { return rooms->currentData(Qt::UserRole+1).toString(); }
    void addTimingSource(const QString &peer,const QString &room,const QString &local) {
        const QString current=rooms->currentData().toString();
        if (rooms->findData(peer)<0 || derived.contains(peer)) {
            announce(peer,room,local);
            derived.insert(peer);
        }
        if ((current=="Server" || current=="Manual") && selectedRoom()==room) {
            const int i=rooms->findData(peer);
            if (i>=0 && rooms->itemData(i,Qt::UserRole+1).toString()==room)
                rooms->setCurrentIndex(i);
        }
    }
    void choose(const QString &source,const QString &room,const QString &local) {
        announce(source,room,local);
        const int row=rooms->findData(source);
        if (row>=0) rooms->setCurrentIndex(row);
    }
    SyncPhone() {
        auto *row=new QHBoxLayout(this);
        qr->setFixedSize(300,300);
        qr->setAlignment(Qt::AlignCenter);
        qr->setStyleSheet("background:white;color:black;padding:0;border:none;");
        row->addWidget(qr);
        auto *panel=new QVBoxLayout;
        row->addLayout(panel,1);
        panel->addWidget(new QLabel("Phone QR  •  VDO.Ninja room and source",this));
        rooms->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        panel->addWidget(rooms);
        details->setTextFormat(Qt::PlainText);
        details->setWordWrap(true);
        panel->addWidget(details);
        panel->addWidget(estimate);
        panel->addWidget(refresh);
        auto *note=new QLabel("Check the room before scanning. Anyone in the video room may see you. "
            "Allow camera only. A private jam does not secure the video. "
            "Refresh and rescan to apply a new estimate.",this);
        note->setWordWrap(true);
        panel->addWidget(note);
        connect(refresh,&QPushButton::clicked,this,[this]{render();});
        connect(estimate,&QCheckBox::toggled,this,[this]{render();});
        connect(rooms,static_cast<void(QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
                this,[this]{estimate->setChecked(false);render();});
        reset();
    }
    void reset() {
        derived.clear(); delays.clear(); nickname.clear(); rooms->clear();
        estimate->setChecked(false);
        estimate->setText("Use estimated delay (waiting for a match)");
        render();
    }
    void announce(const QString &who,const QString &room,const QString &local) {
        static const QRegularExpression valid("\\A[A-Za-z0-9_-]{1,100}\\z");
        if (who.isEmpty() || !valid.match(room).hasMatch()) return;
        derived.remove(who);
        int i=rooms->findData(who);
        if (i>=0 && rooms->itemData(i,Qt::UserRole+1).toString()==room) return;
        if (i<0 && rooms->count()>=64) return;
        nickname=local.section('@',0,0).left(48);
        if (nickname.isEmpty()) nickname="JamTaba";
        const QSignalBlocker block(rooms);
        if (i<0) { i=rooms->count(); rooms->addItem("",who); }
        rooms->setItemText(i,room+"  /  "+who.section('@',0,0));
        rooms->setItemData(i,room,Qt::UserRole+1);
        if (rooms->currentIndex()==i) { estimate->setChecked(false); render(); }
    }
    void measured(const QString &who,int ms) {
        if (ms<0 || (delays.size()>=256 && !delays.contains(who))) return;
        delays[who]=ms;
        if (rooms->currentData().toString()==who) {
            estimate->setEnabled(true);
            estimate->setText(QString("Use estimated delay (%1 ms)").arg(ms));
        }
    }
};
