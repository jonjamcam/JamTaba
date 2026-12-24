#pragma once
#include "Vst3Receive.h"
#include "Vst3VideoCodec.h"
#include "video/VideoFrameGrabber.h"
#include "video/CameraPreference.h"
#include <QCamera>
#include <QCameraInfo>
#include <QPointer>
#include <QHash>
#include <QMap>
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include <QComboBox>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>
#include <QTimer>
#include <QHideEvent>
#include <functional>

namespace vst3room {
// Draw from the complete frame at paint time, including after a strip resize.
class RemoteVideoView final : public QLabel {
    QImage image;
public:
    void showFrame(const QImage& frame){
        image=frame;
        update();
    }
    void showMessage(const QString& message){
        image=QImage();
        setText(message);
        update();
    }
protected:
    void paintEvent(QPaintEvent* event) override {
        if(image.isNull()){
            QLabel::paintEvent(event);
            return;
        }
        QPainter painter(this);
        painter.fillRect(rect(),Qt::black);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        QRectF target(QPointF(),QSizeF(image.size()).scaled(QSizeF(size()),Qt::KeepAspectRatio));
        target.moveCenter(QRectF(rect()).center());
        painter.drawImage(target,image,QRectF(image.rect()));
    }
};

class VideoPanel final : public QObject {
    Receive& bus;
    QThreadPool workers;
    QTimer tick;
    QImage latest;
    std::shared_ptr<VideoCodec> encoder;
    bool encoding=false;
    unsigned generation=0,txToken=0,gridGeneration=0;
    qint64 first=-1,lastCapture=-1;
    struct Player {
        QPointer<RemoteVideoView> display;
        QByteArray incoming,download;
        VideoCodec::Frames current;
        QMap<qint64,VideoCodec::Frames> queued;
        qint64 playAt=-1,incomingAt=-1;
        bool decoding=false;
    };
    QHash<QString,std::shared_ptr<Player>> players;
    void refresh(){
        Receive::LoopGrid grid;
        if(!bus.loopGrid(grid))return;
        if(grid.generation!=gridGeneration){
            gridGeneration=grid.generation;
            first=-1;
            for(auto& p:players){
                p->current.clear();
                if(!p->queued.isEmpty()){
                    auto newest=p->queued.last();
                    p->queued.clear();
                    p->queued.insert(grid.last,newest);
                }
            }
        }
        for(auto& p:players){
            if(!p->display)continue;
            while(!p->queued.isEmpty() && p->queued.firstKey()<=grid.now){
                p->playAt=p->queued.firstKey();
                p->current=p->queued.take(p->playAt);
            }
            if(p->current.isEmpty())continue;
            const auto index=(grid.now-p->playAt)*10/bus.rate;
            if(index>=0 && index<p->current.size())
                p->display->showFrame(p->current.at(int(index)));
            else if(index>=p->current.size())p->current.clear();
        }
        if(!sharing || latest.isNull() || encoding || lastCapture==grid.now)return;
        lastCapture=grid.now;
        const auto image=latest;
        latest=QImage();
        const bool begin=grid.first!=first;
        if(begin){
            encoder=std::make_shared<VideoCodec>();
            first=grid.first;
        }
        const auto codec=encoder;
        const auto token=txToken, stream=generation;
        auto* watcher=new QFutureWatcher<QByteArray>(this);
        encoding=true;
        connect(watcher,&QFutureWatcher<QByteArray>::finished,this,[this,watcher,token,stream,begin]{
            encoding=false; watcher->deleteLater();
            if(token!=txToken || stream!=generation || !sharing)return;
            const auto bytes=watcher->result();
            if(bytes.isEmpty() || !sendFrame || !sendFrame(bytes,begin)){
                setSharing(false);
                if(onFailure)onFailure();
            }
        });
        watcher->setFuture(QtConcurrent::run(&workers,[codec,image]{return codec->encode(image);}));
    }
public:
    bool sharing=false;
    std::function<void()> onFailure;
    std::function<bool(const QByteArray&,bool)> sendFrame;
    VideoPanel(QWidget* owner,Receive& source):QObject(owner),bus(source){
        workers.setMaxThreadCount(2);
        connect(&tick,&QTimer::timeout,this,[this]{refresh();});
        tick.setTimerType(Qt::PreciseTimer);
    }
    ~VideoPanel() override {shutdown();workers.waitForDone();}
    void submitFrame(const QImage& frame){
        if(sharing)latest=frame;
    }
    void setSharing(bool on){
        if(sharing==on)return;
        ++txToken;
        sharing=on;
        latest=QImage();
        lastCapture=-1;
        restartInterval();
    }
    void shutdown(){
        tick.stop();setSharing(false);players.clear();
    }
    void start(){tick.start(100);}
    void restartInterval(){
        ++generation;
        first=-1;
        encoder.reset();
    }
    void attach(const QString& user,RemoteVideoView* display){
        display->setScaledContents(false);
        display->setStyleSheet("padding:0; margin:0; border:none; background:black; color:white;");
        display->setAlignment(Qt::AlignCenter);
        display->showMessage(tr("Waiting for video"));
        if(!players.contains(user)){
            if(players.size()>=8){display->showMessage(tr("Video limit reached"));return;}
            players.insert(user,std::make_shared<Player>());
        }
        players[user]->display=display;
    }
    void removePlayer(const QString& user,int wire=-1){
        if(wire<0 || wire==1)players.remove(user);
    }
    void beginDownload(const QString& user,const QByteArray& guid,qint64 at){
        if(at<0)return;
        if(auto p=players.value(user)){p->incomingAt=at;p->incoming=guid;p->download.clear();}
    }
    bool append(const QByteArray& guid,const QByteArray& bytes,bool last){
        if(guid.isEmpty())return false;
        for(auto& p:players){
            if(p->incoming!=guid)continue;
            if(bytes.size()>8*1024*1024-p->download.size()){
                p->incoming.clear();p->download.clear();return true;
            }
            p->download.append(bytes);
            if(!last)return true;
            p->incoming.clear();
            QByteArray data;data.swap(p->download);
            if(p->decoding || data.isEmpty())return true;
            p->decoding=true;
            auto* watcher=new QFutureWatcher<VideoCodec::Frames>(this);
            const auto at=p->incomingAt;
            std::weak_ptr<Player> target=p;
            connect(watcher,&QFutureWatcher<VideoCodec::Frames>::finished,this,[watcher,target,at]{
                watcher->deleteLater();
                if(auto player=target.lock()){
                    player->decoding=false;
                    auto frames=watcher->result();
                    // A new interval may finish just before the previous one starts.
                    if(!frames.isEmpty()){
                        player->queued.insert(at,frames);
                        while(player->queued.size()>2)player->queued.erase(player->queued.begin());
                    }
                    else if(player->display)player->display->showMessage(tr("Could not decode video"));
                }
            });
            watcher->setFuture(QtConcurrent::run(&workers,[data]{return VideoCodec().decode(data);}));
            return true;
        }
        return false;
    }
};
}
