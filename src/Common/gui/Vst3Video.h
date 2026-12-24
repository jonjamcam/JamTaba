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
    QComboBox *devices=new QComboBox, *players=new QComboBox;
    QLabel *preview=new QLabel, *remote=new QLabel, *notice=new QLabel;
    QPushButton *share=new QPushButton(tr("Share camera"));
    CameraFrameGrabber *surface=nullptr;
    QCamera *camera=nullptr;
    QPushButton *off=new QPushButton(tr("Turn camera off"));
    QTimer tick;
    QImage latest;
    std::shared_ptr<VideoCodec> encoder;
    bool encoding=false, decoding=false, receivedFrame=false;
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
    void stopCamera(){
        ++txToken;
        if(camera){
            camera->disconnect(this);
            camera->stop();
            camera->setViewfinder(static_cast<QAbstractVideoSurface*>(nullptr));
            delete camera; camera=nullptr;
            delete surface; surface=nullptr;
        }
        latest=QImage(); encoder.reset(); first=lastCapture=-1;
        preview->setText(tr("Camera off"));
        off->hide();
        devices->setEnabled(true);
        share->setText(tr("Share camera"));
        if(sharing){
            sharing=false;
            if(onSharing)onSharing(false);
        }
    }
    void turnOff(){
        cameraPreference::remember(QStringLiteral("VST3"),QString());
        stopCamera();
        notice->clear();
    }
    void startCamera(bool transmit){
        if(devices->currentIndex()<0 || (transmit && (!onSharing || !onSharing(true)))){
            notice->setText(tr("Select a camera. Video needs a free channel after audio (three channels for two sends)."));
            return;
        }
        sharing=transmit;
        share->setText(sharing?tr("Stop sharing"):tr("Share camera"));
        if(camera){
            off->hide();
            notice->setText(tr("Starting video transmission…"));
            return;
        }
        const auto token=++txToken;
        camera=new QCamera(devices->currentData().toByteArray(),this);
        surface=new CameraFrameGrabber(this);
        connect(surface,&CameraFrameGrabber::frameAvailable,this,[this,token](const QImage& image){
            if(token!=txToken)return;
            latest=image;
            if(!receivedFrame && !image.isNull()){
                receivedFrame=true;
                cameraPreference::remember(QStringLiteral("VST3"),devices->currentData().toString());
            }
        });
        connect(camera,QOverload<QCamera::Error>::of(&QCamera::error),this,[this,token](QCamera::Error){
            if(token!=txToken)return;
            notice->setText(camera->errorString());
            stopCamera();
        },Qt::QueuedConnection);
        devices->setEnabled(false);
        receivedFrame=false;
        off->setVisible(!sharing);
        notice->setText(sharing?tr("Starting camera…"):tr("Local preview only. Press Share camera to transmit."));
        camera->setViewfinder(surface);
        camera->start();
        QTimer::singleShot(6000,this,[this,token]{
            if(token==txToken && !receivedFrame){
                stopCamera();notice->setText(tr("No camera frames. Check camera permissions and device availability."));
            }
        });
    }
    void refresh(){
        if(camera && !sharing && !latest.isNull())
            preview->setPixmap(QPixmap::fromImage(latest.scaled(160,120,Qt::KeepAspectRatio)));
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
        preview->setPixmap(QPixmap::fromImage(image.scaled(160,120,Qt::KeepAspectRatio)));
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
                stopCamera();notice->setText(tr("Video stopped. Check the encoder and connection."));return;
            }
            notice->setText(tr("Sharing video with this room"));
        });
        watcher->setFuture(QtConcurrent::run(&workers,[codec,image]{return codec->encode(image);}));
    }
protected:
    void hideEvent(QHideEvent* event) override {
        if(tick.isActive() || camera)shutdown();
        QDialog::hideEvent(event);
    }
public:
    bool sharing=false;
    std::function<void(bool)> cameraHandoff;
    std::function<bool(bool)> onSharing;
    std::function<bool(const QByteArray&,bool)> sendFrame;
    VideoPanel(QWidget* owner,Receive& source):QDialog(owner),bus(source){
        workers.setMaxThreadCount(2);
        setObjectName("roomSettingsDialog");
        setWindowTitle(tr("Room video"));
        auto* box=new QVBoxLayout(this);
        remote->setFixedSize(320,240);
        preview->setFixedSize(160,120);
        for(auto* label:{remote,preview,notice}){
            label->setAlignment(Qt::AlignCenter);
            label->setTextFormat(Qt::PlainText);
        }
        notice->setWordWrap(true);
        box->addWidget(players); box->addWidget(remote,0,Qt::AlignCenter);
        box->addWidget(preview,0,Qt::AlignCenter);
        box->addWidget(devices); box->addWidget(share); box->addWidget(off); off->hide(); box->addWidget(notice);
        connect(players,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this]{clearRemote();});
        connect(share,&QPushButton::clicked,this,[this]{
            if(sharing)turnOff();else startCamera(true);
        });
        connect(off,&QPushButton::clicked,this,&VideoPanel::turnOff);
        connect(&tick,&QTimer::timeout,this,[this]{refresh();});
        tick.setTimerType(Qt::PreciseTimer);
    }
    ~VideoPanel() override {cameraHandoff={};onSharing={};shutdown();workers.waitForDone();}
    void openPanel(){
        if(!isVisible()){
            if(cameraHandoff)cameraHandoff(true);
            clearRemote(); gridGeneration=bus.generation(); devices->clear();
            for(const auto& info:QCameraInfo::availableCameras())
                devices->addItem(info.description(),info.deviceName().toUtf8());
            preview->setText(tr("Camera off"));
            share->setEnabled(devices->count()>0);
            notice->setText(devices->count()?tr("Sharing is off. Close this window to stop video."):tr("No camera detected. Receiving only."));
            const auto saved=cameraPreference::device(QStringLiteral("VST3"));
            const int index=devices->findData(saved.toUtf8());
            if(!saved.isEmpty() && index>=0){
                devices->setCurrentIndex(index);
                startCamera(false);
            }
            tick.start(100);
        }
        show();raise();activateWindow();
    }
    void shutdown(){
        const bool hadPanel=tick.isActive();
        tick.stop();stopCamera();clearRemote();players->clear();
        if(hadPanel && cameraHandoff)cameraHandoff(false);
    }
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
