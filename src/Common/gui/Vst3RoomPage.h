#pragma once
#ifdef JAMTABA_PHONE_QR_TEST
#include "Sync06Window.h"
#endif
#include "gui/OutputSelector.h"
#include <cmath>
#include "gui/IconFactory.h"
#include "MetronomeButtons.h"
#include "gui/widgets/InstrumentsMenu.h"
#include "gui/widgets/BoostSpinBox.h"
#include <QToolButton>
#include <QCheckBox>
#include <QSet>
#include <QTextCursor>
#include <QTextTable>
#include <QCoreApplication>
#include <QFileInfo>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QUrl>
#include <QRegularExpression>
#include "chat/NinjamChatMessageParser.h"
#include "recorder/ClipSession.h"
#include "chat/RoomChatHistory.h"
#include "gui/widgets/Slider.h"
#include <QComboBox>
#include <QSpinBox>
#include <QKeyEvent>
#include <QMessageBox>
#include <QAction>
#include <QElapsedTimer>
#include <QUuid>
#include <QSignalBlocker>
#include "Vst3Receive.h"
#include "Vst3Video.h"
#include "LocalTrackGroupView.h"
#include <QToolButton>
#include "ninjam/client/Types.h"
#include "ninjam/client/ServerInfo.h"
#include "ninjam/client/ServerMessages.h"
#include "ninjam/client/Service.h"
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QTabWidget>
#include <QTabBar>
#include <QTimer>
#include <QAbstractItemView>
#include <thread>
#include "gui/intervalProgress/IntervalProgressDisplay.h"
#include <QScrollArea>
#include <QGridLayout>
#include <QColor>
#include <QTextBrowser>
#include <QStringList>
#include <QScrollBar>
#include <QProgressBar>
#include <QSlider>
#include <QEvent>
#include <QApplication>
#include <QClipboard>
#include <QMenu>
#include <QButtonGroup>
#include <QAction>
#include <QSplitter>
#include <QCryptographicHash>
#include <QIcon>
#include <QVBoxLayout>
#include <functional>
#include <QTime>
#include <QDialog>
#include <QStyle>
#include <QPointer>

namespace vst3room {
#ifdef Q_OS_WIN
void midiPriority(bool on);
QStringList clockDevices();
void* connectClock(int index,const QString& expected);
bool sendClock(void* handle);
bool sendTransport(void* handle,bool start);
void closeClock(void* handle);
#endif
using namespace ninjam::client;

// Channel names can be blank, duplicated or renamed during playback.
inline QString channelKey(const QString& user,int index) {
    return user + QChar(0x1f) + QString::number(index);
}

// Use a separate control connection. The editor's preview input is not a
// registered NINJAM track. Uploads require the explicit per-room toggle.
class RoomClient final : public Service {
    bool sent = false;
    struct Packet { QByteArray data; qint64 playAt; QString key; unsigned version, generation; std::shared_ptr<VoiceStream> voice; };
    QHash<QByteArray, Packet> packets;
    QSet<QString> voiceKeys;
    QTcpSocket* connection = nullptr;
public:
#ifdef JAMTABA_PHONE_QR_TEST
    std::function<void(QString,QString,qint64,unsigned)> syncClip;
#endif
    std::function<void(const QString&,qint64,const QByteArray&)> completedClip;
    qint64 receivedBytes=0, sentBytes=0;
    quint64 channelBytes[64]{};
    Receive* bus = nullptr;
    QPointer<VideoPanel> video;
    std::function<void(const User&)> channelsChanged;
    std::function<void(const QString&)> videoDetected;
    QSet<QString> videoUsers;
    void reserveVideo(const QString& user){
        if(videoUsers.contains(user))return;
        videoUsers.insert(user);
        // Keep the server subscription for video, but invalidate all audio for this wire.
        const auto key=channelKey(user,1);
        if(bus)bus->forget(key);
        for(auto it=packets.begin();it!=packets.end();){
            if(it->key==key)it=packets.erase(it);
            else ++it;
        }
    }
    bool backlogged() const {return !connection || connection->bytesToWrite()>262144;}
    void forgetUser(const QString& user){
        videoUsers.remove(user);
        for(int i=0;i<32;++i)voiceKeys.remove(channelKey(user,i));
        for(auto it=packets.begin();it!=packets.end();){
            if(it->key.startsWith(user+QChar(0x1f)))it=packets.erase(it);
            else ++it;
        }
    }
    void leaveServer() {
        if (!connection) return;
        connection->blockSignals(true);
        connection->abort();
    }
protected:
    QTcpSocket* createSocket() override {
        connection = Service::createSocket();
        return connection;
    }
    void process(const AuthChallengeMessage& msg) override {
        if (sent) return;
        sent = true;
        // Match standalone public login. Service stores the server licence.
        Service::process(msg);
    }
    void process(const AuthReplyMessage& msg) override {
        if (!sent || getCurrentServer()) return;
        if (!msg.userIsAuthenticated()) {
            const auto why = msg.getErrorMessage().left(300);
            emit error(why.contains("full", Qt::CaseInsensitive) ? tr("Room full. %1").arg(why)
                                                               : tr("Login rejected. %1").arg(why));
            return;
        }
        Service::process(msg);
    }
    void process(const ConfigChangeNotifyMessage& msg) override {
        if (getCurrentServer()) Service::process(msg);
    }
    void process(const UserInfoChangeNotifyMessage& msg) override {
        if (!getCurrentServer()) return;
        for (const auto& user : msg.getUsers())
            for (const auto& ch : user.getChannels()) if (ch.getIndex() >= 32) return;
        if (bus) Service::process(msg);
        for (const auto& user : msg.getUsers()) {
            for(const auto& ch:user.getChannels()){
                const auto key=channelKey(user.getFullName(),ch.getIndex());
                const bool voice=ch.isActive() && ch.isVoiceChatChannel();
                if(bus && voiceKeys.contains(key)!=voice){
                    const int id=bus->lookup(key);
                    if(id>=0)++bus->strips[id].version;
                }
                if(voice)voiceKeys.insert(key);else voiceKeys.remove(key);
            }
            channelsChanged(user);
        }
    }
    void process(const ServerToClientChatMessage& msg) override {
        if (getCurrentServer() && msg.getArguments().size() >= 2) Service::process(msg);
    }
    void process(const DownloadIntervalBegin& msg) override {
        if (!bus || !getCurrentServer() || !getCurrentServer()->getBpm() ||
            msg.getChannelIndex() >= 32 || msg.getGUID()==QByteArray(16,0)) return;
        if(!msg.isAudio()){
            const auto user=msg.getUserName();
            if(msg.getFourCC()=="JTBv" && msg.getChannelIndex()==1 &&
               getCurrentServer()->containsUser(user)){
                if(!videoUsers.contains(user) && videoDetected)videoDetected(user);
                if(!video){
                    Service::process(msg);
                    return;
                }
                const auto at=bus->schedule(60000.0*getCurrentServer()->getBpi()/getCurrentServer()->getBpm());
                video->beginDownload(user,msg.getGUID(),at);
            }
            return;
        }
        if(msg.getChannelIndex()==1 && videoUsers.contains(msg.getUserName()))return;
        const auto key=channelKey(msg.getUserName(),msg.getChannelIndex());
        const bool voice=voiceKeys.contains(key);
        const auto at=voice?0:bus->schedule(60000.0*getCurrentServer()->getBpi()/getCurrentServer()->getBpm());
        if (at<0) return;
        if (packets.size()>=32) packets.erase(packets.begin());
        const int id=bus->lookup(key);
        if(id>=0) packets.insert(msg.getGUID(),Packet{QByteArray(),at,key,bus->strips[id].version.load(),bus->generation(),voice?std::make_shared<VoiceStream>():nullptr});
    }
    void process(const DownloadIntervalWrite& msg) override {
        receivedBytes+=msg.getEncodedData().size();
        if(video && video->append(msg.getGUID(),msg.getEncodedData(),msg.downloadIsComplete()))return;
        auto it=packets.find(msg.getGUID());
        if (!bus || it==packets.end()) return;
        // Allow high-quality long intervals while bounding aggregate compressed data.
        const auto bytes=msg.getEncodedData().size();
        int pending=0;
        for(auto p=packets.cbegin();p!=packets.cend();++p)pending+=p->data.size();
        if(bytes>8*1024*1024-it->data.size() || bytes>64*1024*1024-pending){packets.erase(it);return;}

        const int slot=bus->lookup(it->key);
        if(slot>=0 && slot<64)channelBytes[slot]+=quint64(bytes);
        if(it->voice){
            if(slot>=0 && bus->strips[slot].receiving.load())
                bus->submitVoice(it->voice,msg.getEncodedData(),slot,it->version,it->generation);
            if(msg.downloadIsComplete())packets.erase(it);
            return;
        }
        it->data.append(msg.getEncodedData());
        if (msg.downloadIsComplete()) {
            const int id=bus->lookup(it->key);
            if(id>=0 && bus->generation()==it->generation && bus->strips[id].version.load()==it->version) {
#ifdef JAMTABA_PHONE_QR_TEST
                if (syncClip && it->data.startsWith("OggS"))
                    syncClip(it->key.section(QChar(0x1f),0,-2),QString::fromLatin1(msg.getGUID().toHex()),
                             it->playAt,it->generation);
#endif
                if (completedClip) completedClip(it->key,it->playAt,it->data);
                bus->submit(it->data,it->playAt,id);
            }
            packets.erase(it);
        }
    }
};

class OutputPicker final : public QComboBox {
public:
    std::function<void()> refresh;
    void showPopup() override {
        if(refresh) refresh();
        QComboBox::showPopup();
    }
};

class RoomPage final : public QWidget {
    Receive* receive;
    QPointer<QPushButton> stripTx[2], mic[2];
    unsigned voiceMask() const {
        unsigned mask=0;
        for(int i=0;i<2;++i)if(mic[i] && mic[i]->isChecked())mask|=1u<<i;
        return mask;
    }
    QPointer<LocalTrackGroupView> inputGroups[2];
    unsigned pendingMask=0, lobbyMask=0;
    // Only the inputs armed on room entry can show Preparing. Pending sends
    // during a jam still follow the interval clock without re-entering that state.
    unsigned entryMask=0;
    void syncTransmit(){
        entryMask &= (activeMask | pendingMask);
        auto* server=joined && !ended && client?client->getCurrentServer():nullptr;
        for(int i=0;i<2;++i)if(auto* button=stripTx[i].data()){
            QSignalBlocker quiet(button);
            const unsigned bit=1u<<i;
            const bool preparing=joined && !ended && (entryMask&bit);
            button->setChecked(((ended?lobbyMask:(activeMask|pendingMask))&bit)!=0);
            if(auto* group=inputGroups[i].data()){
                if(group->isPreparingToTransmit()!=preparing)group->setPreparingStatus(preparing);
            }
            sendEnabled[i]->setChecked(button->isChecked());
            // A pending send can always be cancelled, even with the DAW stopped.
            button->setEnabled(ended || ((!i || dual) && (!server || server->getMaxChannels()>i)));
        }
    }
    QVariantMap prefs;
    void remember(const QString& key,const QVariant& value) {
        prefs.insert(key,value);
        if(savePrefs) savePrefs(prefs);
    }
    QString roomKey;
    void resettable(QSlider* control,int value) {
        control->setProperty("neutralValue",value);
        control->installEventFilter(this);
        control->setToolTip(control->toolTip()+tr(" - double-click to reset"));
    }
    bool eventFilter(QObject* object,QEvent* event) override {
        if (object->property("vst3VoteControl").toBool() &&
            (event->type()==QEvent::KeyPress || event->type()==QEvent::ShortcutOverride)) {
            auto* key=static_cast<QKeyEvent*>(event);
            if (key->key()==Qt::Key_Return || key->key()==Qt::Key_Enter) {
                key->accept();
                if (event->type()==QEvent::KeyPress && !key->isAutoRepeat()) {
                    auto* spin=qobject_cast<QSpinBox*>(object);
                    if (!spin) spin=qobject_cast<QSpinBox*>(object->parent());
                    if (spin) {
                        spin->interpretText();
                        if (auto* button=qobject_cast<QPushButton*>(spin->property("vst3VoteButton").value<QObject*>())) button->click();
                    }
                }
                return true;
            }
        }
        if(event->type()==QEvent::MouseButtonDblClick && adjustment && object->property("resetMidiOffset").toBool()){
            adjustment->setValue(0);return true;
        }
        if(event->type()==QEvent::MouseButtonDblClick && object->property("visualBeat").toBool() && floatTrigger){
            floatTrigger->click(); return true;
        }
        if(event->type()==QEvent::MouseButtonDblClick && object->property("neutralValue").isValid()){
            if(auto* control=qobject_cast<QSlider*>(object)){
                control->setValue(object->property("neutralValue").toInt());
                return true;
            }
        }
        return QWidget::eventFilter(object,event);
    }
    QSpinBox *tempoBpm=nullptr,*tempoBpi=nullptr;
    struct VoteState {
        QTimer expiry, chatExpiry;
        QPushButton* chatButton=nullptr;
        int candidate=0;
        void dismiss(){
            chatExpiry.stop();
            candidate=0;
            if(chatButton) chatButton->hide();
        }
        int current=0, proposed=0;
        bool accepted=false;
    };
    VoteState bpmVote,bpiVote;
    void sendVote(bool bpi,int target,int seconds){
        if(!joined || ended) return;
        auto& v=bpi?bpiVote:bpmVote;
        v.dismiss();
        if(target!=v.current) showVote(bpi,target,seconds,false);
        else clearVote(bpi);
        if(bpi) client->voteToChangeBPI(target);
        else client->voteToChangeBPM(target);
        logLine(tr("Voted for %1 %2").arg(target).arg(bpi?tr("BPI"):tr("BPM")));
    }
    void clearVote(bool bpi){
        auto& v=bpi?bpiVote:bpmVote;
        auto* field=bpi?tempoBpi:tempoBpm;
        const bool restore=!v.proposed || field->value()==v.proposed || v.accepted;
        v.expiry.stop();
        v.proposed=0;v.accepted=false;
        field->setStyleSheet(QString());field->setToolTip(QString());
        if(restore && v.current>0)field->setValue(v.current);
    }
    void showVote(bool bpi,int target,int seconds,bool accepted){
        auto& v=bpi?bpiVote:bpmVote;
        auto* field=bpi?tempoBpi:tempoBpm;
        v.proposed=target;v.accepted=accepted;
        field->setValue(target);
        field->setStyleSheet("QSpinBox, QSpinBox QLineEdit { color: #ed4141; font-weight: bold; }");
        field->setToolTip(accepted?tr("Accepted. Changes on beat 1."):tr("Waiting for enough votes."));
        v.expiry.start(seconds*1000);
    }
    void serverValue(bool bpi,int n){
        auto& v=bpi?bpiVote:bpmVote;
        if(n<=0 || n==v.current)return;
        const bool initial=v.current==0;
        v.dismiss();
        v.current=n;
        if(initial || !receive || (bpi?receive->beats.load():receive->roomTempo.load())==n)clearVote(bpi);
        else showVote(bpi,n,32,true);
    }
    QLineEdit* channelName=nullptr;
    QLineEdit* localNames[2]{};
    QCheckBox* sendEnabled[2]{};
    QProgressBar* localLevel[2]{};
    bool dual=false;
    unsigned activeMask=0;
    QString outgoingName(int i=0) const {
        auto text=localNames[i]->text().simplified();
        text.remove(QChar(0));
        while(text.toUtf8().size()>31) text.chop(1);
        if(!text.isEmpty() && text.at(text.size()-1).isHighSurrogate()) text.chop(1);
        return text.isEmpty()?(i?QStringLiteral("Channel 2"):QStringLiteral("REAPER")):text;
    }
    VideoPanel* video=nullptr;
    bool cameraRequested=false;
    static constexpr int videoWire=1; // NINJAM channels are zero-based.
    static int requiredChannels(unsigned mask,bool sharing) {
        return (sharing || (mask&2u)) ? 2 : 1;
    }
    QByteArray videoUpload;
    void finishVideo(){
        const auto id=videoUpload;
        videoUpload.clear();
        if(!id.isEmpty() && joined && !ended && client)
            client->sendIntervalPart(id,QByteArray(),true);
    }
    // Registration follows the configured strips, even when both sends are off.
    void announce() {
        if(!joined || ended || !receive || !client)return;
        const auto server=client->getCurrentServer();
        if(!server || !server->getMaxChannels())return;
        QList<ChannelMetadata> list;
        const bool sharing=video && video->sharing;
        const int inputs=dual && !cameraRequested && !sharing && server->getMaxChannels()>=2 ? 2 : 1;
        for(int i=0;i<inputs;++i){
            ChannelMetadata channel{};
            channel.name=outgoingName(i);
            channel.voiceChatActivated=(voiceMask()&(1u<<i))!=0;
            list.append(channel);
        }
        if(sharing && server->getMaxChannels()>=2){
            ChannelMetadata camera{};
            camera.name=QStringLiteral("Video");
            list.append(camera);
        }
        client->sendNewChannelsListToServer(list);
    }
    QByteArray uploads[2];
    bool announced=false;
    double txPeriod=0;
    std::function<float()> quality;
    void finishInput(int i) {
        // Close only this GUID. Leave the other input on its existing beat grid.
        auto& tx=receive->local[i].encoder;
        const auto id=uploads[i];
        uploads[i].clear();
        const auto tail=tx.finishUpload();
        if(!id.isEmpty() && !client->backlogged()){
            client->sentBytes+=tail.size();
            if(tail.isEmpty())client->sendIntervalPart(id,QByteArray(),true);
            for(int pos=0;pos<tail.size() && !ended;pos+=4096)
                client->sendIntervalPart(id,tail.mid(pos,4096),pos+4096>=tail.size());
        }
    }
    void endTx(bool notify) {
        const bool wasOn=announced;
        announced=false;
        activeMask=pendingMask=entryMask=0;
        const bool finish=notify && wasOn && joined && receive && !client->backlogged();
        QByteArray endings[2];
        if(receive){
            receive->sending.store(0);
            for(int i=0;i<2;++i)if(finish && !uploads[i].isEmpty())
                endings[i]=receive->local[i].encoder.finishUpload();
            receive->stopLocal();
        }
        for(auto* meter:localLevel)if(meter)meter->setValue(0);
        syncTransmit();

        // Mute is not channel deletion. Leave the mixer strips registered
        // and close only streams already advertised to the server.
        for(int i=0;i<2;++i){
            const auto id=uploads[i];
            uploads[i].clear();
            const auto& bytes=endings[i];
            if(id.isEmpty())continue;
            if(bytes.isEmpty()){
                // Close the audio GUID before this slot can be announced as video.
                if(notify && joined && !ended && client)
                    client->sendIntervalPart(id,QByteArray(),true);
                continue;
            }
            client->sentBytes+=bytes.size();
            for(int pos=0;pos<bytes.size() && joined && !ended;pos+=4096)
                client->sendIntervalPart(id,bytes.mid(pos,4096),pos+4096>=bytes.size());
        }
        if(joined && !ended) showActivity(tr("Joined as %1. Audio transmission off.").arg(nickname));
    }
    void startTx(unsigned mask) {
        if(receive && receive->follow.load()==Receive::Waiting){
            endTx(true);
            logLine(tr("Start DAW playback before transmitting."));
            return;
        }
        if(!joined || ended || !receive){endTx(true);return;}
        auto* server=client->getCurrentServer();
        txPeriod=server && server->getMaxChannels() && server->getBpm()?60000.*server->getBpi()/server->getBpm():0;
        if(!server || !mask || (cameraRequested && (mask&2u)) || server->getMaxChannels()<requiredChannels(mask,video && video->sharing)){
            endTx(true);
            logLine(!mask?tr("Select a send in Local channels."):tr("The server does not allow this many channels."));
            return;
        }
        if(!receive->arm(txPeriod,quality(),mask,voiceMask())) {
            endTx(true);
            status->setText(tr("Transmission off. Check tempo and sample rate."));
            return;
        }
        activeMask=mask;announced=true;
        syncTransmit();
        showActivity((voiceMask()&mask)?tr("Voice armed. Streaming as host audio arrives."):tr("Transmit armed. Waiting for the next interval."));
    }
    QSet<QString> blockedNames;
    QHash<QString,QPointer<QAction>> blockActions;
    void setChatBlocked(const QString& name,bool on) {
        if (on) blockedNames.insert(name);
        else blockedNames.remove(name);
        if (auto* action=blockActions.value(name).data()) {
            QSignalBlocker guard(action);
            action->setChecked(on);
        }
    }
    recorder::ClipSession clips;
    qint64 recordedBoundary = -1;
    unsigned recordedGeneration = 0;
    QString clipFolder() const {
        return prefs.value("clipFolder",QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
                           + "/Jamtaba Classic/Jams").toString();
    }
    void updateRecording() {
        if (!joined || ended || !receive || !prefs.value("recordClips",false).toBool() || clips.error()) return;
        Receive::LoopGrid grid;
        if (!receive->loopGrid(grid)) return;
        if (!clips.active() && !clips.start(clipFolder())) return;
        if (grid.first!=recordedBoundary || grid.generation!=recordedGeneration) {
            recordedBoundary=grid.first;
            recordedGeneration=grid.generation;
            clips.interval(grid.bpm,grid.bpi);
        }
        clips.playRemote(grid.last-1);
    }
#ifdef JAMTABA_PHONE_QR_TEST
    Sync06Window *monitor = nullptr;
    QPushButton *monitorButton = nullptr;
    struct ScheduledSync { QString who, guid; qint64 at; unsigned generation; };
    QList<ScheduledSync> pendingSync;
    qint64 syncFirst = -1;
    unsigned syncGeneration = 0;
    void updateSync() {
        if (!monitor || !joined || ended || !receive || receive->rate<=0) return;
        Receive::LoopGrid grid;
        if (!receive->loopGrid(grid)) return;
        if (syncFirst==grid.first && syncGeneration==grid.generation) return;
        syncFirst=grid.first;
        syncGeneration=grid.generation;
        // Use the VST3 playback schedule, not the time of network arrival.
        for (int i=pendingSync.size()-1;i>=0;--i) {
            const auto &item=pendingSync.at(i);
            if (item.generation==grid.generation && item.at>grid.first) continue;
            if (item.generation==grid.generation && item.at==grid.first)
                emit client->sync06Audio(item.who,item.guid);
            pendingSync.removeAt(i);
        }
        const auto elapsed=qRound64(1000.0*(grid.now-grid.first)/receive->rate);
        monitor->boundary(QDateTime::currentMSecsSinceEpoch()-elapsed,grid.bpm,grid.bpi);
    }
#endif
    void drainTx() {
#ifdef JAMTABA_PHONE_QR_TEST
        updateSync();
#endif
        updateRecording();
        if(pendingMask && joined && !ended && receive && receive->follow.load()!=Receive::Waiting){
            auto* server=client->getCurrentServer();
            if(!server || !server->getBpm() || !server->getBpi())return;
            if(!dual || cameraRequested || server->getMaxChannels()<2)
                pendingMask&=1u;
            if(!server->getMaxChannels())pendingMask=0;
            syncTransmit();
            const unsigned start=pendingMask;
            pendingMask=0;
            if(start)startTx(start);
            else status->setText(tr("Transmission off. No available audio channel."));
        }
        if(!announced || !joined || ended || !receive) return;
        for(int iChannel=0;iChannel<2;++iChannel){
        if(!(activeMask&(1u<<iChannel)))continue;
        auto& tx=receive->local[iChannel].encoder;
        auto& upload=uploads[iChannel];
        tx.setQuality((voiceMask()&(1u<<iChannel))?vorbis::EncoderQualityLow:quality());
        if(tx.failed.load() || !tx.enabled() || client->backlogged()) {
            endTx(true);
            status->setText(tr("Transmission stopped. Check connection and audio load."));
            return;
        }
        const int level=tx.peak.exchange(0);
        localLevel[iChannel]->setValue(level);
        for(const auto& part:tx.take()) {
            if(!announced || ended) break;
            if (!(voiceMask() & (1u<<iChannel)))
                clips.local(iChannel,part.bytes,part.first,part.last);
            if(part.first) {
                if(entryMask&(1u<<iChannel)){
                    entryMask&=~(1u<<iChannel);
                    syncTransmit();
                }
                upload=QUuid::createUuid().toRfc4122();
                client->sendIntervalBegin(upload,quint8(iChannel),true);
#ifdef JAMTABA_PHONE_QR_TEST
                if (!(voiceMask() & (1u<<iChannel)))
                    emit client->sync08Upload(QString::fromLatin1(upload.toHex()),iChannel);
#endif
                showActivity((voiceMask()&activeMask)?tr("Transmitting voice as %1").arg(nickname):tr("Transmitting REAPER audio as %1").arg(nickname));
            }
            client->sentBytes+=part.bytes.size();
            for(int i=0;announced && i<part.bytes.size();i+=4096)
                client->sendIntervalPart(upload,part.bytes.mid(i,4096),part.last && i+4096>=part.bytes.size());
            if(part.last) {
                if(announced && part.bytes.isEmpty()) client->sendIntervalPart(upload,QByteArray(),true);
                upload.clear();
            }
        }
        }
    }
    RoomClient* client = nullptr;
    QPushButton *retry, *licence;
    QFile roomLog;
    QDateTime logStart;
    QAction* autoSaveChat=nullptr;
    QString chatFolder() const {
        const auto docs=QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        return docs.isEmpty()?QString():QDir(docs).filePath("Jamtaba Classic/Chat Logs");
    }
    void archiveMessage(QString line){
        if(!joined || !autoSaveChat || !autoSaveChat->isChecked())return;
        const auto now=QDateTime::currentDateTime();
        auto failed=[this]{
            roomLog.close();
            autoSaveChat->setChecked(false);
            logLine(tr("Could not write the room chat log. Check the Documents folder and enable saving again."));
        };
        if(!roomLog.isOpen()){
            const auto dir=chatFolder();
            if(dir.isEmpty() || !QDir().mkpath(dir)){failed();return;}
            auto name=roomKey.left(80);
            name.replace(QRegularExpression("[^A-Za-z0-9_.-]"),"_");
            const auto stamp=(logStart.isValid()?logStart:now).toString("yyyy-MM-dd_HH-mm-ss");
            const auto base=QDir(dir).filePath(stamp+"_"+name);
            for(int n=0;n<100;++n){
                roomLog.setFileName(base+(n?"_"+QString::number(n):QString())+".txt");
                if(roomLog.open(QIODevice::WriteOnly|QIODevice::NewOnly))break;
                if(!QFile::exists(roomLog.fileName()))break;
            }
            if(!roomLog.isOpen()){failed();return;}
        }
        line.replace("\r\n","\n").replace('\r','\n').replace("\n","\r\n    ");
        const auto bytes=("["+now.toString("yyyy-MM-dd HH:mm:ss")+"] "+line+"\r\n").toUtf8();
        if(roomLog.write(bytes)!=bytes.size() || !roomLog.flush())failed();
    }
    static QString chatHtml(const QString& message){
        static const QRegularExpression links(QStringLiteral(R"rx(https?://[^\s<>"']+)rx"),QRegularExpression::CaseInsensitiveOption);
        auto matches=links.globalMatch(message);
        QString result;int pos=0;
        while(matches.hasNext()){
            const auto match=matches.next();
            result+=message.mid(pos,match.capturedStart()-pos).toHtmlEscaped();
            QString link=match.captured();
            while(!link.isEmpty() && QStringLiteral(".,;!?)").contains(link.back()))link.chop(1);
            const auto safe=link.toHtmlEscaped();
            result+="<a style='color:#163f84' href='"+safe+"'>"+safe+"</a>";
            pos=match.capturedStart()+link.size();
        }
        result+=message.mid(pos).toHtmlEscaped();
        return result.replace("\n","<br>");
    }
    void logLine(const QString& text,const QString& author=QString()) {
        const int sep=text.indexOf(": ");
        const auto sender=sep>0?text.left(sep):tr("Room");
        const auto message=sep>0?text.mid(sep+2):text;
        history->ensurePolished();
        const auto bg=sep<0 && history->systemColor.isValid()?history->systemColor:history->bubbleColor;
        const auto color=bg.isValid()?bg.name():(sep<0?QStringLiteral("#dce2ec"):QColor::fromHsv(int(::qHash(sender)%360),65,250).name());
        const auto ink=history->messageColor.isValid()?history->messageColor.name():QStringLiteral("#101b2a");
        const auto authorInk=history->authorColor.isValid()?history->authorColor.name():ink;
        const auto timeInk=history->timestampColor.isValid()?history->timestampColor.name():ink;
        QString displayName=sender.toHtmlEscaped();
        if(!author.isEmpty() && musicians.contains(author)){
            const auto token=QString::fromLatin1(QCryptographicHash::hash(author.toUtf8(),QCryptographicHash::Sha256).toHex());
            displayName="<a style='color:"+authorInk+"' href='musician:"+token+"'>"+displayName+"</a>";
        }
        auto html=QStringLiteral("<table cellspacing='3' cellpadding='6'><tr><td bgcolor='%1'><font color='%5'><b><font color='%6'>%2</font></b> &nbsp;<font color='%7'><small>%3</small></font><br>%4</font></td></tr></table>")
            .arg(color,displayName,QTime::currentTime().toString("HH:mm:ss"),chatHtml(message),ink,authorInk,timeInk);
        auto* scroll=history->verticalScrollBar();
        const int old=scroll->value();
        const bool follow=old>=scroll->maximum()-3;
        bubbles.append(html);
        if(bubbles.size()>250) {
            bubbles.removeFirst();
            renderChat();
        } else {
            if(!chatTimes) html.remove(QRegularExpression("<small>[^<]*</small>"));
            history->append(html);
        }
        scroll->setValue(follow?scroll->maximum():old);
    }
    QTimer watchdog;
    void* clockPort=nullptr;
    QPointer<QPushButton> transportSwitch;
    QPointer<QPushButton> hostButton,floatTrigger;
    QString syncLabel() const {
        const auto host=QFileInfo(QCoreApplication::applicationFilePath()).completeBaseName();
        return host.compare(QStringLiteral("reaper"),Qt::CaseInsensitive)==0
            ? tr("Sync with Reaper") : tr("DAW Sync");
    }
    QPointer<QSpinBox> adjustment;
    QPointer<QDialog> floatingBeat;
    QString selectedPort;
    int selectedIndex=-1;
    std::thread clockWorker;
    std::atomic<bool> alive{false},transportRequested{false},transportRunning{false},clockError{false};
    std::atomic<unsigned> sent{0},missed{0};
    std::atomic<int> measured{0},jitter{0};
    std::atomic<int> avgJitter{0},maxJitter{0},longSpeed{0};
    std::atomic<bool> resetStats{false};
#ifdef Q_OS_WIN
    void runClock(){
        midiPriority(true);
        qint64 previous=0,windowStart=0;
        int ticks=0,tempoNow=0,peak=0;
        qint64 errors=0,duration=0,gaps=0;
        while(alive.load()){
            if(resetStats.exchange(false)){
                previous=windowStart=errors=duration=gaps=0;ticks=peak=0;
                measured=jitter=avgJitter=maxJitter=longSpeed=0;
                sent=missed=0;receive->expected=0;receive->overflow=0;
            }
            if(!transportRequested.load() && transportRunning.exchange(false)){
                if(!sendTransport(clockPort,false)){clockError=true;break;}
            }
            const unsigned i=receive->readIndex.load();
            if(i==receive->written.load()){
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }
            const auto event=receive->pulsesOut[i%receive->pulsesOut.size()];
            if(event.generation!=receive->outputGeneration.load()){
                ++missed;
                receive->readIndex.store(i+1);
                continue;
            }
            const auto now=Receive::micros();
            if(now<event.us){
                if(event.us-now>1200) std::this_thread::sleep_for(std::chrono::milliseconds(1));
                else std::this_thread::yield();
                continue;
            }
            receive->readIndex.store(i+1);
            const int bpm=event.bpm;
            if(bpm<=0) continue;
            const auto nominal=2500000LL/bpm;
            if(bpm!=tempoNow || (previous && now-previous>nominal*4)){
                tempoNow=bpm; previous=windowStart=0;ticks=peak=0;measured=jitter=0; errors=duration=gaps=0;avgJitter=longSpeed=0;
            }
            if(now-event.us>nominal || (previous && now-previous<nominal/2)){
                ++missed;continue;
            }
            if(event.first && transportRequested.load() && !transportRunning.load()){
                if(!sendTransport(clockPort,true)){++missed;clockError=true;break;}
                transportRunning=true;
            }
            if(!sendClock(clockPort)){++missed;clockError=true;break;}
            ++sent;
            const auto at=Receive::micros();
            if(previous){
                const int err=int(std::abs((at-previous)-nominal));
                peak=qMax(peak,err);maxJitter=qMax(maxJitter.load(),err);
                errors+=err;duration+=at-previous;++gaps;
                avgJitter=int(errors/gaps);
                if(duration>0) longSpeed=qRound(25000000.*gaps/duration);
            }
            previous=at;
            if(!windowStart) windowStart=at;
            else if(++ticks>=48 && at>windowStart){
                measured=qRound(25000000.*ticks/(at-windowStart));
                jitter=peak;peak=ticks=0;windowStart=at;
            }
        }
        if(transportRunning.exchange(false)) sendTransport(clockPort,false);
        midiPriority(false);
    }
#endif
    void disableClock() {
        alive=false;
        if(clockWorker.joinable()) clockWorker.join();
        if(receive && clockPort){
            receive->sendPulses=false;
            ++receive->outputGeneration;
        }
#ifdef Q_OS_WIN
        closeClock(clockPort);
#endif
        selectedPort.clear(); selectedIndex=-1;
        if(receive) receive->midiOffset=0;
        if(adjustment){adjustment->setEnabled(false);adjustment->setValue(0);}
        if(outputs) outputs->setToolTip(tr("MIDI Clock output"));
        clockPort=nullptr;
    }
    QComboBox* outputs=nullptr;
    QLabel *status, *tempo, *topic;
    void showActivity(const QString& detail){
        const auto name=User(nickname).getName();
        status->setText(QCoreApplication::translate("NinjamRoomWindow","Connected as %1").arg(name));
        status->setToolTip(Qt::convertFromPlainText(detail));
    }
    QScrollArea* roster;
    QGridLayout* tracks=nullptr;
    // Zero lays vertical strips side by side. One stacks horizontal rows.
    int columns=0;
    bool autoGrid=false;
    int gridColumns() const {
        // Same 350 px target as NinjamTrackGroupView.
        return qBound(2,width()/350,3);
    }
    void placeGroup(QWidget* frame) {
        const int pos=tracks->count();
        tracks->addWidget(frame,columns?pos/columns:0,columns?pos%columns:pos,
                          columns?Qt::AlignTop:Qt::AlignLeft);
    }
    void resizeEvent(QResizeEvent* event) override {
        QWidget::resizeEvent(event);
        if(!tracks || !autoGrid || columns==gridColumns())return;
        columns=gridColumns();
        // Move existing panels so resizing doesn't restart video or reset meters.
        QList<QWidget*> frames;
        while(auto* item=tracks->takeAt(0)){
            frames.append(item->widget());
            delete item;
        }
        for(auto* frame:frames)placeGroup(frame);
    }
    bool narrow=false;
    void clearTracks() {
        while (auto* item=tracks->takeAt(0)) {
            auto* widget=item->widget();
            widget->hide();
            widget->deleteLater();
            delete item;
        }
    }
    static QLabel* label(const QString& text,int width){
            auto* l=new QLabel;
            l->setTextFormat(Qt::PlainText);
            l->setAlignment(Qt::AlignCenter);
            l->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
            l->setFixedHeight(l->fontMetrics().height()+3);
            l->setText(l->fontMetrics().elidedText(text,Qt::ElideRight,width));
            l->setToolTip(Qt::convertFromPlainText(text));
            return l;
    }
    void resetRoomMix(){
        if(!joined || !receive || musicians.isEmpty())return;
        auto* prompt=new QMessageBox(QMessageBox::Question,tr("Reset remote mixer"),
            tr("Reset volume, pan, boost, low cut, mute and solo for all current musicians in this room? Receive switches and master volume stay unchanged."),
            QMessageBox::Yes|QMessageBox::Cancel,this);
        prompt->setDefaultButton(QMessageBox::Cancel);
        prompt->setAttribute(Qt::WA_DeleteOnClose);
        connect(prompt,&QDialog::finished,this,[this](int result){
            if(result!=QMessageBox::Yes || !joined || !receive)return;
            auto saved=prefs.value("mixers").toMap();
            for(auto it=musicians.cbegin();it!=musicians.cend();++it){
                if(Service::isBotName(User(it.key()).getName()))continue;
                for(int ch:it.value().keys()){
                    const auto key=channelKey(it.key(),ch);
                    const int id=receive->lookup(key);
                    if(id<0)continue;
                    auto& strip=receive->strips[id];
                    strip.gain=100;strip.pan=0;strip.trimDb=0;strip.lowCut=false;strip.solo=false;strip.mute=false;
                    const auto digest=QCryptographicHash::hash((roomKey+QChar(31)+key).toUtf8(),QCryptographicHash::Sha256);
                    saved.remove(QString::fromLatin1(digest.toHex()));
                }
            }
            remember("mixers",saved);
            redraw();
        });
        prompt->open();
    }
    int stripWidth() const { return narrow?90:134; }
    QHBoxLayout* group(const QString& name,const QString& identityKey,int audioCount,bool hasVideo) {
        auto* frame=new QFrame;
        frame->setObjectName("roomGroup");
        frame->setSizePolicy(columns?QSizePolicy::Expanding:QSizePolicy::Fixed,
                             columns?QSizePolicy::Maximum:QSizePolicy::Expanding);
        auto* outer=new QGridLayout(frame);
        outer->setContentsMargins(2,2,2,2);outer->setSpacing(2);
        auto* identity=new QHBoxLayout;
        identity->setSpacing(3);
        auto* names=new QVBoxLayout;
        names->setSpacing(0);
        const int width=(stripWidth()-8)*(columns?1:qMax(1,audioCount));
        names->setContentsMargins(0,0,0,0);
        auto* userLabel=label(name,width);
        if(columns)userLabel->setMinimumWidth(width);
        const auto tint=QColor::fromHsv(int(::qHash(name)%360),65,250);
        userLabel->setObjectName("musicianHeader");
        userLabel->setFixedHeight(userLabel->fontMetrics().height()+6);
        userLabel->setStyleSheet(QStringLiteral("QLabel#musicianHeader {background:qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 %1,stop:0.5 %2,stop:1 %1);border:none;font-weight:bold;}")
            .arg(tint.darker(115).name(),tint.lighter(112).name()));
        userLabel->setToolTip(userLabel->toolTip()+tr(" - right-click for chat and mixer controls"));
        userLabel->setContextMenuPolicy(Qt::ActionsContextMenu);
        auto* copyName=new QAction(tr("Copy username"),userLabel);
        userLabel->addAction(copyName);
        connect(copyName,&QAction::triggered,userLabel,[name]{QApplication::clipboard()->setText(name);});
        auto* directChat=new QAction(tr("Private chat"),userLabel);userLabel->addAction(directChat);
        connect(directChat,&QAction::triggered,userLabel,[this,identityKey]{
            if(joined && musicians.contains(identityKey)) conversation(identityKey,true);
        });
        auto* block = new QAction(tr("Block chat for this session"), userLabel);
        block->setCheckable(true);
        const auto chatName = User(identityKey).getName();
        block->setChecked(blockedNames.contains(chatName));
        blockActions.insert(chatName,block);
        userLabel->addAction(block);
        connect(block,&QAction::toggled,this,[this,chatName](bool on){
            setChatBlocked(chatName,on);
        });
        auto mixerAction=[this,userLabel,identityKey](QString title,int mode){
            auto* action=new QAction(title,userLabel);userLabel->addAction(action);
            connect(action,&QAction::triggered,userLabel,[this,identityKey,mode]{
                if(!joined || !receive || !musicians.contains(identityKey)) return;
                auto all=prefs.value("mixers").toMap();
                for(int ch:musicians.value(identityKey).keys()){
                    const auto key=channelKey(identityKey,ch);
                    const int id=receive->lookup(key);if(id<0)continue;
                    auto& strip=receive->strips[id];
                    const auto hash=QString::fromLatin1(QCryptographicHash::hash((roomKey+QChar(31)+key).toUtf8(),QCryptographicHash::Sha256).toHex());
                    strip.mute=mode==1;
                    if(mode==2){
                        strip.gain=100;strip.pan=0;strip.trimDb=0;strip.lowCut=false;strip.solo=false;
                        all.remove(hash);
                    }else{
                        auto values=all.value(hash).toMap();values.insert("mute",mode==1);
                        if(!all.contains(hash) && all.size()>=256) all.erase(all.begin());
                        all.insert(hash,values);
                    }
                }
                remember("mixers",all);QTimer::singleShot(0,this,[this]{if(joined)redraw();});
            });
        };
        mixerAction(tr("Mute all channels"),1);mixerAction(tr("Unmute all channels"),0);
        mixerAction(tr("Reset musician mix"),2);
        auto* resetAll=new QAction(tr("Reset all remote channels..."),userLabel);
        userLabel->addAction(resetAll);
        connect(resetAll,&QAction::triggered,userLabel,[this]{resetRoomMix();});
        names->addWidget(userLabel);
        auto* place=new QHBoxLayout;
        place->setSpacing(3);
        QPixmap flag;
        if(flagCode) {
            const auto code=flagCode(name).toLower();
            if(code.size()==2) flag.load(":/flags/flags/"+code+".png");
        }
        const auto countryName=country?country(name):QString();
        QLabel* icon=nullptr;
        if(!flag.isNull()){
            icon=new QLabel;
            icon->setToolTip(Qt::convertFromPlainText(countryName));
            icon->setFixedWidth(20);
            icon->setPixmap(flag.scaledToWidth(18,Qt::SmoothTransformation));
            icon->setAlignment(Qt::AlignCenter);
            place->addWidget(icon);
        }
        if(narrow){
            place->setAlignment(Qt::AlignHCenter);
            // Keep adjacent strips aligned even when the flag is unavailable.
            place->addStrut(userLabel->fontMetrics().height());
        }else{
            auto* countryText=label(countryName,width-(flag.isNull()?0:23));
            countryText->setObjectName("countryLabel");
            place->addWidget(countryText,1);
        }
        if (attachPicture) attachPicture(frame,userLabel,name);
        names->addLayout(place);
        identity->addLayout(names,1);
        auto* strips=new QHBoxLayout;
        strips->setSpacing(1);
        if(columns==1){
            strips->setDirection(QBoxLayout::TopToBottom);
            outer->addLayout(identity,0,0,Qt::AlignVCenter);
            outer->addLayout(strips,0,1);
            outer->setColumnStretch(1,1);
        }else if(columns>=2){
            frame->setMinimumHeight(210);
            outer->addLayout(identity,0,hasVideo?1:0,Qt::AlignTop);
            outer->addLayout(strips,hasVideo?1:0,1);
            outer->setColumnStretch(0,1);
        }else{
            outer->addLayout(identity,0,0);
            outer->addLayout(strips,1,0);
            outer->setRowStretch(1,1);
        }
        if(hasVideo){
            auto* display=new RemoteVideoView;
            const int edge=stripWidth();
            display->setFixedSize(edge,qRound(edge*0.75));
            display->setToolTip(tr("Video • Channel 2"));
            if(columns>=2)outer->addWidget(display,0,0,2,1,Qt::AlignCenter);
            else if(columns==1)outer->addWidget(display,0,2,Qt::AlignCenter);
            else outer->addWidget(display,2,0,Qt::AlignHCenter);
            video->attach(identityKey,display);
        }
        placeGroup(frame);
        return strips;
    }
    void addTrack(QHBoxLayout* strips,const QString& key,const QString& channel,const QString& owner,int number) {
        auto* panel=new QFrame;
        const bool horizontal=columns==1;
        panel->setProperty("horizontal",horizontal);
        panel->setObjectName("roomStrip");
        if(!horizontal)panel->setFixedWidth(stripWidth());
        auto* column=new QGridLayout(panel);
        column->setContentsMargins(3,2,3,2);
        column->setSpacing(1);
        auto* title=new QVBoxLayout;
        title->setSpacing(0);
        const QString instrument=channel.section("  ",1).trimmed().toLower();
        QString iconName=instrument;
        for(QString alias:QStringList{"bass","guitar","drums","keyboard","vocals","voice","keys","piano"})
            if(instrument.startsWith(alias+" ")) {iconName=alias;break;}
        if(iconName=="drums") iconName="drum";
        if(iconName=="vocals" || iconName=="voice") iconName="mic";
        if(iconName=="keyboard") iconName="keys";
        if(instrument.startsWith("acoustic guitar"))iconName="ac-guitar";
        if(instrument=="beat" || instrument=="beats")iconName="drum";
        if(instrument=="pad")iconName="pads";
        QPixmap glyph;
        if(!iconName.isEmpty() && !iconName.contains('/') && !iconName.contains('\\') && !iconName.contains('.'))
            glyph.load(":/instruments/"+iconName+".png");
        if(glyph.isNull())glyph.load(":/instruments/jtba.png");
        if(!glyph.isNull()){
            auto* icon=new QLabel;
            const int edge=narrow?24:30;
            icon->setFixedSize(edge+4,edge+2);
            icon->setAlignment(Qt::AlignCenter);
            icon->setToolTip(Qt::convertFromPlainText(channel));
            icon->setStyleSheet("background:transparent;border:none;");
            icon->setPixmap(glyph.scaled(edge,edge,Qt::KeepAspectRatio,Qt::SmoothTransformation));
            title->addWidget(icon,0,Qt::AlignHCenter);
        }
        column->addLayout(title,0,0,horizontal?2:1,1,Qt::AlignCenter);
        strips->addWidget(panel);
        const bool newlyArrived=receive && receive->lookup(key)<0;
        const int id=receive?receive->player(key):-1;
        if(id<0) return;
        auto* t=&receive->strips[id];
        // Keep network identifiers out of saved JSON. Never restore solo or transmit.
        const auto digest=QCryptographicHash::hash((roomKey+QChar(31)+key).toUtf8(),QCryptographicHash::Sha256);
        const auto mixId=QString::fromLatin1(digest.toHex());
        auto saved=prefs.value("mixers").toMap().value(mixId).toMap();
        if(newlyArrived){
            const auto memory=property("vst3Remember").toMap();
            for(const auto& option:saved.keys())
                if(!memory.value(option,true).toBool())saved.remove(option);
        }
        if(newlyArrived && !saved.isEmpty()){
            t->gain=qBound(0,saved.value("volume",100).toInt(),129);
            t->pan=qBound(-100,saved.value("pan",0).toInt(),100);
            t->trimDb=qBound(-12,saved.value("trim",0).toInt(),12);
            t->lowCut=saved.value("cut",false).toBool();
            t->mute=saved.value("mute",false).toBool();
        }
        auto saveMix=[this,t,mixId]{
            auto all=prefs.value("mixers").toMap();
            if(!all.contains(mixId) && all.size()>=256) all.erase(all.begin());
            QVariantMap values;
            values.insert("volume",t->gain.load());
            values.insert("pan",t->pan.load());
            values.insert("trim",t->trimDb.load());
            values.insert("cut",t->lowCut.load());
            values.insert("mute",t->mute.load());
            all.insert(mixId,values);
            remember("mixers",all);
        };
        auto* pan=new QSlider(Qt::Horizontal);
        pan->setRange(-100,100); pan->setValue(t->pan.load());
        pan->setObjectName("panSlider");
        pan->setToolTip(Qt::convertFromPlainText(channel+tr(" - Pan left / right")));
        auto* panRow=new QHBoxLayout;
        panRow->setSpacing(2);
        panRow->addWidget(new QLabel("L"));
        panRow->addWidget(pan,1);
        panRow->addWidget(new QLabel("R"));
        if(horizontal)pan->setMinimumWidth(54);
        column->addLayout(panRow,horizontal?0:1,horizontal?1:0);

        auto* gain=new AudioSlider(panel);
        gain->setObjectName("levelSlider");
        gain->setOrientation(horizontal?Qt::Horizontal:Qt::Vertical);
        gain->setStereo(true);
        gain->setPaintingDbMarkers(true);
        gain->setMinimumWidth(horizontal?140:(narrow?35:60));
        gain->setMinimumHeight(horizontal?22:columns?80:140);
        gain->setSizePolicy(QSizePolicy::Expanding,horizontal?QSizePolicy::Maximum:QSizePolicy::Expanding);
        gain->setToolTip(tr("Channel volume"));
        { QSignalBlocker quiet(gain); gain->setValue(t->gain.load()); }
        resettable(pan,0);
        resettable(gain,100);
        auto* buttons=new QBoxLayout(horizontal?QBoxLayout::RightToLeft:QBoxLayout::TopToBottom);
        buttons->setSpacing(1);
        for(auto* fader:QList<QSlider*>{pan,gain}){
            fader->setContextMenuPolicy(Qt::ActionsContextMenu);
            auto* reset=new QAction(fader==pan?tr("Center pan"):tr("Reset volume to 0 dB"),fader);
            fader->addAction(reset);
            connect(reset,&QAction::triggered,fader,[fader]{fader->setValue(fader->property("neutralValue").toInt());});
        }
        auto* mute=new QPushButton("M");
        auto* solo=new QPushButton("S");
        mute->setObjectName("muteButton");solo->setObjectName("soloButton");
        for(auto* button:{mute,solo}) {
            button->setCheckable(true);
            buttons->addWidget(button,0,Qt::AlignHCenter);
        }
        mute->setToolTip(tr("Mute")); solo->setToolTip(tr("Solo"));
        mute->setChecked(t->mute.load());solo->setChecked(t->solo.load());
        auto* trimBox=new BoostSpinBox(panel);
        if(horizontal)trimBox->setOrientation(Qt::Horizontal);
        trimBox->setBoostDb(t->trimDb.load());
        buttons->addSpacing(4);
        buttons->addWidget(trimBox,0,Qt::AlignHCenter);
        buttons->addSpacing(4);
        connect(trimBox,&BoostSpinBox::boostChanged,panel,[t,saveMix](int db){
            t->trimDb=db;
            saveMix();
        });
        auto* cut=new QPushButton;
        auto* rx=new QPushButton;
        cut->setObjectName("lowCutButton");rx->setObjectName("receiveButton");
        cut->setAccessibleName(tr("Low cut"));rx->setAccessibleName(tr("Receive"));
        auto refreshIcons=[cut,rx]{
            const auto ink=cut->palette().color(QPalette::ButtonText);
            const auto shapes=IconFactory::createLowCutIcons(ink);
            QIcon filter;
            for(int i=0;i<2;++i)filter.addPixmap(QPixmap::fromImage(shapes.at(i)),QIcon::Normal,i?QIcon::On:QIcon::Off);
            cut->setIcon(filter);rx->setIcon(IconFactory::createReceiveIcon(ink));
        };
        QTimer::singleShot(0,panel,refreshIcons);

        for(auto* b:{cut,rx}) {
            b->setIconSize(QSize(15,15));b->setCheckable(true);
            buttons->addWidget(b,0,Qt::AlignHCenter);
            if(b==cut)buttons->addSpacing(4);
        }
        auto* rate=new QLabel("0");
        rate->setObjectName("receiveLabel");rate->setAlignment(Qt::AlignCenter);
        rate->setToolTip(tr("Download rate in kb/s"));
        buttons->addWidget(rate);
        auto* trafficTimer=new QTimer(panel);
        QElapsedTimer elapsed;elapsed.start();
        connect(trafficTimer,&QTimer::timeout,panel,[this,id,rate,elapsed,previous=client->channelBytes[id],refreshIcons,cut,lastInk=QColor()]() mutable {
            const auto ink=cut->palette().color(QPalette::ButtonText);
            if(ink!=lastInk){lastInk=ink;refreshIcons();}
            if(!client || !joined)return;
            const auto now=client->channelBytes[id];
            const auto ms=elapsed.restart();
            if(ms>0 && now>=previous)rate->setText(QString::number((now-previous)*8/quint64(ms)));
            previous=now;
        });
        trafficTimer->start(1000);
        cut->setToolTip(tr("Low cut at 80 Hz"));
        rx->setToolTip(tr("Receive audio from this channel"));
        cut->setChecked(t->lowCut.load());
        rx->setChecked(t->receiving.load());
        connect(cut,&QPushButton::toggled,panel,[t,saveMix](bool on){t->lowCut=on;saveMix();});
        connect(rx,&QPushButton::toggled,panel,[this,t,owner,number](bool on){
            if(!joined || ended || !client) return;
            t->receiving=on;
            if(!on) ++t->version;
            client->setChannelReceiveStatus(owner,quint8(number),on);
        });

        auto* level=gain->createFaderLayout(tr("Channel"), buttons);
        if(horizontal){
            column->addLayout(level,0,2);
            column->addLayout(buttons,1,2,Qt::AlignRight);
            column->setColumnStretch(1,1);
            column->setColumnStretch(2,3);
        }else{
            auto* row=new QHBoxLayout;
            row->setSpacing(2);
            row->addLayout(level,1);
            buttons->insertStretch(0,1);
            row->addLayout(buttons);
            column->addLayout(row,2,0);
            column->setRowStretch(2,1);
        }
        auto* channelTitle=new QLabel;
        channelTitle->setFixedHeight(3);
        channelTitle->setToolTip(Qt::convertFromPlainText(channel));
        column->addWidget(channelTitle,horizontal?1:3,horizontal?1:0);
        connect(pan,&QSlider::valueChanged,panel,[t,saveMix](int v){t->pan=v;saveMix();});
        connect(gain,&QSlider::valueChanged,panel,[t,saveMix](int v){t->gain=v;saveMix();});
        connect(mute,&QPushButton::toggled,panel,[t,saveMix](bool v){t->mute=v;saveMix();});
        connect(solo,&QPushButton::toggled,panel,[t](bool v){t->solo=v;});
        auto* timer=new QTimer(panel);
        connect(timer,&QTimer::timeout,panel,[gain,t,channelTitle,channel,pan]{
            const int channels=t->encodedChannels.load();
            if(channelTitle->property("audioChannels").toInt()!=channels){
                channelTitle->setProperty("audioChannels",channels);
                const auto mode=channels==2?tr("Stereo"):channels==1?tr("Mono"):tr("Waiting");
                channelTitle->setToolTip(Qt::convertFromPlainText(channel+" - "+mode));
                pan->setToolTip(Qt::convertFromPlainText(channel+" - "+mode+tr(" - Pan left / right")));

            }
            const auto levels=t->meter.take();
            gain->setPeak(levels.peakL,levels.peakR,levels.rmsL,levels.rmsR);
            const bool lit=qMax(levels.peakL,levels.peakR)>=.004f;
            if(channelTitle->property("signal").toBool()!=lit){
                channelTitle->setProperty("signal",lit);
                channelTitle->setStyleSheet(lit?"border-bottom:2px solid #24bc8e;":"");
            }
        });
        timer->start(50);
    }
    RoomChatHistory* history;
    QStringList bubbles;
    bool chatTimes=false;
    int chatZoom=0;
    void applyChatSize(QWidget* widget){
        const int size=qBound(6,widget->property("baseChatSize").isValid()?widget->property("baseChatSize").toInt():qMax(9,widget->font().pointSize()),36);
        widget->setProperty("baseChatSize",size);
        widget->setStyleSheet(QStringLiteral("font-size: %1pt;").arg(qBound(6,size+chatZoom,36)));
    }
    void renderChat(){
        auto html=bubbles.join("<br>");
        if(!chatTimes) html.remove(QRegularExpression("<small>[^<]*</small>"));
        history->setHtml(html);
        history->verticalScrollBar()->setValue(history->verticalScrollBar()->maximum());
    }
    QLineEdit* input;
    QPushButton *leave, *send;
    bool joined = false, ended = false;
    QMap<QString, QMap<int, QString>> musicians;
    QString nickname;
    QTabWidget* chats=nullptr;
    QMap<QString,QWidget*> conversations;
    void markUnread(int index,const QString& title){
        if(index<1 || chats->currentIndex()==index)return;
        auto* pane=chats->widget(index);if(!pane)return;
        int n=qMin(999,pane->property("unreadCount").toInt()+1);
        pane->setProperty("unreadCount",n);pane->setProperty("plainTitle",title);
        chats->setTabText(index,QString("(%1) ").arg(n)+title);
    }
    QPlainTextEdit* conversation(const QString& target,bool focus){
        if(target.isEmpty()) return nullptr;
        auto* pane=conversations.value(target,nullptr);
        const auto name=User(target).getName();
        const auto title=name.isEmpty()?tr("Private"):name.left(32).replace("&","&&");
        if(!pane){
            if(conversations.size()>=32){logLine(tr("Close a private tab to open another."));return nullptr;}
            pane=new QWidget;
            conversations.insert(target,pane);
            auto* box=new QVBoxLayout(pane);
            box->setContentsMargins(2,2,2,2);
            auto* heading=new QLabel;
            heading->setTextFormat(Qt::PlainText);
            heading->setWordWrap(true);
            heading->setText(tr("Private - %1").arg(name));
            box->addWidget(heading);
            auto* transcript=new QPlainTextEdit;
            transcript->setObjectName("privateTranscript");
            transcript->setReadOnly(true);
            applyChatSize(transcript);
            transcript->setMaximumBlockCount(250);
            box->addWidget(transcript,1);
            auto* bar=new QHBoxLayout;
            auto* draft=new QLineEdit;
            draft->setObjectName("vst3PrivateMessage");
            draft->setMaxLength(400);
            draft->setPlaceholderText(tr("Private message"));
            auto* reply=new QPushButton(tr("Send"));
            bar->addWidget(draft,1);bar->addWidget(reply);
            box->addLayout(bar);
            connect(draft,&QLineEdit::returnPressed,reply,&QPushButton::click);
            connect(reply,&QPushButton::clicked,pane,[this,draft,transcript,target]{
                const auto text=draft->text().trimmed();
                if(text.isEmpty()) return;
                if(!joined || ended || !musicians.contains(target)){
                    transcript->appendPlainText(tr("Not sent. This musician is unavailable."));
                    return;
                }
                client->sendPrivateChatMessage(text,target);
                transcript->appendPlainText(tr("You: %1").arg(text));
                draft->clear();
            });
            chats->addTab(pane,title);
        }
        if(focus){
            chats->setCurrentWidget(pane);
            pane->findChild<QLineEdit*>()->setFocus();
        } else if(chats->currentWidget()!=pane) {
            markUnread(chats->indexOf(pane),title);
        }
        return pane->findChild<QPlainTextEdit*>();
    }
    QLabel* line(QVBoxLayout* layout) {
        auto* l = new QLabel(this);
        l->setTextFormat(Qt::PlainText);
        l->setWordWrap(true);
        layout->addWidget(l);
        return l;
    }
public:
    void setRecording(bool enabled,const QString& folder) {
        prefs.insert("clipFolder",folder);
        remember("recordClips",enabled);
        recordedBoundary=-1;
        if(enabled && joined && !ended) clips.start(folder);
        else clips.stop();
    }

    std::function<void(const QVariantMap&)> savePrefs;
    std::function<QString(const QString&)> country,flagCode;
    std::function<void(QWidget*,QWidget*,const QString&)> attachPicture;
    QMap<QString, QPair<QString,QString>> displayedLocations;
    QMap<QString, QPair<QString,QString>> locations() const {
        QMap<QString, QPair<QString,QString>> result;
        if (country && flagCode)
            for (auto it=musicians.cbegin(); it!=musicians.cend(); ++it) {
                const QString name=User(it.key()).getName();
                result.insert(name,qMakePair(country(name),flagCode(name)));
            }
        return result;
    }
    void refreshLocations() {
        if (joined && displayedLocations!=locations()) redraw();
    }
    void redraw() {
        displayedLocations=locations();
        clearTracks();
        tracks->setAlignment(columns?Qt::AlignTop:Qt::AlignLeft);
        int musicianCount=0;
        for (auto it = musicians.cbegin(); it != musicians.cend(); ++it) {
            const User user(it.key());
            if (Service::isBotName(user.getName())) continue;
            ++musicianCount;
            const auto& channels=it.value();
            if(channels.isEmpty()) continue;
            const bool hasVideo=channels.contains(videoWire) && client->videoUsers.contains(it.key());
            if(hasVideo && !video && channels.size()==1)continue;
            auto* strips=group(user.getName(),it.key(),channels.size()-(hasVideo?1:0),hasVideo && video);
            for(auto ch=channels.cbegin(); ch!=channels.cend(); ++ch) {
                if(hasVideo && ch.key()==videoWire)continue;
                const QString label=ch.value().trimmed().isEmpty()
                    ? tr("Channel %1").arg(ch.key()+1)
                    : QString::number(ch.key()+1) + "  " + ch.value();
                addTrack(strips,channelKey(it.key(),ch.key()),label,it.key(),ch.key());
            }
        }
        tempo->setToolTip(tr("Other musicians: %1").arg(musicianCount));
    }
private:
    void stop(const QString& reason) {
        if (ended) return;
        ended = true;
        blockedNames.clear();
        clips.stop();
        recordedBoundary=-1;
        if(video)video->shutdown();
        videoUpload.clear();
        if (directoryRoomState) directoryRoomState(false);
        endTx(false);
        setProperty("loopRoomActive",false);
        joined = false;
        if(transferRates)transferRates(false,0,0);
        for(auto& group : inputGroups)
            if(group) group->setInstrumentEditingEnabled(true);
        roomLog.close();
        bpmVote.dismiss();bpiVote.dismiss();
        clearVote(false);clearVote(true);
        watchdog.stop();
        disableClock();
        if(outputs) outputs->setCurrentIndex(0);
        if(transportSwitch) transportSwitch->setChecked(false);
        if(floatingBeat) floatingBeat->close();
#ifdef JAMTABA_PHONE_QR_TEST
        if (monitor) { monitor->hide(); monitor->endRoom(); }
        monitorButton->setEnabled(false);
        pendingSync.clear();
#endif
        client->leaveServer();
        if (receive) receive->reset();
        status->setText(reason);
        input->setEnabled(false);
        send->setEnabled(false);
        leave->setText(tr("Back to rooms"));
        if(chats) while(chats->count()>2){
            auto* pane=chats->widget(2);
            chats->removeTab(2);pane->deleteLater();
        }
        conversations.clear();
        musicians.clear();
        clearTracks();
        tempo->setToolTip(QString());
        status->setToolTip(QString());
        topic->clear();
        tempo->clear();
        retry->show();
    }
public:
    QWidget* roomSidebar=nullptr;
    QDialog* editInputs=nullptr;
    QPushButton* toggleInput=nullptr;
    QComboBox* sources[2]{};
    QPointer<InstrumentsButton> stripIcons[2];
    QPushButton* solos[2]{};

    std::function<void(bool)> reflectDual;
    void linkInput(int i,QWidget* group){
        if(!group || !sources[i])return;
        auto* name=group->findChild<QLineEdit*>("stripName");
        auto* source=group->findChild<QComboBox*>("stripRoute");
        auto* field=localNames[i];
        auto* tx=group->findChild<QPushButton*>("xmitButton");
        stripTx[i]=tx;
        inputGroups[i]=qobject_cast<LocalTrackGroupView*>(group);
        if(inputGroups[i] && !ended) inputGroups[i]->setInstrumentEditingEnabled(false);
        if(tx && tx->isChecked()){
            lobbyMask|=1u<<i;
            if(!i || dual)pendingMask|=1u<<i;
        }
        mic[i]=group->findChild<QPushButton*>("voiceChatButton");
        if(mic[i])connect(mic[i].data(),&QPushButton::toggled,this,[this,i](bool){
            if(!joined || ended)return;
            if(!(activeMask&(1u<<i))){announce();return;}
            finishInput(i);
            if(ended)return;
            const bool voice=mic[i]->isChecked();
            if(client->backlogged() || !receive->startInput(i,quality(),voice)){
                endTx(true);
                logLine(tr("Could not switch voice mode. Transmission stopped."));
                return;
            }
            announce();
            showActivity(voice?tr("Voice mode on for input %1.").arg(i+1)
                                 :tr("Input %1 returns to music on the next interval.").arg(i+1));
        });
        stripIcons[i]=group->findChild<InstrumentsButton*>("instrumentsButton");
        connect(tx,&QPushButton::clicked,this,[this,i](bool checked){
            const unsigned bit=1u<<i;
            if(ended){
                lobbyMask=checked?(lobbyMask|bit):(lobbyMask&~bit);
                return;
            }
            const unsigned selected=activeMask|pendingMask;
            const unsigned next=checked?(selected|bit):(selected&~bit);
            const auto server=client->getCurrentServer();
            if(checked && joined && (!server || server->getMaxChannels()<requiredChannels(next,video && video->sharing))){
                syncTransmit();
                logLine(tr("No free server channel for another audio send."));
                return;
            }
            // Only the first send arms the room clock. An additional input
            // joins that grid without interrupting the existing upload.
            if(checked && activeMask && !(activeMask&bit)){
                if(!receive->startInput(i,quality(),(voiceMask()&bit)!=0)){
                    syncTransmit();
                    logLine(tr("Could not start this audio channel."));
                    return;
                }
                receive->sending.fetch_or(bit);
                activeMask|=bit;
            }else if(!checked && (activeMask&bit)){
                if(!next){
                    endTx(true);
                }else{
                    receive->sending.fetch_and(~bit);
                    activeMask&=~bit;
                    finishInput(i);
                    localLevel[i]->setValue(0);
                }
            }else if(!activeMask){
                pendingMask=next;
            }
            lobbyMask=checked?(lobbyMask|bit):(lobbyMask&~bit);
            syncTransmit();
            if(joined && checked)showActivity(tr("Transmit armed."));
        });
        syncTransmit();

        name->setText(field->text());
        connect(field,&QLineEdit::textChanged,name,&QLineEdit::setText);
        connect(name,&QLineEdit::editingFinished,field,[name,field]{
            field->setText(name->text());
            field->editingFinished();
        });
        source->setCurrentIndex(sources[i]->currentIndex());
        connect(source,QOverload<int>::of(&QComboBox::currentIndexChanged),sources[i],&QComboBox::setCurrentIndex);
        connect(sources[i],QOverload<int>::of(&QComboBox::currentIndexChanged),source,&QComboBox::setCurrentIndex);

    }
    QVBoxLayout* masterDock=nullptr;
    QWidget* roomBottom=nullptr;
    QPushButton* foldButton=nullptr;
    QPushButton* leaveButton() const { return leave; }
    void bindTransmit(std::function<float()> getQuality) {
        if(!receive)return;

        quality=getQuality;

        auto* timer=new QTimer(this);
        connect(timer,&QTimer::timeout,this,&RoomPage::drainTx);
        timer->start(15);
    }
    void setCameraEnabled(bool enabled){
        cameraRequested=video && enabled;
        if(!video)return;
        // Close the second audio upload before advertising the legacy Video slot.
        if(enabled && dual && toggleInput)toggleInput->click();
        if(toggleInput)toggleInput->setEnabled(!enabled);
        if(!joined || ended || !client)return;
        auto* server=client->getCurrentServer();
        if(enabled && (!server || server->getMaxChannels()<2 || dual || (activeMask&2u))){
            logLine(tr("Video requires channel 2. Camera transmission is off."));
            return;
        }
        if(enabled==video->sharing)return;
        if(!enabled)finishVideo();
        video->setSharing(enabled);
        announce();
    }
    void submitCameraFrame(const QImage& frame){
        if(video && joined && !ended)video->submitFrame(frame);
    }
    std::function<void(bool,qint64,qint64)> transferRates;
    std::function<void(bool)> directoryRoomState;
    ~RoomPage() override {
        if(video){delete video;video=nullptr;}
        if(directoryRoomState)directoryRoomState(false);
        disableClock();
        if(!ended && receive){ended=true;endTx(false);receive->reset();}
    }
    RoomPage(QTabWidget* tabs, const QString& host, int port, const QString& name, Receive* bus=nullptr,QVariantMap settings={},QString password={},bool enableVideo=true)
        : QWidget(tabs), receive(bus) {
        prefs=settings;
        roomKey=host.toLower()+":"+QString::number(port);
        setObjectName("vst3RoomPage");

        auto* layout = new QVBoxLayout(this);
        auto* top = new QHBoxLayout;
        tempo = new QLabel(this);
        leave = new QPushButton(tr("Cancel"), this);
        leave->setObjectName("vst3LeaveRoom");
        // Match the standalone room's two-line identity and tempo header.
        auto* identity=new QVBoxLayout;
        identity->setSpacing(0);
        status=line(identity);
        status->setObjectName("labelUserName");
        tempo->setObjectName("labelBpmBpi");
        identity->addWidget(tempo);
        top->addLayout(identity,1);
        top->setSpacing(4);

        auto* recording=new QLabel(this);
        recording->setObjectName("recordingIndicator");
        recording->setStyleSheet("color: #ef3038; background: transparent; font-weight: bold;");
        recording->setAccessibleName(tr("Recording"));
        recording->setToolTip(tr("Recording music channels to clipsort.log"));
        recording->hide();
        top->addWidget(recording);
        auto* stats=new QTimer(this);
        QElapsedTimer elapsed; elapsed.start();
        connect(stats,&QTimer::timeout,this,[this,recording,elapsed]() mutable {
            const auto ms=qMax<qint64>(1,elapsed.restart());
            recording->setVisible(joined && (clips.active() || clips.error()));
            recording->setText(clips.error()?tr("REC failed"):QString(QChar(0x25cf)));
            if(!joined)return;
            if(transferRates)transferRates(true,8*client->sentBytes/ms,8*client->receivedBytes/ms);
            client->sentBytes=client->receivedBytes=0;
        });
        stats->start(1000);
        // Use the standalone room's resources and stylesheet selectors.
        auto buttonGroup=[top]{
            auto* row=new QHBoxLayout;
            row->setSpacing(0);
            top->addLayout(row);
            return row;
        };
        auto addChoice=[this](QHBoxLayout* row,QButtonGroup* choices,int id,
                              const char* name,const char* icon,const QString& tip){
            auto* b=new QToolButton(this);
            b->setObjectName(QString::fromLatin1(name));
            b->setIcon(QIcon(QStringLiteral(":/images/")+QString::fromLatin1(icon)));
            b->setToolTip(tip);
            b->setAccessibleName(tip);
            b->setSizePolicy(QSizePolicy::Fixed,QSizePolicy::MinimumExpanding);
            b->setCheckable(true);
            choices->addButton(b,id);
            row->addWidget(b);
            return b;
        };
        auto* layouts=new QButtonGroup(this);
        auto* arrangement=buttonGroup();
        auto* vertical=addChoice(arrangement,layouts,1,"buttonVerticalLayout","vertical_layout.png",tr("Set tracks layout to vertical"));
        auto* horizontal=addChoice(arrangement,layouts,0,"buttonHorizontalLayout","horizontal_layout.png",tr("Set tracks layout to horizontal"));
        auto* grid=addChoice(arrangement,layouts,2,"buttonGridLayout","grid_layout.png",tr("Set tracks layout to grid"));
        const int savedGrid=qBound(0,prefs.value("grid",0).toInt(),3);
        // Older builds stored the stacked row mode as "verticalLayout".
        if(prefs.value("verticalLayout").toBool()){
            columns=1;
        }else if(savedGrid){
            autoGrid=prefs.value("autoGrid",false).toBool();
            columns=autoGrid?gridColumns():savedGrid+1;
        }
        (columns==0?vertical:columns==1?horizontal:grid)->setChecked(true);
        auto arrange=[this,grid](int n){
            autoGrid=n<0;
            columns=autoGrid?gridColumns():n;
            if(columns>=2)grid->setChecked(true);
            prefs.insert("verticalLayout",columns==1);
            prefs.insert("autoGrid",autoGrid);
            remember("grid",qMax(0,columns-1));
            redraw();
        };
        connect(vertical,&QToolButton::clicked,this,[arrange]{arrange(0);});
        connect(horizontal,&QToolButton::clicked,this,[arrange]{arrange(1);});
        connect(grid,&QToolButton::clicked,this,[arrange]{arrange(-1);});
        auto* choices=new QMenu(grid);
        for(int n=2;n<=4;++n)
            connect(choices->addAction(tr("%1 columns").arg(n)),&QAction::triggered,this,[arrange,n]{arrange(n);});
        grid->setMenu(choices);
        grid->setPopupMode(QToolButton::MenuButtonPopup);

        auto* stripWidthButtons=new QButtonGroup(this);
        auto* stripSizeRow=buttonGroup();
        auto* wide=addChoice(stripSizeRow,stripWidthButtons,0,"wide","wide.png",tr("Wide tracks"));
        auto* thin=addChoice(stripSizeRow,stripWidthButtons,1,"narrow","narrow.png",tr("Narrow tracks"));
        narrow=prefs.value("narrow",false).toBool();
        (narrow?thin:wide)->setChecked(true);
        connect(thin,&QToolButton::toggled,this,[this](bool on){
            narrow=on; remember("narrow",on); redraw();
        });
        licence = new QPushButton(this);
        licence->setObjectName("licenceButton");
        licence->setIcon(QIcon(":/images/licence.png"));
        licence->setToolTip(tr("Read the server licence"));
        licence->setAccessibleName(licence->toolTip());
        licence->setSizePolicy(QSizePolicy::Fixed,QSizePolicy::MinimumExpanding);
        if(receive && enableVideo){
            video=new VideoPanel(this,*receive);
            video->onFailure=[this]{
                finishVideo();
                if(joined && !ended)announce();
                logLine(tr("Video stopped. Check the connection and toggle the camera to retry."));
            };
            video->sendFrame=[this](const QByteArray& bytes,bool begin){
                if(!joined || ended || !client || client->backlogged() || !video->sharing)return false;
                if(begin){
                    finishVideo();
                    videoUpload=QUuid::createUuid().toRfc4122();
                    client->sendIntervalBegin(videoUpload,videoWire,false);
                }
                if(videoUpload.isEmpty())return false;
                client->sentBytes+=bytes.size();
                for(int pos=0;pos<bytes.size() && !ended;pos+=4096)
                    client->sendIntervalPart(videoUpload,bytes.mid(pos,4096),false);
                return !ended;
            };
        }
        top->addWidget(licence);
        auto* chords=new QPushButton(this);
        chords->setObjectName("chordsButton");
        chords->setIcon(QIcon(":/images/chords.png"));
        chords->setSizePolicy(QSizePolicy::Fixed,QSizePolicy::MinimumExpanding);
        chords->setToolTip(tr("Chord progressions are unavailable in VST3"));
        chords->setAccessibleName(chords->toolTip());
        chords->setEnabled(false);
        top->addWidget(chords);
        chords->hide(); // Chord editor deferred to a future release.
        retry = new QPushButton(tr("Reconnect"), this);
        retry->setObjectName("roomRetry");
#ifdef JAMTABA_PHONE_QR_TEST
        monitorButton=new QPushButton(tr("VDO QR"),this);
        monitorButton->setToolTip(tr("VDO.Ninja phone QR and optional NINJAMplus timing"));
        monitorButton->setEnabled(false);
        top->addWidget(monitorButton);
        connect(monitorButton,&QPushButton::clicked,this,[this]{
            if (monitor && joined && !ended) {
                monitor->show(); monitor->raise(); monitor->activateWindow();
            }
        });
#endif
        top->addWidget(retry);
        top->addWidget(leave);
        leave->hide(); // Room tab close uses the same leave action.
        connect(licence, &QPushButton::clicked, this, [this] {
            auto* dialog = new QDialog(this);
            dialog->setAttribute(Qt::WA_DeleteOnClose);
            dialog->setWindowTitle(tr("Server license"));
            auto* view = new QPlainTextEdit(dialog);
            view->setReadOnly(true);
            view->setPlainText(client->getCurrentServerLicence());
            (new QVBoxLayout(dialog))->addWidget(view);
            dialog->resize(550, 360);
            dialog->show();
        });
        layout->addLayout(top);
        auto* compactBeat=new IntervalProgressDisplay(this);
        compactBeat->setPaintMode(IntervalProgressDisplay::LINEAR);
        compactBeat->setFixedHeight(32);
        // LINEAR advertises QWIDGETSIZE_MAX as its preferred and minimum width.
        // Let the existing room and chat columns determine the footer width.
        compactBeat->setMinimumWidth(0);
        compactBeat->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        auto* bottom=new QHBoxLayout;
        auto* controls=new QVBoxLayout;
        auto* center=new QHBoxLayout;
        auto* timing=new QGridLayout;
        timing->setSpacing(2);
        center->setSpacing(4);
        center->addLayout(timing);
        auto* rightGroup=new QVBoxLayout;
        masterDock=new QVBoxLayout;
        rightGroup->addLayout(masterDock);
        rightGroup->setAlignment(Qt::AlignCenter);
        center->setAlignment(Qt::AlignCenter);
        auto* metroPanel=new QWidget;
        metroPanel->setObjectName("roomMetronome");
        metroPanel->setLayout(controls);
        metroPanel->setMaximumWidth(220);
        auto* leftDock=new QHBoxLayout;
        leftDock->addWidget(metroPanel,1,Qt::AlignCenter);
        bottom->addLayout(leftDock,1);
        bottom->addLayout(center,1);
        auto* masterPanel=new QWidget;
        masterPanel->setLayout(rightGroup);
        masterPanel->setMaximumWidth(220);
        auto* rightDock=new QHBoxLayout;
        rightDock->addWidget(masterPanel,1,Qt::AlignCenter);
        bottom->addLayout(rightDock,1);
        bottom->setSpacing(6);
        auto setupPanel=[this](const QString& title,QBoxLayout* parentLayout){
            auto* dialog=new QDialog(this,Qt::Tool);
            dialog->setObjectName("roomSettingsDialog");
            dialog->setWindowTitle(title);
            auto* settingsLayout=new QVBoxLayout(dialog);
            auto* open=new QPushButton(title);
            parentLayout->addWidget(open);
            connect(open,&QPushButton::clicked,dialog,[dialog]{dialog->show();dialog->raise();dialog->activateWindow();});
            return settingsLayout;
        };
        controls->setAlignment(Qt::AlignCenter);
        controls->setContentsMargins(0,0,0,0);
        rightGroup->setContentsMargins(0,0,0,0);
        controls->setSpacing(3);
        masterDock->setAlignment(Qt::AlignCenter);
        channelName=new QLineEdit(prefs.value("channel","REAPER").toString(),this);
        localNames[0]=channelName;
        channelName->setObjectName("outgoingChannel");
        channelName->setMaxLength(31);
        channelName->setMinimumWidth(60);
        channelName->setMaximumWidth(124);
        channelName->setToolTip(tr("Name shown to other musicians. Press Enter to apply."));
        connect(channelName,&QLineEdit::editingFinished,this,[this]{
            channelName->setText(outgoingName());
            remember("channel",outgoingName());
            announce();
        });

        auto* instrument=new QComboBox;
        instrument->setFixedWidth(54);
        instrument->setIconSize(QSize(22,22));
        instrument->setToolTip(tr("Choose an instrument to set your public channel name"));
        instrument->addItem(QIcon(":/instruments/jtba.png"),QString());
        for(const auto* raw:{"ac-guitar","banjo","bass","computer","double-bass","drum","flute","guitar","harmonica","keys","mandolin","mic","pads","percussion","piano","saxophone","trombone","trumpet","violin"}){
            const auto value=QString::fromLatin1(raw);
            const auto index=value=="ac-guitar"?InstrumentIndex::AcousticGuitar:
                value=="double-bass"?InstrumentIndex::DoubleBass:
                value=="drum"?InstrumentIndex::Drums:stringToInstrumentIndex(value);
            const auto title=instrumentIndexToString(index);
            instrument->addItem(QIcon(":/instruments/"+value+".png"),title.isEmpty()?value:title,int(index));
        }
        auto matchInstrument=[this,instrument]{
            instrument->setCurrentIndex(qMax(0,instrument->findText(channelName->text())));
        };
        matchInstrument();
        connect(channelName,&QLineEdit::textChanged,instrument,[matchInstrument](const QString&){matchInstrument();});
        connect(instrument,QOverload<int>::of(&QComboBox::activated),this,[this,instrument](int i){
            if(i<=0){channelName->setFocus();channelName->selectAll();return;}
            if(stripIcons[0] && instrument->itemData(i).toInt()!=int(InstrumentIndex::JamTabaIcon)){
                stripIcons[0]->setInstrumentIcon(quint8(instrument->itemData(i).toInt()));
                return;
            }
            channelName->setText(instrument->itemText(i));
            remember("channel",outgoingName());
            announce();
        });
        if(receive){
            channelName->hide();instrument->hide();
            auto* localDialog=new QDialog(this,Qt::Tool);
            localDialog->setObjectName("roomSettingsDialog");
            localDialog->setWindowTitle(tr("Local channels"));
            auto* body=new QVBoxLayout(localDialog);
            body->addWidget(new QLabel(tr("REAPER inputs 1–8   |   Use each input strip to start transmitting.")));
            auto* rows=new QGridLayout;
            body->addLayout(rows);
            int col=0;
            for(const auto& title:QStringList{tr("Live"),tr("Name"),tr("Icon"),tr("Source"),tr("Volume"),tr("Pan"),tr("Mute"),tr("Solo"),tr("TX")})
                rows->addWidget(new QLabel(title),0,col++);
            dual=prefs.value("dualSend",false).toBool();
            auto* toggleSecond=new QPushButton;
            body->addWidget(toggleSecond);
            editInputs=localDialog;toggleInput=toggleSecond;
            auto* note=new QLabel(tr("Music starts at the next interval. The mic below each gear selects low-delay voice mode."));
            note->setWordWrap(true);body->addWidget(note);

            for(int i=0;i<2;++i){
                const auto prefix=QStringLiteral("local%1_").arg(i);
                auto& ch=receive->local[i];
                ch.solo=false;
                auto* enabled=new QCheckBox(QString::number(i+1));
                enabled->setEnabled(false);
                sendEnabled[i]=enabled;
                if(i){
                    localNames[i]=new QLineEdit(prefs.value("secondName","Channel 2").toString());
                    localNames[i]->setObjectName("outgoingChannel2");
                    localNames[i]->setMaxLength(31);
                    connect(localNames[i],&QLineEdit::editingFinished,this,[this]{
                        localNames[1]->setText(outgoingName(1));remember("secondName",outgoingName(1));
                        announce();
                    });
                }
                auto* field=localNames[i];
                field->setMaximumWidth(130);
                auto* icons=instrument;
                if(i){
                    icons=new QComboBox;
                    icons->setFixedWidth(54);
                    for(int j=0;j<instrument->count();++j)icons->addItem(instrument->itemIcon(j),instrument->itemText(j),instrument->itemData(j));
                    auto match=[icons,field]{icons->setCurrentIndex(qMax(0,icons->findText(field->text())));};
                    match();connect(field,&QLineEdit::textChanged,icons,[match](const QString&){match();});
                    connect(icons,QOverload<int>::of(&QComboBox::activated),this,[this,icons,field](int index){
                        if(index<=0){field->setFocus();field->selectAll();return;}
                        if(stripIcons[1] && icons->itemData(index).toInt()!=int(InstrumentIndex::JamTabaIcon)){
                            stripIcons[1]->setInstrumentIcon(quint8(icons->itemData(index).toInt()));
                            return;
                        }
                        field->setText(icons->itemText(index));remember("secondName",outgoingName(1));
                        announce();
                    });
                }
                auto* source=new QComboBox;
                source->addItems({tr("Stereo 1/2"),tr("Mono 1 (L)"),tr("Mono 2 (R)"),tr("Mono 1+2"),tr("Stereo 3/4"),tr("Mono 3 (L)"),tr("Mono 4 (R)"),tr("Mono 3+4"),
                    tr("Stereo 5/6"),tr("Mono 5 (L)"),tr("Mono 6 (R)"),tr("Mono 5+6"),
                    tr("Stereo 7/8"),tr("Mono 7 (L)"),tr("Mono 8 (R)"),tr("Mono 7+8")});
                source->setCurrentIndex(qBound(0,prefs.value(prefix+"source",i?4:0).toInt(),15));
                ch.source=source->currentIndex();
                connect(source,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this,i,prefix](int n){
                    receive->local[i].source=n;remember(prefix+"source",n);
                });
                auto* vol=new QSlider(Qt::Horizontal);auto* pan=new QSlider(Qt::Horizontal);
                vol->setRange(0,150);pan->setRange(-100,100);
                vol->setValue(prefs.value(prefix+"volume",100).toInt());pan->setValue(prefs.value(prefix+"pan",0).toInt());
                ch.volume=vol->value();ch.pan=pan->value();
                resettable(vol,100);resettable(pan,0);
                connect(vol,&QSlider::valueChanged,this,[this,i,prefix](int n){receive->local[i].volume=n;remember(prefix+"volume",n);});
                connect(pan,&QSlider::valueChanged,this,[this,i,prefix](int n){receive->local[i].pan=n;remember(prefix+"pan",n);});
                auto* m=new QPushButton("M");auto* s=new QPushButton("S");
                for(auto* b:{m,s}){b->setCheckable(true);b->setFixedWidth(32);}
                m->setChecked(prefs.value(prefix+"mute",false).toBool());ch.mute=m->isChecked();
                connect(m,&QPushButton::toggled,this,[this,i,prefix](bool on){receive->local[i].mute=on;remember(prefix+"mute",on);});
                connect(s,&QPushButton::toggled,this,[this,i](bool on){receive->local[i].solo=on;});
                auto* level=new QProgressBar;localLevel[i]=level;
                level->setRange(0,1000);level->setValue(0);level->setTextVisible(false);level->setFixedSize(65,10);
                int x=0;
                for(auto* w:QList<QWidget*>{enabled,field,icons,source,vol,pan,m,s,level})rows->addWidget(w,i+1,x++);
                // This dialog exists only in the room. Keep routing editable.
                field->setEnabled(false);
                icons->setEnabled(false);
                field->setToolTip(tr("Leave the room to change the instrument or its name."));
                sources[i]=source;solos[i]=s;
            }
            channelName->show();instrument->show();
            auto showSecond=[this,rows,toggleSecond]{
                for(int x=0;x<9;++x)rows->itemAtPosition(2,x)->widget()->setVisible(dual);
                toggleSecond->setText(dual?tr("Remove channel 2"):tr("Add channel 2"));
                syncTransmit();
                if(reflectDual)reflectDual(dual);
            };
            showSecond();
            connect(toggleSecond,&QPushButton::clicked,this,[this,showSecond,localDialog]{
                dual=!dual;
                if(!dual){
                    pendingMask&=1u;
                    if(activeMask&2u)stripTx[1]->click();
                    solos[1]->setChecked(false);
                }
                remember("dualSend",dual);showSecond();localDialog->adjustSize();
                if(!cameraRequested)announce();
            });

        }
        auto voteField=[this,timing](int row,bool bpi){
            auto* value=new QSpinBox;
            value->setRange(bpi?1:20,bpi?192:400);
            value->setValue(bpi?16:120);
            value->setKeyboardTracking(false);
            const auto unit=bpi?tr("BPI"):tr("BPM");
            auto* vote=new QPushButton(tr("Vote"));
            value->setObjectName("vst3VoteSpin");
            value->setProperty("vst3VoteControl",true);
            value->installEventFilter(this);
            value->setProperty("vst3VoteButton",QVariant::fromValue(static_cast<QObject*>(vote)));
            if (auto* editor=value->findChild<QLineEdit*>()) {
                editor->setObjectName("vst3VoteValue");
                editor->setProperty("vst3VoteControl",true);
                editor->installEventFilter(this);
            }
            vote->setToolTip(tr("Send a public vote for %1").arg(unit));
            vote->setFixedWidth(46);
            timing->addWidget(new QLabel(unit),row,0);
            timing->addWidget(value,row,1);
            timing->addWidget(vote,row,2);
            connect(vote,&QPushButton::clicked,this,[this,value,bpi]{
                sendVote(bpi,value->value(),60);
            });
            return value;
        };
        tempoBpi=voteField(0,true);
        tempoBpm=voteField(1,false);
        for(bool bpi:{false,true}){
            auto& v=bpi?bpiVote:bpmVote;
            v.expiry.setSingleShot(true);
            connect(&v.expiry,&QTimer::timeout,this,[this,bpi]{clearVote(bpi);});
        }
        if (receive) {
            auto* mix = new QHBoxLayout;

            // Keep the existing linear percentages on the audio side.
            // AudioSlider displays dB using the original cubic fader curve.
            auto position=[](int percent){return qRound(100.*std::cbrt(qBound(0,percent,200)*.01));};
            auto percent=[](int v){return qBound(0,qRound(v*v*v*.0001),200);};
            auto* slider=new AudioSlider(this);
            slider->setOrientation(Qt::Horizontal);
            slider->setStereo(true);
            slider->setPaintingDbMarkers(true);
            slider->setFixedHeight(20);
            slider->setRange(0,126);
            slider->setValue(position(receive->volume.load()));
            slider->setToolTip(tr("Room volume"));
            resettable(slider,100);
            mix->addLayout(slider->createFaderLayout(tr("Room")), 2);
            auto* mute=new QPushButton("M",this);
            mute->setObjectName("muteButton");
            mute->setToolTip(tr("Mute room"));
            mute->setCheckable(true);
            mute->setChecked(receive->muted.load());
            mix->addWidget(mute);
            connect(slider,&QSlider::valueChanged,this,[this,percent](int v){receive->volume.store(percent(v));});
            connect(mute,&QPushButton::toggled,this,[this](bool v){receive->muted.store(v);});











            
            auto* interval=new IntervalProgressDisplay(this);
            interval->setPaintMode(IntervalProgressDisplay::CIRCULAR);
            interval->setFixedSize(96,96);
            interval->setToolTip(tr("Playback beat / beats per interval"));
            auto* metronome=new QPushButton(tr("metronome"));
            metronome->setObjectName("labelMetronome");
            metronome->setFlat(true);
            metronome->setCheckable(true);
            receive->click=prefs.value("clickEnabled",false).toBool();
            metronome->setChecked(receive->click.load());
            connect(metronome,&QPushButton::toggled,this,[this](bool on){receive->click=on;remember("clickEnabled",on);});
            auto* clickRow=new QHBoxLayout;
            metronome->setToolTip(tr("Enable or disable the metronome"));
            controls->addWidget(metronome,0,Qt::AlignCenter);
            clickRow->setSpacing(3);
            controls->addLayout(clickRow);
            auto* clickLevel=new AudioSlider(this);
            clickLevel->setOrientation(Qt::Horizontal);
            clickLevel->setStereo(true);
            clickLevel->setPaintingDbMarkers(true);
            clickLevel->setFixedHeight(20);
            clickLevel->setMinimumWidth(168);
            clickLevel->setObjectName("clickGain");
            clickLevel->setRange(0,126);
            receive->clickVolume=qBound(0,prefs.value("click",100).toInt(),200);
            clickLevel->setValue(position(receive->clickVolume.load()));
            clickLevel->setToolTip(tr("Metronome volume"));
            resettable(clickLevel,100);
            clickRow->addLayout(clickLevel->createFaderLayout(tr("Metronome")), 1);
            auto* clickMute=new QPushButton("M");
            auto* clickSolo=new QPushButton("S");
            clickMute->setToolTip(tr("Mute metronome"));
            clickSolo->setToolTip(tr("Solo metronome in the room mix"));
            clickMute->setObjectName("muteButton");clickSolo->setObjectName("soloButton");
            for(auto* b:{clickMute,clickSolo}){
                b->setCheckable(true);
            }
            linkMetronomeButtons(clickMute, clickSolo);
            receive->clickSolo=false;
            receive->clickMuted=false;
            connect(clickMute,&QPushButton::toggled,this,[this](bool v){receive->clickMuted=v;});
            connect(clickSolo,&QPushButton::toggled,this,[this](bool v){receive->clickSolo=v;});
            auto* clickBalance=new QHBoxLayout;
            clickBalance->setSpacing(2);
            auto* balance=new QSlider(Qt::Horizontal);
            balance->setRange(-100,100);
            balance->setToolTip(tr("Metronome pan"));
            balance->setValue(qBound(-100,prefs.value("clickPan",0).toInt(),100));
            receive->clickPan=balance->value();
            connect(balance,&QSlider::valueChanged,this,[this](int v){receive->clickPan=v;remember("clickPan",v);});



            clickBalance->addWidget(new QLabel("L"));
            resettable(balance,0);
            clickBalance->addWidget(balance,1);
            clickBalance->addWidget(new QLabel("R"));
            clickBalance->addSpacing(6);
            clickBalance->addWidget(clickSolo);
            clickBalance->addWidget(clickMute);
            clickBalance->addSpacing(6);
            auto* pop=new QPushButton(QIcon(":/images/windows.png"),QString());
            pop->setObjectName("floatingWindowButton");
            pop->setFixedSize(20,20);
            floatTrigger=pop;interval->setProperty("visualBeat",true);interval->installEventFilter(this);
            pop->setToolTip(tr("Open a resizable metronome above the host"));
            clickBalance->addWidget(pop);
            connect(pop,&QPushButton::clicked,this,[this,interval]{
                if(floatingBeat){
                    floatingBeat->show();
                    floatingBeat->raise();
                    return;
                }
                auto* window=new QDialog(this,Qt::Tool|Qt::WindowStaysOnTopHint);
                floatingBeat=window;
                window->setObjectName("floatingMetronome");
                window->setAttribute(Qt::WA_StyledBackground);
                window->setAttribute(Qt::WA_DeleteOnClose);
                window->setWindowTitle(tr("JamTaba metronome"));
                auto* display=new IntervalProgressDisplay(window);
                display->setMinimumSize(128,80);
                auto* box=new QVBoxLayout(window);
                box->addWidget(display,1);
                auto* caption=new QLabel(window);
                caption->setAlignment(Qt::AlignCenter);
                box->addWidget(caption);
                auto* tick=new QTimer(window);
                auto sync=[this,display,caption,interval]{
                    if(!receive) return;
                    const auto mode=interval->getPaintMode();
                    if(display->getPaintMode()!=mode) display->setPaintMode(mode);
                    display->setBeatsPerInterval(receive->beats.load());
                    if(display->getAccentBeats()!=interval->getAccentBeats())
                        display->setAccentBeats(interval->getAccentBeats());
                    display->setShowAccents(interval->isShowingAccents());
                    const int beat=receive->beat();
                    display->setEnabled(beat>=0);
                    display->setCurrentBeat(qMax(0,beat));
                    caption->setText(tempo->text());
                };
                connect(tick,&QTimer::timeout,window,sync);
                sync();
                tick->start(40);
                window->resize(300,245);
                window->restoreGeometry(QByteArray::fromBase64(prefs.value("floatGeometry").toString().toLatin1()));
                connect(window,&QDialog::finished,this,[this,window](int){
                    remember("floatGeometry",QString::fromLatin1(window->saveGeometry().toBase64()));
                });
                window->show();
            });
            controls->addLayout(clickBalance);
            auto* outputRow=new QHBoxLayout;
            auto* clickOutput=new QComboBox;
            clickOutput->setObjectName("metronomeOutput");
            clickOutput->setAccessibleName(tr("Metronome output"));
            clickOutput->addItems({tr("Stereo 1/2"),tr("Stereo 3/4"),tr("Stereo 5/6"),tr("Stereo 7/8")});
            clickOutput->setToolTip(tr("1/2 follows Master. Enable auxiliary pairs in the host to bypass Master and room mute."));
            clickOutput->setCurrentIndex(qBound(0,prefs.value("clickOutput",0).toInt(),3));
            receive->clickPair=clickOutput->currentIndex();
            connect(clickOutput,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this](int index){
                receive->clickPair=index;
                remember("clickOutput",index);
            });
            outputRow->addWidget(outputSelector::label(clickOutput,tr("Output")));
            outputRow->addWidget(clickOutput,1);
            controls->addLayout(outputRow);
            outputSelector::followHost(clickOutput,receive->outputMask);
            auto* sounds=new QHBoxLayout;
            auto* kitBox=new QComboBox;
            kitBox->setObjectName("roomClickKit");
            kitBox->addItem(tr("Classic"),QString());
            for(QString k:QStringList{"Default","Clave","Ninjam","TicToc","Snap"}) kitBox->addItem(k,k);
            auto applyKit=[this,kitBox](int i){
                QString k=kitBox->itemData(i).toString();
                if(!receive->setKit(k)){
                    QSignalBlocker block(kitBox); kitBox->setCurrentIndex(0);
                    receive->setKit(QString()); k.clear();
                    logLine(tr("Sound unavailable. Using Classic."));
                }
                remember("clickKit",k);
            };
            kitBox->setCurrentIndex(qMax(0,kitBox->findData(prefs.value("clickKit").toString())));
            if(kitBox->currentIndex()>0) applyKit(kitBox->currentIndex());
            connect(kitBox,QOverload<int>::of(&QComboBox::currentIndexChanged),this,applyKit);
            auto* firstGain=new QSpinBox;
            firstGain->setObjectName("roomFirstLevel");
            firstGain->setRange(0,200);firstGain->setSuffix("%");
            firstGain->setValue(prefs.value("firstLevel",100).toInt());
            receive->firstLevel=firstGain->value();
            connect(firstGain,QOverload<int>::of(&QSpinBox::valueChanged),this,[this](int v){
                receive->firstLevel=v; remember("firstLevel",v);
            });
            sounds->addWidget(kitBox);sounds->addWidget(new QLabel(tr("First beat")));sounds->addWidget(firstGain);
            auto* soundSettings=setupPanel(tr("Metronome settings"),clickBalance);
            if(auto* gear=qobject_cast<QPushButton*>(clickBalance->itemAt(clickBalance->count()-1)->widget())){
                gear->setObjectName("preferencesButton");
                gear->setToolTip(gear->text());gear->setAccessibleName(gear->text());
                gear->setText(QString());gear->setIcon(QIcon(":/images/gear-hover.png"));gear->setFixedSize(20,20);
            }
            soundSettings->addLayout(sounds);
            connect(clickLevel,&QSlider::valueChanged,this,[this,percent](int v){const int n=percent(v);receive->clickVolume=n;remember("click",n);});
            auto* shape=new QComboBox;
            shape->addItems({tr("Circular"),tr("Elliptical"),tr("Linear"),tr("Pie")});
            shape->setObjectName("intervalShape");
            shape->setToolTip(tr("Interval display shape"));
            timing->addWidget(new QLabel(tr("Shape")),3,0);
            timing->addWidget(shape,3,1,1,2);
            connect(shape,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this,interval,center,bottom](int i){
                remember("shape",i);
                if(i<0 || i>3) return;
                interval->setPaintMode(static_cast<IntervalProgressDisplay::PaintShape>(i));
                const bool line = i == IntervalProgressDisplay::LINEAR;
                // In Line mode reserve only the side controls' preferred widths.
                bottom->setStretch(0, line ? 0 : 1);
                bottom->setStretch(2, line ? 0 : 1);
                center->setAlignment(line ? Qt::AlignVCenter : Qt::AlignCenter);
                if (line) {
                    interval->setMinimumWidth(0);
                    interval->setMaximumWidth(QWIDGETSIZE_MAX);
                    interval->setFixedHeight(32);
                    // LINEAR's legacy size hint is QWIDGETSIZE_MAX. Use only spare width.
                    interval->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
                } else {
                    interval->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
                    interval->setFixedSize(i == IntervalProgressDisplay::ELLIPTICAL ? 146 : 116, 116);
                }
                interval->update();
            });
            shape->setCurrentIndex(qBound(0,prefs.value("shape",0).toInt(),3));
            auto* accents=new QComboBox;
            accents->setObjectName("roomAccents");
            accents->setToolTip(tr("Metronome accents, starting on beat one"));
            accents->addItem(tr("First beat"),-1);
            accents->addItem(tr("No accents"),0);
            for(int n:{2,3,4,6,8}) accents->addItem(tr("Every %1").arg(n),n);
            accents->setCurrentIndex(qMax(0,accents->findData(prefs.value("accent",-1))));
            receive->accentEvery=accents->currentData().toInt();
            connect(accents,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this,accents](int){
                receive->accentEvery=accents->currentData().toInt();
                remember("accent",receive->accentEvery.load());
            });
            timing->addWidget(new QLabel(tr("Accent")),2,0);
            timing->addWidget(accents,2,1,1,2);
            center->addWidget(interval,1,Qt::AlignVCenter);
#ifdef Q_OS_WIN
            auto* midiRow=new QHBoxLayout;
            auto* midiToggle=new QPushButton(tr("MIDI: Off"));
            midiToggle->setCheckable(true);
            midiRow->addWidget(midiToggle);
            auto* midiSettings=setupPanel(tr("Settings"),midiRow);
            auto* midiWindow=qobject_cast<QDialog*>(midiSettings->parentWidget());
            connect(midiWindow,&QDialog::finished,this,[midiWindow](int){
                midiWindow->setProperty("armOnSelection",false);
            });
            midiWindow->setWindowTitle(tr("MIDI Sync settings"));
            midiWindow->setMinimumWidth(380);
            timing->addLayout(midiRow,5,0,1,3);
            auto* devices=new QGridLayout;
            midiSettings->addLayout(devices);
            auto* picker=new OutputPicker;
            outputs=picker;
            outputs->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
            outputs->setMinimumContentsLength(7);
            outputs->setToolTip(tr("MIDI Clock output. Select a device to start sending pulses."));
            outputs->view()->setMinimumWidth(260);
            auto* refresh=new QPushButton(tr("Refresh"));
            refresh->setToolTip(tr("Scan for MIDI outputs without leaving the room"));
            devices->addWidget(new QLabel(tr("MIDI")),4,0);
            devices->addWidget(outputs,4,1);
            devices->addWidget(refresh,4,2);
            auto* transport=new QPushButton(tr("Start / Stop"));
            transportSwitch=transport;
            transport->setCheckable(true);
            transport->setToolTip(tr("Send Start at the next interval and Stop on disable or exit"));
            devices->addWidget(transport,5,0,1,2);
            connect(transport,&QPushButton::toggled,this,[this](bool on){transportRequested=on;});
            auto scan=[this,transport]{
                auto ports=clockDevices();
                int keep=-1;
                if(clockPort){
                    if(ports.count(selectedPort)==1) keep=ports.indexOf(selectedPort);
                    else if(ports.value(outputs->currentData().toInt())==selectedPort)
                        keep=outputs->currentData().toInt();
                    if(keep<0){
                        disableClock();transport->setChecked(false);
                        logLine(tr("MIDI device disconnected. Select an output to resume."));
                    }
                }
                selectedIndex=keep;
                QSignalBlocker quiet(outputs);
                outputs->clear();
                outputs->addItem(tr("Off"),-1);
                for(int i=0;i<ports.size();++i) if(!ports.at(i).isEmpty()) outputs->addItem(ports.at(i),i);
                outputs->setCurrentIndex(qMax(0,outputs->findData(keep)));
            };
            picker->refresh=scan;
            scan();
            connect(refresh,&QPushButton::clicked,this,scan);
            auto* hotplug=new QTimer(this);
            connect(hotplug,&QTimer::timeout,this,[this,scan]{
                if(joined && !outputs->view()->isVisible()) scan();
            });
            hotplug->start(2500);
            auto chooseOutput=[this,transport,midiWindow](int i){
                const bool arm=midiWindow->property("armOnSelection").toBool();
                midiWindow->setProperty("armOnSelection",false);
                if(clockPort && i>0 && outputs->itemData(i).toInt()==selectedIndex && outputs->itemText(i)==selectedPort) return;
                disableClock();
                if(i<=0){transport->setChecked(false);return;}
                if(joined) clockPort=connectClock(outputs->itemData(i).toInt(),outputs->itemText(i));
                if(clockPort){
                    selectedPort=outputs->itemText(i); selectedIndex=outputs->itemData(i).toInt();
                    remember("lastMidiDevice",selectedPort);
                    sent=missed=0;measured=jitter=0;clockError=false;
                    outputs->setToolTip(selectedPort);
                    const int shift=qBound(-50,prefs.value("midiOffsets").toMap().value(selectedPort,0).toInt(),50);
                    receive->midiOffset=shift;
                    if(adjustment){QSignalBlocker guard(adjustment.data());adjustment->setValue(shift);adjustment->setEnabled(true);}
                    resetStats=false;avgJitter=maxJitter=longSpeed=0;
                    receive->overflow=0; receive->expected=0;
                    receive->readIndex.store(receive->written.load());
                    ++receive->outputGeneration;
                    if(arm) transport->setChecked(true);
                    receive->sendPulses=true;
                    alive=true;
                    try {clockWorker=std::thread([this]{runClock();});return;}
                    catch(...){disableClock();}
                }
                outputs->setCurrentIndex(0);transport->setChecked(false);
                logLine(tr("Cannot open MIDI output. Check the device and host settings."));
            };
            connect(outputs,QOverload<int>::of(&QComboBox::activated),this,chooseOutput);
            connect(midiToggle,&QPushButton::clicked,this,[this,scan,chooseOutput,midiToggle,midiWindow](bool on){
                if(!on){outputs->setCurrentIndex(0);chooseOutput(0);return;}
                scan();
                const int index=outputs->findText(prefs.value("lastMidiDevice").toString());
                midiWindow->setProperty("armOnSelection",true);
                if(index>0){outputs->setCurrentIndex(index);chooseOutput(index);}
                midiToggle->setChecked(clockPort!=nullptr);
                if(!clockPort){
                    midiWindow->setProperty("armOnSelection",true);
                    midiWindow->show();midiWindow->raise();outputs->showPopup();
                }
            });
            auto* diagnostics=new QPushButton(tr("Stats"));
            diagnostics->setCheckable(true);
            diagnostics->setToolTip(tr("Show clock measurements from this plugin, before the MIDI cable"));
            devices->addWidget(diagnostics,5,2);
            auto* report=new QLabel;
            report->setWordWrap(true);
            report->hide();
            report->setMaximumWidth(460);midiSettings->addWidget(report);
            connect(diagnostics,&QPushButton::toggled,report,&QWidget::setVisible);
            auto* calibration=new QWidget;
            auto* row49=new QHBoxLayout(calibration);row49->setContentsMargins(0,0,0,0);
            auto* shiftBox=new QSpinBox;adjustment=shiftBox;
            shiftBox->setRange(-50,50);shiftBox->setSuffix(tr(" ms"));shiftBox->setEnabled(false);
            shiftBox->setToolTip(tr("Negative sends earlier, positive sends later. Saved by device name."));
            if(auto* editor=shiftBox->findChild<QLineEdit*>()){
                editor->setProperty("resetMidiOffset",true);editor->installEventFilter(this);
            }
            auto* clearStats=new QPushButton(tr("Reset stats"));
            row49->addWidget(new QLabel(tr("MIDI offset")));row49->addWidget(shiftBox);
            row49->addWidget(clearStats);row49->addStretch();
            calibration->hide();midiSettings->addWidget(calibration);
            connect(diagnostics,&QPushButton::toggled,calibration,&QWidget::setVisible);
            connect(clearStats,&QPushButton::clicked,this,[this]{if(clockPort) resetStats=true;});
            connect(shiftBox,QOverload<int>::of(&QSpinBox::valueChanged),this,[this](int value){
                if(selectedPort.isEmpty())return;
                receive->midiOffset=value;
                auto map=prefs.value("midiOffsets").toMap();map.insert(selectedPort,value);remember("midiOffsets",map);
            });
            auto* monitor=new QTimer(this);
            connect(monitor,&QTimer::timeout,this,[this,report,transport,midiToggle]{
                midiToggle->setChecked(clockPort!=nullptr);
                midiToggle->setText(!clockPort?tr("MIDI: Off"):!transportRequested.load()?tr("MIDI: Clock"):
                    transportRunning.load()?tr("MIDI: Running"):tr("MIDI: Waiting"));
                midiToggle->setToolTip(clockPort?selectedPort:tr("Enable MIDI clock and start on beat 1 of the next interval"));
                if(clockPort && clockError.load()){
                    disableClock();outputs->setCurrentIndex(0);transport->setChecked(false);
                    logLine(tr("MIDI output failed. Refresh and select your device again."));
                }
                transport->setText(!transportRequested.load()?tr("Start / Stop"):
                    (transportRunning.load()?tr("Transport on"):tr("Waiting for 1")));
                if(!report->isVisible()) return;
                const auto delivered=sent.load(),lost=missed.load()+receive->overflow.load();
                const auto speed=measured.load();
                report->setText(tr("Target %1 BPM | Output %2 BPM | Expected %3 | Sent %4 | Missed %5 | Peak jitter %6 ms | Avg %7 ms | Max %8 ms | Mean %9 BPM")
                    .arg(receive->roomTempo.load()).arg(clockPort && speed?QString::number(speed*.1,'f',1):QStringLiteral("--"))
                    .arg(receive->expected.load()).arg(delivered).arg(lost).arg(jitter.load()*.001,0,'f',2)
                    .arg(avgJitter.load()*.001,0,'f',2).arg(maxJitter.load()*.001,0,'f',2).arg(longSpeed.load()*.1,0,'f',1));
            });
            monitor->start(300);
#endif
            auto* roomMix=new QVBoxLayout;
            roomMix->setSpacing(2);
            roomMix->addWidget(new QLabel(tr("room")),0,Qt::AlignHCenter);
            roomMix->addLayout(mix);
            auto* roomOutputRow=new QHBoxLayout;
            auto* roomOutput=new QComboBox(masterPanel);
            roomOutput->setAccessibleName(tr("Room output"));
            roomOutput->addItems({tr("Stereo 1/2"),tr("Stereo 3/4"),tr("Stereo 5/6"),tr("Stereo 7/8")});
            roomOutput->setToolTip(tr("1/2 follows Master. Enable auxiliary pairs in the host to bypass Master."));
            roomOutput->setCurrentIndex(qBound(0,prefs.value("roomAux",0).toInt(),3));
            receive->roomPair=roomOutput->currentIndex();
            connect(roomOutput,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this](int index){
                receive->roomPair=index;
                remember("roomAux",index);
            });
            roomOutputRow->addWidget(outputSelector::label(roomOutput,tr("Output")));
            roomOutputRow->addWidget(roomOutput,1);
            roomMix->addLayout(roomOutputRow);
            outputSelector::followHost(roomOutput,receive->outputMask);
            rightGroup->addLayout(roomMix);
            auto* syncDaw=new QPushButton(syncLabel()); hostButton=syncDaw;
            syncDaw->setCheckable(true);
            syncDaw->setToolTip(tr("Match project BPM, stop the DAW, enable sync, then press Play. This does not set project tempo."));
            timing->addWidget(syncDaw,4,0,1,3);
            connect(syncDaw,&QPushButton::clicked,this,[this,syncDaw](bool on){
                if(!on){
                    receive->follow=Receive::Unlinked;
                    ++receive->outputGeneration;
                    if(announced) endTx(true);
                    syncDaw->setText(syncLabel());
                    logLine(tr("DAW sync off. Room playback is free-running."));
                    return;
                }
                const int target=receive->roomTempo.load();
                const double host=receive->hostTempo.load();
                QString why;
                if(!joined || target<=0) why=tr("Wait for the room tempo.");
                else if(announced) why=tr("Switch Transmit off before arming DAW sync.");
                else if(host<=0) why=tr("No host tempo yet. Enable audio processing in your DAW.");
                else if(std::abs(host-target)>.01)
                    why=tr("Project is %1 BPM. Set it to %2 BPM.").arg(host,0,'f',2).arg(target);
                else if(receive->hostPlaying.load()) why=tr("Stop the DAW first, then arm sync.");
                if(!why.isEmpty()){
                    syncDaw->setChecked(false);
                    logLine(why);
                    return;
                }
                ++receive->outputGeneration;
                receive->follow=Receive::Waiting;
                syncDaw->setText(tr("Press Play"));
                logLine(tr("Waiting for DAW Play. Room playback is paused."));
            });
            auto* followTimer=new QTimer(this);
            connect(followTimer,&QTimer::timeout,this,[this,syncDaw]{
                const auto state=receive->follow.load();
                const double detected=receive->hostTempo.load();
                const auto tip=tr("Match project BPM, stop the DAW, enable sync, then press Play. Host BPM: %1")
                    .arg(detected>0?QString::number(detected,'f',2):QStringLiteral("--"));
                if(syncDaw->toolTip()!=tip) syncDaw->setToolTip(tip);
                if(!syncDaw->isChecked()) return;
                if(state==Receive::Waiting) return;
                if(state==Receive::Locked){
                    syncDaw->setText(tr("DAW synced"));
                    return;
                }
                if(announced) endTx(true);
                syncDaw->setChecked(false);
                syncDaw->setText(syncLabel());
                receive->follow=Receive::Unlinked;
                if(!joined) return;
                if(state==Receive::Mismatch) logLine(tr("Sync released. Check room and DAW tempo, then re-arm."));
                else if(state==Receive::NoPosition) logLine(tr("Sync released. Host musical position unavailable."));
                else logLine(tr("DAW stopped. Re-arm sync before the next Play."));
            });
            followTimer->start(100);
            auto* timer=new QTimer(this);
            connect(timer,&QTimer::timeout,this,[this,slider,interval,clickLevel,compactBeat]{
                const auto tick=receive->clickMeter.take();
                clickLevel->setPeak(tick.peakL,tick.peakR,tick.rmsL,tick.rmsR);
                const auto roomLevels=receive->roomMeter.take();
                slider->setPeak(roomLevels.peakL,roomLevels.peakR,roomLevels.rmsL,roomLevels.rmsR);

                const int beat=receive->beat();
                if(joined && receive->roomTempo.load()>0){
                    if(bpmVote.accepted && receive->roomTempo.load()==bpmVote.current)clearVote(false);
                    if(bpiVote.accepted && receive->beats.load()==bpiVote.current)clearVote(true);
                    const auto playing=tr("%1 BPM   %2 BPI").arg(receive->roomTempo.load()).arg(receive->beats.load());
                    if(tempo->text()!=playing)tempo->setText(playing);
                }
                interval->setEnabled(beat>=0);
                interval->setBeatsPerInterval(receive->beats.load());
                const int step=receive->accentEvery.load();
                if(interval->property("accentKey").toInt()!=((step+2)*256+receive->beats.load())) {
                    interval->setProperty("accentKey",(step+2)*256+receive->beats.load());
                    QList<int> marks;
                    if(step) for(int i=0;i<receive->beats.load();i+=step>0?step:192) marks.append(i);
                    interval->setAccentBeats(marks);
                    interval->setShowAccents(step!=0);
                }
                interval->setCurrentBeat(qMax(0,beat));
                if(compactBeat->isVisible()){
                    compactBeat->setEnabled(beat>=0);
                    compactBeat->setBeatsPerInterval(interval->getBeatsPerInterval());
                    if(compactBeat->getAccentBeats()!=interval->getAccentBeats())
                        compactBeat->setAccentBeats(interval->getAccentBeats());
                    compactBeat->setShowAccents(interval->isShowingAccents());
                    compactBeat->setCurrentBeat(qMax(0,beat));
                }
            });
            timer->start(50);
        }
        roster=new QScrollArea;
        roster->setWidgetResizable(true);
        auto* inner=new QWidget;
        inner->setObjectName("roomTracks");
        tracks=new QGridLayout(inner);
        tracks->setAlignment(Qt::AlignLeft);
        tracks->setSizeConstraint(QLayout::SetMinimumSize);
        tracks->setSpacing(3);
        tracks->setContentsMargins(2,2,2,2);
        roster->setWidget(inner);
        auto* sidebar=new QWidget(this);
        roomSidebar=sidebar;
        sidebar->setObjectName("vst3RoomSidebar");
        sidebar->hide();
        auto* sideLayout=new QVBoxLayout(sidebar);
        sideLayout->setContentsMargins(0,0,0,0);
        chats=new QTabWidget;
        chats->setUsesScrollButtons(true);
        chats->setDocumentMode(true);
        chats->setTabsClosable(true);
        auto* lobby=new QLabel(tr("Public chat (offline preview)"));
        lobby->setAlignment(Qt::AlignTop|Qt::AlignLeft);
        lobby->setWordWrap(true);
        auto* serverChat=new QWidget;
        chats->addTab(lobby,tr("Chat"));
        chats->addTab(serverChat,tr("Ninjam Chat"));
        for(int index=0;index<2;++index){
            chats->tabBar()->setTabButton(index,QTabBar::RightSide,nullptr);
            chats->tabBar()->setTabButton(index,QTabBar::LeftSide,nullptr);
        }
        chats->setCurrentIndex(1);
        connect(chats,&QTabWidget::tabCloseRequested,this,[this](int index){
            if(index<2 || index>=chats->count()) return;
            auto* pane=chats->widget(index);
            conversations.remove(conversations.key(pane));
            chats->removeTab(index);
            pane->deleteLater();
        });
        connect(chats,&QTabWidget::currentChanged,this,[this](int index){
            if(index<1)return;
            auto* pane=chats->widget(index);
            if(pane && pane->property("unreadCount").toInt()){
                pane->setProperty("unreadCount",0);
                chats->setTabText(index,pane->property("plainTitle").toString());
            }

        });
        sideLayout->addWidget(chats);
        auto* chat=new QVBoxLayout(serverChat);
        chat->setContentsMargins(0,0,0,0);
        history = new RoomChatHistory(sidebar);
        history->setReadOnly(true);
        history->setOpenLinks(false);
        history->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(history,&QWidget::customContextMenuRequested,this,[this](const QPoint& pos){
            auto* popup=history->createStandardContextMenu();
            popup->setAttribute(Qt::WA_DeleteOnClose);
            const QUrl link(history->anchorAt(pos));
            if (link.scheme()=="musician") {
                for (const auto& key:musicians.keys()) {
                    if (QString::fromLatin1(QCryptographicHash::hash(key.toUtf8(),QCryptographicHash::Sha256).toHex())!=link.path()) continue;
                    const auto name=User(key).getName();
                    const bool blocked=blockedNames.contains(name);
                    auto* action=popup->addAction(blocked ? tr("Unblock %1 in chat").arg(name)
                                                          : tr("Block %1 for this session").arg(name));
                    connect(action,&QAction::triggered,this,[this,name,blocked]{setChatBlocked(name,!blocked);});
                    break;
                }
            }
            auto cursor=history->cursorForPosition(pos);
            if(auto* table=cursor.currentTable()){
                auto cell=table->cellAt(cursor);
                if(cell.isValid()){
                    auto selection=cell.firstCursorPosition();
                    selection.setPosition(cell.lastCursorPosition().position(),QTextCursor::KeepAnchor);
                    const auto plain=selection.selectedText().replace(QChar(0x2029),QChar(10)).replace(QChar(0x2028),QChar(10));
                    auto* copyLine=popup->addAction(tr("Copy message"));
                    connect(copyLine,&QAction::triggered,this,[plain]{QApplication::clipboard()->setText(plain);});
                }
            }
            popup->popup(history->viewport()->mapToGlobal(pos));
        });
        connect(history,&QTextBrowser::anchorClicked,this,[this](const QUrl& url){
            if(url.scheme()=="musician"){
                for(const auto& key:musicians.keys()){
                    if(QString::fromLatin1(QCryptographicHash::hash(key.toUtf8(),QCryptographicHash::Sha256).toHex())==url.path()){
                        conversation(key,true);return;
                    }
                }
                return;
            }
            if(url.isValid() && !url.host().isEmpty() && (url.scheme()=="https" || url.scheme()=="http"))
                QDesktopServices::openUrl(url);
        });
        layout->addWidget(roster,1);
        roster->setMinimumWidth(140);
        auto* header=new QHBoxLayout;
        auto* direct=new QPushButton(tr("Private"));
        direct->setToolTip(tr("Open a private conversation"));
        auto* list=new QMenu(direct);
        direct->setMenu(list);
        connect(list,&QMenu::aboutToShow,this,[this,list]{
            list->clear();
            for(const auto& key:musicians.keys()){
                const auto display=User(key).getName();
                if(key==nickname || Service::isBotName(display)) continue;
                auto* action=list->addAction(display);
                connect(action,&QAction::triggered,this,[this,key]{conversation(key,true);});
            }
            if(list->isEmpty()) list->addAction(tr("No musicians"))->setEnabled(false);
        });
        header->addWidget(direct,1);
        auto* clearChat=new QPushButton(tr("Clear"));
        clearChat->setToolTip(tr("Clear local chat history"));
        connect(clearChat,&QPushButton::clicked,this,[this]{bubbles.clear();history->clear();bpmVote.dismiss();bpiVote.dismiss();});
        chatTimes=prefs.value("chatTimes",false).toBool();
        auto* menuButton=new QPushButton(QString(QChar(0x22ef)));
        menuButton->setFixedWidth(30);
        menuButton->setToolTip(tr("Room chat options"));
        auto* menu=new QMenu(menuButton);
        menuButton->setMenu(menu);
        chatZoom=qBound(-3,prefs.value("chatZoom",0).toInt(),12);
        auto resizeChat=[this,lobby]{
            applyChatSize(lobby);applyChatSize(history);
            for(auto* view:chats->findChildren<QPlainTextEdit*>())applyChatSize(view);
            renderChat();
        };
        resizeChat();
        auto* sizes=menu->addMenu(tr("Chat font size"));
        for(int delta:{1,-1,0}){
            auto* item=sizes->addAction(delta>0?tr("A+ Larger"):delta<0?tr("A- Smaller"):tr("Reset"));
            connect(item,&QAction::triggered,this,[this,resizeChat,delta]{
                chatZoom=delta?qBound(-3,chatZoom+delta,12):0;
                remember("chatZoom",chatZoom);resizeChat();
            });
        }
        auto* times=menu->addAction(tr("Show timestamps"));
        times->setCheckable(true);
        times->setChecked(chatTimes);
        connect(times,&QAction::toggled,this,[this](bool on){
            chatTimes=on;remember("chatTimes",on);renderChat();
        });
        menu->addSeparator();
        autoSaveChat=menu->addAction(tr("Automatically save room chat"));
        autoSaveChat->setCheckable(true);
        autoSaveChat->setChecked(prefs.value("saveRoomChat",true).toBool());
        autoSaveChat->setToolTip(tr("Save new room messages locally. Private messages are excluded."));
        connect(autoSaveChat,&QAction::toggled,this,[this](bool on){
            roomLog.close();logStart=QDateTime::currentDateTime();
            remember("saveRoomChat",on);
        });
        auto* openLogs=menu->addAction(tr("Open chat logs folder"));
        connect(openLogs,&QAction::triggered,this,[this]{
            const auto dir=chatFolder();
            if(dir.isEmpty() || !QDir().mkpath(dir) || !QDesktopServices::openUrl(QUrl::fromLocalFile(dir)))
                logLine(tr("Could not open the chat logs folder."));
        });
        auto* copy=menu->addAction(tr("Copy conversation"));
        connect(copy,&QAction::triggered,this,[this]{
            QApplication::clipboard()->setText(history->toPlainText());
        });
        auto* latest=new QPushButton(style()->standardIcon(QStyle::SP_ArrowDown),QString());
        latest->setFixedWidth(24);
        latest->setToolTip(tr("Jump to latest message"));
        connect(latest,&QPushButton::clicked,this,[this]{
            auto* bar=history->verticalScrollBar();
            bar->setValue(bar->maximum());
        });
        header->addWidget(latest);
        header->addWidget(menuButton);
        header->addWidget(clearChat);
        chat->addLayout(header);
        topic=line(chat);
        chat->addWidget(history,1);
        // Keep active server proposals visible even when chat scrolls.
        for(bool bpi : {true,false}){
            auto& v=bpi?bpiVote:bpmVote;
            v.chatButton=new QPushButton;
            v.chatButton->hide();
            chat->addWidget(v.chatButton);
            v.chatExpiry.setSingleShot(true);
            connect(&v.chatExpiry,&QTimer::timeout,this,[this,bpi]{
                (bpi?bpiVote:bpmVote).dismiss();
            });
            connect(v.chatButton,&QPushButton::clicked,this,[this,bpi]{
                auto& vote=bpi?bpiVote:bpmVote;
                const int remaining=vote.chatExpiry.remainingTime();
                if(remaining>0 && vote.candidate)
                    sendVote(bpi,vote.candidate,(remaining+999)/1000);
                else vote.dismiss();
            });
        }
        sidebar->setFixedWidth(qBound(230,prefs.value("chatWidth",250).toInt(),420));
        auto* widths=menu->addMenu(tr("Chat width"));
        for(int width:{230,250,320,380,420}){
            auto* action=widths->addAction(tr("%1 px").arg(width));
            connect(action,&QAction::triggered,this,[this,sidebar,width]{
                sidebar->setFixedWidth(width);remember("chatWidth",width);
            });
        }

        auto* row = new QHBoxLayout;
        input = new QLineEdit(this);
        input->setObjectName("vst3RoomMessage");
        input->setMaxLength(400);
        input->setPlaceholderText(tr("Message everyone in this room"));
        send = new QPushButton(tr("Send"), this);
        auto* face=new QPushButton(QString(QChar(0x263a)));
        face->setFixedWidth(27);
        face->setToolTip(tr("Insert an emoji"));
        auto* faces=new QMenu(face);
        face->setMenu(faces);
        for(uint code:{0x1f600u,0x1f44du,0x1f44fu,0x1f3b5u,0x1f3b8u,0x2764u,0x1f525u,0x1f918u,0x1f3b9u,0x1f941u,0x1f399u,0x1f60eu}){
            const auto symbol=QString::fromUcs4(&code,1);
            auto* action=faces->addAction(symbol);
            connect(action,&QAction::triggered,this,[this,symbol]{input->insert(symbol);input->setFocus();});
        }
        row->addWidget(face);
        row->addWidget(input, 1);
        row->addWidget(send);
        chat->addLayout(row);
        auto* lower=new QWidget(this);roomBottom=lower;
        lower->setObjectName("roomFooter");
        lower->setStyleSheet("#roomFooter { border-top: 1px solid palette(mid); }");
        bottom->setContentsMargins(8,5,8,5);
        auto* footerLayout=new QVBoxLayout(lower);
        footerLayout->setContentsMargins(0,0,0,0);
        footerLayout->setSpacing(0);
        auto* fullControls=new QWidget(lower);
        fullControls->setLayout(bottom);
        footerLayout->addWidget(fullControls);
        footerLayout->addWidget(compactBeat);
        compactBeat->hide();

        auto* fold=new QPushButton(style()->standardIcon(QStyle::SP_ArrowDown),QString());
        fold->setToolTip(tr("Collapse or expand room controls"));
        fold->setFixedWidth(24);
        foldButton=fold;
        fold->setCheckable(true);
        connect(fold,&QPushButton::toggled,lower,[fullControls,compactBeat,fold](bool hidden){
            compactBeat->setVisible(hidden);
            fullControls->setVisible(!hidden);
            auto* footer=compactBeat->parentWidget();
            footer->layout()->activate();
            footer->updateGeometry();
            if(auto* parent=footer->parentWidget())if(parent->layout())parent->layout()->activate();
            fold->setIcon(fold->style()->standardIcon(hidden?QStyle::SP_ArrowUp:QStyle::SP_ArrowDown));
        });
        top->insertWidget(top->count()-1,fold);
        fold->hide(); // Global bottom-area control drives this state.
        input->setEnabled(false);
        send->setEnabled(false);
        const int index = tabs->addTab(this, host + " [" + QString::number(port) + "]");
        tabs->setCurrentIndex(index);
        connect(leave, &QPushButton::clicked, this, [this, tabs] {
            stop(QString());
            tabs->setCurrentIndex(0);
            tabs->removeTab(tabs->indexOf(this));
            setObjectName(QString());
            deleteLater();
        });
        watchdog.setSingleShot(true);
        connect(&watchdog, &QTimer::timeout, this, [this] { stop(tr("Connection timed out.")); });
        connect(input, &QLineEdit::returnPressed, send, &QPushButton::click);
        connect(send, &QPushButton::clicked, this, [this] {
            const QString message = input->text().trimmed();
            if (!joined || message.isEmpty()) return;
            if(message.startsWith("/msg ",Qt::CaseInsensitive)) {
                const auto who=message.section(' ',1,1);
                const auto body=message.section(' ',2).trimmed();
                QString target;
                for(const auto& key:musicians.keys()) {
                    if(key!=who && User(key).getName()!=who) continue;
                    if(!target.isEmpty()){target.clear();break;}
                    target=key;
                }
                if(target.isEmpty() || body.isEmpty()){logLine(tr("Use /msg with a unique musician name and message."));return;}
                auto* transcript=conversation(target,true);
                if(!transcript) return;
                client->sendPrivateChatMessage(body,target);
                transcript->appendPlainText(tr("You: %1").arg(body));
                input->clear();
                return;
            }
            if(message.startsWith("/") && !message.startsWith("/me ")) {
                logLine(tr("Commands: /me action, /msg name message"));
                return;
            }
            // Track manually typed votes too, so the server echo won't invite a duplicate.
            static const QRegularExpression manualVote(
                QStringLiteral(R"(^!vote\s+(bpi|bpm)\s+(\d{1,3})$)"),QRegularExpression::CaseInsensitiveOption);
            const auto match=manualVote.match(message);
            if(match.hasMatch()){
                const bool bpi=match.captured(1).compare("bpi",Qt::CaseInsensitive)==0;
                const auto* field=bpi?tempoBpi:tempoBpm;
                const int target=match.captured(2).toInt();
                if(target>=field->minimum() && target<=field->maximum()){
                    auto& vote=bpi?bpiVote:bpmVote;
                    if(vote.candidate==target) vote.dismiss();
                    if(target!=vote.current) showVote(bpi,target,60,false);
                    else clearVote(bpi);
                }
            }
            client->sendPublicChatMessage(message);
            logLine(tr("You: %1").arg(message));
            archiveMessage(tr("You: %1").arg(message));
            input->clear();
        });
        connect(retry, &QPushButton::clicked, this, [this,host,port,name,password] {
            if (ended) start(host,port,name,password);
        });
        start(host,port,name,password);
    }
private:
    void start(const QString& host, int port, const QString& name,const QString& password) {
#ifdef JAMTABA_PHONE_QR_TEST
        delete monitor;
#endif
        if (client) delete client;
        client = new RoomClient;
#ifdef JAMTABA_PHONE_QR_TEST
        monitor=new Sync06Window(client,this);
        syncFirst=-1;
        pendingSync.clear();
        client->syncClip=[this](QString who,QString id,qint64 at,unsigned generation){
            if (pendingSync.size()>=256) pendingSync.removeFirst();
            pendingSync.append(ScheduledSync{who,id,at,generation});
        };
#endif
        client->completedClip=[this](const QString& key,qint64 at,const QByteArray& ogg){
            const auto user=key.section(QChar(0x1f),0,-2);
            const int ch=key.section(QChar(0x1f),-1).toInt();
            clips.queueRemote(user,ch,musicians.value(user).value(ch),ogg,at);
        };
        client->bus = receive;
        client->video=video;
        client->setVideoSupportEnabled(video != nullptr);
        client->setParent(this);
        ended = false;
        pendingMask=lobbyMask&(dual?3u:1u);
        syncTransmit();
        retry->hide();
        leave->setText(tr("Cancel"));
        licence->setEnabled(false);
        status->setText(tr("Connecting to %1...").arg(host));
        connect(client, &Service::connectedInServer, this, [this](const ServerInfo&) {
            if (ended) return;
            joined = true;
#ifdef JAMTABA_PHONE_QR_TEST
            monitorButton->setEnabled(true);
#endif
            if (prefs.value("recordClips",false).toBool()) clips.start(clipFolder());
            entryMask=pendingMask;
            if(video){video->start();setCameraEnabled(cameraRequested);}
            if(!video || !video->sharing)announce();
            setProperty("loopRoomActive",true);
            if (directoryRoomState) directoryRoomState(true);
            roomLog.close();logStart=QDateTime::currentDateTime();
            syncTransmit();
            watchdog.stop();
            nickname = client->getConnectedUserName();
            showActivity((receive ? tr("Joined as %1. Receiving room audio. Transmission off.") : tr("Joined as %1. Chat only.")).arg(nickname));
            if(video && video->sharing)showActivity(tr("Joined as %1. Sharing video on channel 2. Audio transmission off.").arg(nickname));
            if(entryMask)showActivity(tr("Preparing transmission…"));
            licence->setEnabled(!client->getCurrentServerLicence().trimmed().isEmpty());
            redraw();
            input->setEnabled(true);
            send->setEnabled(true);
            leave->setText(tr("Leave room"));
        });
        connect(client, &Service::error, this, [this](const QString& error) {
            stop((joined ? tr("Connection lost. ") : tr("Unable to join. ")) + error.left(320));
        });
        connect(client, &Service::disconnectedFromServer, this, [this](const ServerInfo&) {
            stop(tr("Disconnected from room."));
        });
        auto updateTempo = [this] {
            auto* server = client->getCurrentServer();
            if(joined && server && receive){
                const int bpm=server->getBpm(), bpi=server->getBpi();
                const int old=receive->roomTempo.load();
                if(bpm>0 && old>0 && bpm!=old && hostButton && hostButton->isChecked()){
                    receive->follow=Receive::Unlinked;
                    hostButton->setChecked(false);hostButton->setText(syncLabel());
                    auto* notice=new QMessageBox(QMessageBox::Information,tr("Host sync"),
                        tr("The BPM has changed! Please stop your DAW and change BPM to %1, then re-arm DAW Sync.").arg(bpm),
                        QMessageBox::Ok,this);
                    notice->setAttribute(Qt::WA_DeleteOnClose);notice->setModal(false);notice->show();
                }
                if(bpm>0 && bpi>0 && 60000.*bpi/bpm>Receive::maxIntervalMs)
                    status->setText(tr("Room interval exceeds 120 seconds. Audio timing unavailable."));
                else receive->configure(bpm,bpi);
            }
            if(joined && server){
                serverValue(false,int(server->getBpm()));
                serverValue(true,int(server->getBpi()));
            }
            if (joined && server && !receive) tempo->setText(tr("%1 BPM   %2 BPI").arg(server->getBpm()).arg(server->getBpi()));
        };
        connect(client, &Service::serverInitialBpmBpiAvailable, this, updateTempo);
        connect(client, &Service::serverBpmChanged, this, updateTempo);
        connect(client, &Service::serverBpiChanged, this, updateTempo);
        connect(client,&Service::privateChatMessageReceived,this,[this](const User& sender,const QString& text){
            if (blockedNames.contains(sender.getName())) return;
            if(joined) if(auto* transcript=conversation(sender.getFullName(),false))
                transcript->appendPlainText(sender.getName()+": "+text.left(2000));
        });
        connect(client, &Service::serverTopicMessageReceived, this, [this](const QString& t) {
            if (joined) topic->setText(t.left(300));
        });
        client->videoDetected=[this](const QString& user){
            if(!joined || ended)return;
            client->reserveVideo(user);
            musicians[user][videoWire]=QStringLiteral("Video");
            redraw();
        };
        client->channelsChanged = [this](const User& user) {
            if (!joined) return;
            auto& channels = musicians[user.getFullName()];
            for (const auto& ch : user.getChannels()) {
                if(ch.getIndex()==videoWire){
                    if(ch.isActive() && !ch.isVoiceChatChannel() && ch.getName().trimmed().compare("Video",Qt::CaseInsensitive)==0)
                        client->reserveVideo(user.getFullName());
                    else if(client->videoUsers.remove(user.getFullName()) && video)
                        video->removePlayer(user.getFullName());
                }
                if (ch.isActive()) channels[ch.getIndex()] = ch.getName().left(80);
                else {
                    if(video)video->removePlayer(user.getFullName(),ch.getIndex());
                    channels.remove(ch.getIndex());
                    if(receive) receive->forget(channelKey(user.getFullName(),ch.getIndex()));
                }
            }
            redraw();
        };
        connect(client, &Service::userEntered, this, [this](const User& u) {
            if (!joined) return;
            if (!Service::isBotName(u.getName())) logLine(tr("%1 joined").arg(u.getName()));
            if (!musicians.contains(u.getFullName())) musicians.insert(u.getFullName(), QMap<int, QString>());
            redraw();
        });
        connect(client, &Service::userExited, this, [this](const User& u) {
            if (!joined) return;
            if (!Service::isBotName(u.getName())) logLine(tr("%1 left").arg(u.getName()));
            if(receive) for(int index:musicians.value(u.getFullName()).keys())
                receive->forget(channelKey(u.getFullName(),index));
            client->forgetUser(u.getFullName());
            if(video)video->removePlayer(u.getFullName());
            musicians.remove(u.getFullName());
            redraw();
        });
        connect(client, &Service::publicChatMessageReceived, this, [this](const User& u, const QString& text) {
            if (blockedNames.contains(u.getName())) return;
            if(joined && (u.getFullName().isEmpty() || u.getFullName()=="server@server")){
                auto msg=gui::chat::parseSystemVotingMessage(text);
                if(msg.isValidVotingMessage()){
                    const bool bpi=msg.isBpiVotingMessage();
                    auto& v=bpi?bpiVote:bpmVote;
                    const int target=int(msg.getVoteValue());
                    const int duration=int(msg.getExpirationTime())*1000;
                    const auto* field=bpi?tempoBpi:tempoBpm;
                    v.dismiss();
                    if(!v.accepted && v.proposed==target){
                        v.expiry.start(duration);
                    }else if(target!=v.current && target>=field->minimum() && target<=field->maximum()){
                        v.candidate=target;
                        v.chatButton->setText(tr("Vote for %1 %2").arg(target).arg(bpi?tr("BPI"):tr("BPM")));
                        v.chatExpiry.start(duration);
                        v.chatButton->show();
                    }
                }
            }
            if(joined && u.getFullName()!=nickname){
                const auto line=text.startsWith("/me ")?("* "+u.getName()+" "+text.mid(4)):u.getName()+": "+text;
                markUnread(1,tr("Ninjam Chat"));

                logLine(line.left(2100),u.getFullName());
                if(!u.getName().isEmpty())archiveMessage(line);
            }
        });
        watchdog.start(15000);
        client->startServerConnection(host, port, name, QList<ChannelMetadata>(),password);
    }
};
}
