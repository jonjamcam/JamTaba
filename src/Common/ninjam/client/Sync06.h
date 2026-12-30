#pragma once
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>
#include <QStringList>

namespace sync06 {
inline QString prefix() { return QStringLiteral("__NINJAM_VST3_SIDESIGNAL__ "); }
inline QString json(const QJsonObject &o) {
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}
inline QString probe() {
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString type = QStringLiteral("intervalTransportProbe");
    return prefix() + json({{"type",type},{"payload",json({{"type",type},
        {"probeId",id},{"eventId","transportProbe:"+id}})}});
}
inline QJsonObject parse(const QStringList &args, bool direct, const QString &local) {
    if (args.size()<2 || args.first().isEmpty() || args.first()==local) return {};
    QString type, body;
    if (direct) {
        int last=args.size()-1;
        while (last>0 && args.at(last).isEmpty()) --last;
        if (last<2) return {};
        type=args.at(last-1);
        body=args.at(last);
    } else {
        const auto &line=args.at(1);
        if (line.size()>16384 || !line.startsWith(prefix())) return {};
        const auto wrapper=QJsonDocument::fromJson(line.mid(prefix().size()).toUtf8()).object();
        const auto target=wrapper.value("target").toString();
        if (!target.isEmpty() && target!="*" &&
            target.section('@',0,0).compare(local.section('@',0,0),Qt::CaseInsensitive)!=0) return {};
        type=wrapper.value("type").toString();
        body=wrapper.value("payload").toString();
    }
    if (body.size()>16384 || (type!="intervalSyncTag" && type!="intervalSyncAck" &&
        type!="intervalTransportProbe" && type!="intervalTransportProbeAck" &&
        type!="vdoRoom" && type!="videoTimingChange" && type!="opusSyncSupport")) return {};
    auto obj=QJsonDocument::fromJson(body.toUtf8()).object();
    if (obj.isEmpty() || obj.value("type").toString(type)!=type) return {};
    obj.insert("type",type);
    return obj;
}
inline QString guid(QString s) {
    s=s.toLower();
    s.remove('-');
    if (s.size()!=32 || s==QString(32,'0')) return {};
    for (const auto c:s) if (!QStringLiteral("0123456789abcdef").contains(c)) return {};
    return s;
}
inline qint64 estimate(const QJsonObject &tag, qint64 boundary) {
    const double start=tag.value("audioNtpStartTimeMs").toDouble();
    const double diff=boundary-start;
    if (!tag.value("ntpSynced").toBool() || start<=0 || diff<0 || diff>120000) return -1;
    return qRound64(diff);
}
}
