#pragma once
#include "Vst3Receive.h"
#include "Vst3VideoCodec.h"
#include "video/VideoFrameGrabber.h"
#include "video/CameraPreference.h"
#include <QCamera>
#include <QCameraInfo>
#include <QDialog>
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QTimer>
#include <QHideEvent>
#include <functional>

namespace vst3room {
class VideoPanel final : public QDialog {
    Receive& bus;
    QThreadPool workers;
    QComboBox *players=new QComboBox;
    QLabel *remote=new QLabel;
    QTimer tick;
    QImage latest;
    std::shared_ptr<VideoCodec> encoder;
    bool encoding=false, decoding=false;
    unsigned generation=0,txToken=0,rxToken=0;
    qint64 first=-1,playAt=-1,nextAt=-1,lastCapture=-1;
    unsigned gridGeneration=0;
    QByteArray incoming,download;
    VideoCodec::Frames current,next;
    void clearRemote(){
        ++rxToken;
        incoming.clear(); download.clear(); current.clear(); next.clear();
        playAt=nextAt=-1;
        remote->setText(tr("Waiting for video"));
    }
    void refresh(){
        Receive::LoopGrid grid;
        if(!bus.loopGrid(grid))return;
        if(grid.generation!=gridGeneration){
            gridGeneration=grid.generation;
            clearRemote(); first=-1;
        }
        if(!next.isEmpty() && nextAt<0)nextAt=grid.last;
        if(!next.isEmpty() && grid.now>=nextAt){
            current.swap(next); next.clear(); playAt=nextAt;
        }
        if(!current.isEmpty()){
            const auto index=(grid.now-playAt)*10/bus.rate;
            if(index>=0 && index<current.size())
                remote->setPixmap(QPixmap::fromImage(current.at(int(index))).scaled(320,240,Qt::KeepAspectRatio,Qt::SmoothTransformation));
            else if(index>=current.size()){
                current.clear();remote->setText(tr("Waiting for video"));
            }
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
    VideoPanel(QWidget* owner,Receive& source):QDialog(owner),bus(source){
        workers.setMaxThreadCount(2);
        setObjectName("roomSettingsDialog");
        setWindowTitle(tr("Received video"));
        auto* box=new QVBoxLayout(this);
        remote->setFixedSize(320,240);
        remote->setAlignment(Qt::AlignCenter);
        remote->setTextFormat(Qt::PlainText);
        box->addWidget(players);
        box->addWidget(remote,0,Qt::AlignCenter);
        connect(players,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this]{clearRemote();});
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
        tick.stop();setSharing(false);clearRemote();players->clear();
    }
    void start(){tick.start(100);}
    void restartInterval(){
        ++generation;
        first=-1;
        encoder.reset();
    }
    void removePlayer(const QString& user,int wire=-1){
        const int index=players->findData(user);
        if(index>=0 && (wire<0 || players->itemData(index,Qt::UserRole+1).toInt()==wire))players->removeItem(index);
    }
    void beginDownload(const QString& user,const QByteArray& guid,int wire){
        if(!isVisible())return;
        if(players->findData(user)<0 && players->count()<64)players->addItem(user.section('@',0,0),user);
        const int index=players->findData(user);
        if(index<0)return;
        players->setItemData(index,wire,Qt::UserRole+1);
        if(players->currentData().toString()!=user)return;
        incoming=guid;download.clear();
    }
    bool append(const QByteArray& guid,const QByteArray& bytes,bool last){
        if(incoming.isEmpty() || guid!=incoming)return false;
        if(bytes.size()>8*1024*1024-download.size()){incoming.clear();download.clear();return true;}
        download.append(bytes);
        if(!last)return true;
        incoming.clear();
        QByteArray data;data.swap(download);
        if(decoding || data.isEmpty())return true;
        const auto token=rxToken;
        decoding=true;
        auto* watcher=new QFutureWatcher<VideoCodec::Frames>(this);
        connect(watcher,&QFutureWatcher<VideoCodec::Frames>::finished,this,[this,watcher,token]{
            decoding=false;watcher->deleteLater();
            if(token!=rxToken)return;
            // A transient audio lock must not cost an entire video interval.
            next=watcher->result();
            nextAt=-1;
            if(next.isEmpty())remote->setText(tr("Could not decode video"));
        });
        watcher->setFuture(QtConcurrent::run(&workers,[data]{return VideoCodec().decode(data);}));
        return true;
    }
};
}
