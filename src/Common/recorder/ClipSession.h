#pragma once
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMap>
#include <QSaveFile>
#include <QThreadPool>
#include <QUuid>
#include <atomic>

namespace recorder {
// Called on the control thread. A single FIFO worker commits each complete
// Vorbis file before publishing its GUID to the append-only NINJAM log.
class ClipSession {
    QThreadPool writer;
    QString folder;
    std::atomic<bool> failed{false};
    std::atomic<int> pending{0};
    int number = 0;
    struct Input { int interval; QByteArray bytes; };
    QMap<int, Input> inputs;
    // Worker only. Encoder tails may arrive after the next downbeat.
    // Keep a one-interval window so they remain under the original header.
    QMap<int,QByteArray> lines;
    struct Incoming {
        QString user, name;
        int channel;
        QByteArray data;
    };
    QMultiMap<qint64, Incoming> incoming;
    int queuedBytes = 0;
    static QByteArray quoted(QString text) {
        for (auto &c : text)
            if (c.unicode() < 32 || c == '"' || c == '\\') c = '_';
        return '"' + text.toUtf8() + '"';
    }
    static QString guid() { return QUuid::createUuid().toString(QUuid::Id128); }
    void enqueue(QByteArray line, QByteArray audio = {}, int origin = 0) {
        const int index = origin ? origin : number;
        if (!active()) return;
        int publishThrough = number;
        for (const auto &input : inputs)
            publishThrough = qMin(publishThrough, input.interval);
        if (pending.fetch_add(audio.size()) + audio.size() > 64*1024*1024) {
            pending -= audio.size();
            failed = true;
            return;
        }
        writer.start(QRunnable::create([this, line, audio, index, publishThrough]() mutable {
            if (!failed && !audio.isEmpty()) {
                const QString id = guid();
                QSaveFile file(folder + "/" + id + ".ogg");
                if (!file.open(QIODevice::WriteOnly) || file.write(audio)!=audio.size() || !file.commit())
                    failed = true;
                line.insert(line.indexOf(' ')+1, id.toLatin1()+" ");
            }
            if (!failed) {
                const bool end = line == "end\n";
                if (!end) lines[index] += line;
                QByteArray ready;
                while (!lines.isEmpty() && (end || lines.firstKey() <= publishThrough)) {
                    ready += lines.first();
                    lines.erase(lines.begin());
                }
                if (end) ready += line;
                QFile log(folder + "/clipsort.log");
                if (!log.open(QIODevice::WriteOnly|QIODevice::Append) ||
                    log.write(ready)!=ready.size() || !log.flush()) failed = true;
            }
            pending -= audio.size();
        }));
    }
public:
    ClipSession() { writer.setMaxThreadCount(1); }
    ~ClipSession() { stop(); }
    bool active() const { return !folder.isEmpty() && !failed; }
    bool error() const { return failed; }
    bool start(const QString &base, Qt::DateFormat format=Qt::ISODate) {
        stop();
        failed = false;
        QDir dir(base);
        QString name = QDateTime::currentDateTime().toString(format).replace(':','-')+"-"+guid().left(8);
        if (base.isEmpty() || !dir.isAbsolute() || !dir.mkpath(".") || !dir.mkdir(name)) {
            failed = true;
            return false;
        }
        folder = dir.filePath(name);
        return true;
    }
    void interval(int bpm, int bpi) {
        if (!active() || bpm<=0 || bpi<=0) return;
        for (auto it=inputs.begin(); it!=inputs.end();) {
            if (it->interval < number) it=inputs.erase(it);
            else ++it;
        }
        enqueue("interval "+QByteArray::number(++number)+" "+QByteArray::number(bpm)+".00 "+QByteArray::number(bpi)+"\n");
    }
    // Standalone hands off downloads on the next interval. VST3 has a
    // sample-accurate scheduled playback boundary for each received clip.
    void queueRemote(const QString &user, int channel, const QString &name,
                     const QByteArray &ogg, qint64 playAt = 0) {
        if (!active() || !ogg.startsWith("OggS")) return;
        if (queuedBytes + ogg.size() > 64*1024*1024) { failed=true; return; }
        queuedBytes += ogg.size();
        incoming.insert(playAt, Incoming{user,name,channel,ogg});
    }
    void playRemote(qint64 until = 0) {
        while (!incoming.isEmpty() && incoming.firstKey() <= until) {
            const auto item = incoming.begin();
            queuedBytes -= item->data.size();
            if (number)
                enqueue("user "+quoted(item->user)+" "+QByteArray::number(item->channel)+" "+quoted(item->name)+"\n", item->data);
            incoming.erase(item);
        }
    }
    void local(int channel, const QByteArray &part, bool first, bool last) {
        if (!active() || !number) return;
        if (first) inputs[channel] = Input{number,{}};
        if (!inputs.contains(channel)) return;
        auto &clip = inputs[channel].bytes;
        if (clip.size()+part.size()>32*1024*1024) { failed=true; return; }
        clip.append(part);
        if (last) {
            const auto complete = inputs.take(channel);
            if (complete.bytes.startsWith("OggS"))
                enqueue("local "+QByteArray::number(channel)+"\n",complete.bytes,complete.interval);
        }
    }
    void stop() {
        if (!folder.isEmpty()) {
            enqueue("end\n");
            writer.waitForDone();
            lines.clear();
        }
        incoming.clear();
        queuedBytes = 0;
        inputs.clear();
        number=0;
        folder.clear();
    }
};
}
