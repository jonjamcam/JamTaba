#pragma once
#include <QDateTime>
#include <QElapsedTimer>
#include <QTimer>
#include <QUdpSocket>
#include <QtEndian>
#include <functional>

// SNTP estimates UTC offset only. Never modify the system clock.
class Sync08Clock : public QObject {
    QUdpSocket socket;
    QTimer retry, timeout;
    QElapsedTimer age;
    QByteArray request;
    qint64 sent=0, correction=0;
    std::function<void(QString)> logLine;
    static qint64 ms(const char *p) {
        return (qint64(qFromBigEndian<quint32>(p))-2208988800LL)*1000+
               (quint64(qFromBigEndian<quint32>(p+4))*1000>>32);
    }
    void query() {
        socket.abort();
        request.clear();
        timeout.start(4500);
        socket.connectToHost("time.windows.com",123);
    }
public:
    static bool offset(const QByteArray &packet,const QByteArray &req,qint64 start,qint64 end,qint64 &result) {
        if (packet.size()<48 || req.size()!=48 || packet.mid(24,8)!=req.mid(40,8) ||
            (packet[0]&7)!=4 || (packet[0]&192)==192 || quint8(packet[1])<1 ||
            quint8(packet[1])>15 || end<start || end-start>1000) return false;
        const auto receive=ms(packet.constData()+32), transmit=ms(packet.constData()+40);
        if (receive>transmit || transmit-receive>end-start+2) return false;
        const auto delta=((receive-start)+(transmit-end))/2;
        if (qAbs(delta)>60000) return false;
        result=delta;
        return true;
    }
    explicit Sync08Clock(std::function<void(QString)> log): logLine(log) {
        timeout.setSingleShot(true);
        connect(&retry,&QTimer::timeout,this,[this]{query();});
        connect(&timeout,&QTimer::timeout,this,[this]{
            socket.abort();
            logLine(ready() ? "NTP refresh failed. Using recent sample." :
                              "NTP unavailable. Sending interval markers without UTC timestamps.");
        });
        connect(&socket,&QUdpSocket::connected,this,[this]{
            request=QByteArray(48,0);
            request[0]=0x23;
            sent=QDateTime::currentMSecsSinceEpoch();
            qToBigEndian<quint32>(quint32(sent/1000+2208988800LL),request.data()+40);
            qToBigEndian<quint32>(quint32((quint64(sent%1000)<<32)/1000),request.data()+44);
            socket.write(request);
        });
        connect(&socket,&QUdpSocket::readyRead,this,[this]{
            const auto packet=socket.read(512);
            if (!timeout.isActive() || !offset(packet,request,sent,QDateTime::currentMSecsSinceEpoch(),correction)) return;
            timeout.stop();
            socket.abort();
            age.start();
            logLine(QString("NTP clock correction %1 ms").arg(correction));
        });
    }
    bool ready() const { return age.isValid() && age.elapsed()<300000; }
    qint64 adjust(qint64 now) const { return ready()?now+correction:now; }
    void enable(bool on) {
        timeout.stop(); retry.stop(); socket.abort(); age.invalidate();
        if (on) { retry.start(120000); query(); }
    }
};
