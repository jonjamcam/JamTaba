#pragma once
#include <QCheckBox>
#include <QDesktopServices>
#include <QJsonDocument>
#include <QJsonObject>
#include <QHostAddress>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>
#include <QUuid>
#include <QMap>

// One loopback session per launched camera. No external files or inbound commands.
class DesktopVideo final : public QObject {
    QTcpServer server;
    QByteArray host, path;
    QString room, label;
    QJsonObject delays;
    QMap<QString,quint64> generations;
    quint64 sequence=0;
    static QByteArray page() {
        return R"JAM(<!doctype html><meta charset=utf-8><title>Classic • Video 09</title>
<style>body{margin:0;background:#121823;color:white;font:16px system-ui}
header{padding:12px}iframe{width:100%;height:calc(100vh - 68px);border:0}</style>
<header><button id="stop">Stop camera</button> <span id="info">Connecting to Classic…</span></header>
<iframe allow="camera; autoplay; fullscreen" referrerpolicy="no-referrer"></iframe>
<script>
const frame=document.querySelector('iframe'), info=document.querySelector('#info');
const originVdo='https://vdo.ninja';
let active=true, failures=0, loaded=false;
function end(){
 active=false; frame.remove(); info.textContent='Video stopped. Close this tab.';
}
document.querySelector('#stop').onclick=end;
frame.onload=()=>{loaded=true};
async function poll(){
 if(!active)return;
 try {
  const result=await fetch('state',{cache:'no-store',signal:AbortSignal.timeout(3000)});
  if(!result.ok)throw Error();
  const state=await result.json();
  if(!active)return;
  failures=0;
  if(!frame.hasAttribute('src')){
   const query=new URLSearchParams({room:state.room,label:state.label,audiodevice:0,noaudio:1,
    chunked:1000,chunkbitrate:1000,bitrate:1000,quality:1,mfr:30,chunkindex:1,chunknack:1,
    chunknackattempts:8,chunknackdelay:250,chunkchunksize:4096,chunkcache:30000,
    chunkedbuffer:500,chunkbufferadaptive:0,chunkbufferfloor:0,chunkbufferceil:180000,buffer2:0,buffer:0});
   loaded=false; frame.src=originVdo+'/alpha/?'+query;
  }
  const requests=[];
  if(loaded)for(const [label,ms] of Object.entries(state.delays)){
   frame.contentWindow.postMessage({setBufferDelay:ms,label},originVdo);
   requests.push(label+' '+ms+' ms');
  }
  info.textContent=state.room+' • '+state.label+' • '+(requests.length?'Requested delay '+requests.join(', '):'Waiting for matched audio');
 } catch(e){if(++failures>=3)return end()}
 if(active)setTimeout(poll,1500);
}
poll();
</script>)JAM";
    }
    void accept() {
        while (server.hasPendingConnections()) {
            auto *socket=server.nextPendingConnection();
            socket->setParent(this);
            socket->setReadBufferSize(8192);
            connect(socket,&QTcpSocket::disconnected,socket,&QObject::deleteLater);
            QTimer::singleShot(5000,socket,&QTcpSocket::abort);
            connect(socket,&QTcpSocket::readyRead,this,[this,socket]{
                if (!socket->peek(8192).contains("\r\n\r\n")) return;
                auto lines=socket->readAll().split('\n');
                const auto request=lines.takeFirst().trimmed();
                bool valid=false;
                for (const auto &line:lines)
                    if (line.trimmed().toLower()==QByteArray("host: ")+host) valid=true;
                if (!server.isListening() || !valid) { socket->abort(); return; }
                QByteArray body,type;
                if (request=="GET "+path+" HTTP/1.1") {
                    type="text/html"; body=page();
                } else if (request=="GET "+path+"state HTTP/1.1") {
                    type="application/json";
                    body=QJsonDocument(QJsonObject{{"room",room},{"label",label},{"delays",delays}}).toJson();
                } else { socket->abort(); return; }
                socket->write("HTTP/1.1 200 OK\r\nConnection: close\r\nCache-Control: no-store\r\n"
                    "Referrer-Policy: no-referrer\r\nX-Frame-Options: DENY\r\n"
                    "Permissions-Policy: microphone=(), camera=(self \"https://vdo.ninja\")\r\n"
                    "Content-Security-Policy: default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'; frame-src https://vdo.ninja\r\n"
                    "Content-Type: "+type+"; charset=utf-8\r\nContent-Length: "+QByteArray::number(body.size())+"\r\n\r\n"+body);
                socket->disconnectFromHost();
            });
        }
    }
public:

    DesktopVideo() {
        connect(&server,&QTcpServer::newConnection,this,&DesktopVideo::accept);

    }
    void reset() {
        server.close(); generations.clear(); delays=QJsonObject();
    }
    void measured(QString user,int ms) {
        const auto key=user.section('@',0,0);
        if (key.isEmpty() || ms<0 || ms>180000) return;
        delays.insert(key,ms);
        const auto generation=++sequence;
        generations[key]=generation;
        QTimer::singleShot(120000,this,[this,key,generation]{
            if (generations.value(key)==generation) { delays.remove(key); generations.remove(key); }
        });
    }
    static QString suggested(QString name,quint16 port) {
        if (name.isEmpty() || name.toLower()=="localhost" || !QHostAddress(name).isNull()) return {};
        return name.section('.',0,0).toLower().replace(QRegularExpression("[^a-z0-9_]"),"_")
            +"_"+QString::number(port);
    }
    bool start(QString target,QString user) {
        server.close();
        if (!server.listen(QHostAddress::LocalHost,0)) return false;
        room=target; label=user.section('@',0,0).left(48);
        host="127.0.0.1:"+QByteArray::number(server.serverPort());
        path="/"+QUuid::createUuid().toString(QUuid::WithoutBraces).toLatin1()+"/";
        if (QDesktopServices::openUrl(QUrl::fromEncoded("http://"+host+path))) return true;
        server.close(); return false;
    }
};
