#include "LooperPersistence.h"
#include "Looper.h"
#include "file/WaveFileWriter.h"
#include "audio/vorbis/VorbisEncoder.h"
#include "file/FileReaderFactory.h"
#include "audio/SamplesBufferResampler.h"
#include "Utils.h"

#include <QtConcurrent/QtConcurrent>
#include <QJsonDocument>
#include <QFileInfo>
#include <QSaveFile>
#include <QTemporaryDir>
#include <climits>

using audio::LoopInfo;
using audio::LoopSaver;
using audio::LoopLoader;
using audio::Looper;
using audio::SamplesBuffer;

LoopInfo::LoopInfo(quint32 bpm, quint16 bpi, const QString &name, bool audioIsEncoded, quint8 mode) :
    bpm(bpm),
    bpi(bpi),
    name(name),
    usingEncodedAudio(audioIsEncoded),
    looperMode(mode)
{
    //
}

LoopInfo::LoopInfo()
    : LoopInfo(0, 0, QString(), false, 0) // calling overloaded constructor
{
    //
}

bool LoopInfo::isValid() const
{
    return !name.isEmpty() && bpm > 0 && bpi > 0 && layers.size() > 0;
}

QString LoopInfo::toString(bool showBpm) const
{
    QString text = name;
    text += " (";

    if (showBpm)
        text += QString::number(bpm) + " BPM, ";

    text += QString::number(bpi) + " BPI, ";
    text += QString::number(layers.size()) + " layers";

    text += ")";

    return text;
}

void LoopInfo::addLayer(bool isLocked, float gain, float pan, bool postPan, bool empty, int fades)
{
    LoopLayerInfo layerInfo;
    layerInfo.locked = isLocked;
    layerInfo.gain = gain;
    layerInfo.pan = pan;
    layerInfo.postPan = postPan;
    layerInfo.empty = empty;
    layerInfo.fades = fades;
    layers.append(layerInfo);
}

// -------------------------------------------------------------------

LoopSaver::LoopSaver(const QString &savePath, Looper *looper) :
    savePath(savePath),
    looper(looper)
{

}

QList<quint8> LoopSaver::getLockedLayers(Looper *looper)
{
    QList<quint8> lockedLayers;
    for (int l = 0; l < looper->getLayers(); ++l) {
        if (looper->layerIsLocked(l))
            lockedLayers << l;
    }
    return lockedLayers;
}

bool LoopSaver::save(const QString &loopFileName, uint bpm, uint bpi, bool encodeInOggVorbis, float vorbisQuality, uint sampleRate, quint8 bitDepth)
{
    if (savePath.isEmpty() || loopFileName.isEmpty() || loopFileName == "." || loopFileName == ".."
        || QFileInfo(loopFileName).fileName() != loopFileName || looper->isStretching())
        return false;
    QDir loopDir(QDir(savePath).absoluteFilePath(loopFileName));
    if (QFileInfo(loopDir.absolutePath()).isSymLink()) return false;
    if (!loopDir.exists()) {
        if (!loopDir.mkpath(".")) {
            qCritical() << "Error creating loop dir" << loopDir;
            return false;
        }
    }

    QTemporaryDir stage(loopDir.filePath(".save-XXXXXX"));
    if (!stage.isValid()) return false;
    QDir temp(stage.path());
    QList<SamplesBuffer> layersSamples = looper->getLayersSamples(true);
    for (int layer = 0; layer < layersSamples.size(); ++layer) {
        if (!layersSamples.at(layer).getFrameLenght()) continue;
        if (!saveSamplesToDisk(stage.path(), layersSamples.at(layer), layer,
                               encodeInOggVorbis, vorbisQuality, sampleRate, bitDepth))
            return false;
    }

    QSaveFile jsonFile(QDir(savePath).absoluteFilePath(loopFileName) + ".json");
    if (jsonFile.open(QIODevice::WriteOnly)) {
        QJsonObject root;
        root["bpm"] = static_cast<int>(bpm);
        root["bpi"] = static_cast<int>(bpi);
        root["loopLenght"] = static_cast<int>(looper->getIntervalLenght());
        root["audioFormat"] = encodeInOggVorbis ? "ogg" : "wave";
        root["looperMode"] = static_cast<int>(looper->getMode());

        QJsonArray layers;
        for (quint8 l = 0; l < looper->getLayers(); ++l) {
            QJsonObject layer;
            layer["empty"] = !layersSamples.at(l).getFrameLenght();
            const int fades = looper->layerFades(l);
            layer["fadeIn"] = bool(fades & Looper::FadeIn);
            layer["fadeOut"] = bool(fades & Looper::FadeOut);
            layer["locked"] = looper->layerIsLocked(l);
            layer["gain"] = Utils::poweredGainToLinear(looper->getLayerGain(l));
            layer["pan"] = looper->getLayerPan(l);
            layer["postPan"] = looper->layerIsPostPan(l);
            layers.append(layer);
        }
        root["layers"] = layers;

        QJsonDocument doc(root);
        const auto bytes = doc.toJson();
        if (jsonFile.write(bytes) != bytes.size()) return false;
    } else {
        return false;
    }

    // Replace only the loop's own files. Keep previous layers until the
    // metadata commit succeeds, including when saving to a nearly full disk.
    QStringList installed, backups;
    auto rollback = [&] {
        for (const auto &name : installed) loopDir.remove(name);
        for (const auto &name : backups)
            if (!QFile::rename(temp.filePath(name + ".bak"), loopDir.filePath(name))) {
                stage.setAutoRemove(false);
                qCritical() << "Recover loop backup from" << stage.path();
            }
        return false;
    };
    for (int i = 0; i < layersSamples.size(); ++i) {
        const auto name = QString("layer_%1").arg(i) + (encodeInOggVorbis ? ".ogg" : ".wav");
        if (loopDir.exists(name)) {
            const QFileInfo existing(loopDir.filePath(name));
            if (!existing.isFile() || existing.isSymLink()) return rollback();
            if (!QFile::rename(loopDir.filePath(name), temp.filePath(name + ".bak"))) return rollback();
            backups << name;
        }
        if (temp.exists(name)) {
            if (!QFile::rename(temp.filePath(name), loopDir.filePath(name))) return rollback();
            installed << name;
        }
    }
    if (!jsonFile.commit()) return rollback();
    looper->acceptTempoChanges();
    return true;
}

bool LoopSaver::saveSamplesToDisk(const QString &savePath, const SamplesBuffer &buffer, quint8 layerIndex, bool encodeInOggVorbis, float vorbisQuality, uint sampleRate, quint8 bitDepth)
{
    Q_ASSERT(layerIndex < MAX_LOOP_LAYERS);
    Q_ASSERT(!savePath.isEmpty());

    if (!encodeInOggVorbis) {
        WaveFileWriter waveFileWriter;
        QString filePath = QDir(savePath).absoluteFilePath("layer_" + QString::number(layerIndex) + ".wav");
        return waveFileWriter.write(filePath, buffer, sampleRate, bitDepth);
    }
    else {
        vorbis::Encoder encoder(2, sampleRate, vorbisQuality);
        QByteArray encodedData = encoder.encode(buffer);
        encodedData.append(encoder.finishIntervalEncoding());
        QString filePath = QDir(savePath).absoluteFilePath("layer_" + QString::number(layerIndex) + ".ogg");
        QFile oggFile(filePath);
        if (oggFile.open(QFile::WriteOnly)) {
            return !encodedData.isEmpty() && oggFile.write(encodedData) == encodedData.size() && oggFile.flush();
        }
        else {
            qCritical() << "Can't write in the file " << filePath;
            return false;
        }
    }
}


// ++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

LoopLoader::LoopLoader(const QString &loadPath) :
    loadPath(loadPath)
{

}

void LoopLoader::load(LoopInfo loopInfo, Looper *looper, uint currentSampleRate, quint32 samplesPerInterval)
{
    if (!loopInfo.isValid())
        return;

    looper->setChanged(false);
    looper->setLoading(true);

    looper->stop();
    looper->setMode(static_cast<Looper::Mode>(loopInfo.getLooperMode()));
    looper->setLayers(loopInfo.getLayersCount(), true);

    bool audioIsEncoded = loopInfo.audioIsEncoded();
    QList<LoopLayerInfo> layersInfo = loopInfo.getLayersInfo();
    for (quint8 layer = 0; layer < layersInfo.size() && layer < MAX_LOOP_LAYERS; ++layer) {
        SamplesBuffer samples(2, samplesPerInterval);
        if (layersInfo.at(layer).empty) samples.setFrameLenght(0);
        bool loadResult = layersInfo.at(layer).empty || LoopLoader::loadLoopLayerSamples(loadPath, loopInfo.getName(), layer, audioIsEncoded, currentSampleRate, samples);
        if (loadResult) {
            looper->setLayerSamples(layer, samples, layersInfo.at(layer).postPan);
            looper->setLayerFades(layer, layersInfo.at(layer).fades);
            bool layerIsLocked = layersInfo.at(layer).locked;
            looper->setLayerLockedState(layer, layerIsLocked);
            looper->setLayerGain(layer, Utils::linearGainToPower(layersInfo.at(layer).gain));
            looper->setLayerPan(layer, layersInfo.at(layer).pan);
        }
    }

    looper->setLoading(false);
    looper->setLoopName(loopInfo.getName());
}

bool LoopLoader::loadAudioFile(const QString &filePath, uint currentSampleRate, SamplesBuffer &out)
{
    QFile audioFile(filePath);
    if (!audioFile.open(QFile::ReadOnly)) {
        qCritical() << "Error loading loop layer samples, can't open " << filePath << audioFile.errorString();
        out.setFrameLenght(0);
        return false;
    }

    const uint intervalFrames = out.getFrameLenght();
    auto fileReader = FileReaderFactory::createFileReader(filePath);
    quint32 audioFileSampleRate = 0;
    if (!fileReader->read(filePath, out, audioFileSampleRate))
        return false;

    if (audioFileSampleRate && currentSampleRate && currentSampleRate != audioFileSampleRate) {
        // WAV and Ogg readers limit decoding to the supplied buffer. A faster
        // source needs more frames for the same interval, before resampling.
        if (intervalFrames && out.getFrameLenght() == intervalFrames &&
            audioFileSampleRate > currentSampleRate) {
            const quint64 needed = (quint64(intervalFrames) * audioFileSampleRate
                                    + currentSampleRate - 1) / currentSampleRate;
            if (needed > INT_MAX || audioFileSampleRate > 768000)
                return false;
            out.setFrameLenght(uint(needed));
            out.zero();
            quint32 rate = 0;
            if (!fileReader->read(filePath, out, rate) || rate != audioFileSampleRate)
                return false;
        }
        const quint64 frames = (quint64(out.getFrameLenght()) * currentSampleRate
                          + audioFileSampleRate / 2) / audioFileSampleRate;
        if (!frames || frames > INT_MAX / 2)
            return false;
        SamplesBufferResampler resampler;
        const auto &converted = resampler.resample(out, int(frames));
        // Crop only after conversion. Ogg may pad a short decode with zeros.
        out.setFrameLenght(intervalFrames ? qMin(intervalFrames, uint(frames)) : uint(frames));
        out.set(converted);
    }

    return true;
}

bool LoopLoader::loadLoopLayerSamples(const QString &loadPath, const QString &loopName, quint8 layerIndex, bool audioIsEncoded, uint currentSampleRate, SamplesBuffer &out)
{
    QDir audioDir(QDir(loadPath).absoluteFilePath(loopName));
    if (!audioDir.exists()) {
        qCritical() << "Error loading loop layer samples, " << audioDir.absolutePath() << " not exists!";
        out.setFrameLenght(0);
        return false;
    }

    QString audioFileName("layer_" + QString::number(layerIndex) + (audioIsEncoded ? ".ogg" : ".wav"));
    QString audioFilePath(audioDir.absoluteFilePath(audioFileName));

    return LoopLoader::loadAudioFile(audioFilePath, currentSampleRate, out);
}

QList<LoopInfo> LoopLoader::loadLoopsInfo(const QString &loadPath, quint32 bpmToMatch)
{
    QList<LoopInfo> allInfos;

    QDir loadDir(loadPath);
    QDir::Filters filters = QDir::NoDotAndDotDot | QDir::Files;
    QFileInfoList fileInfoList = loadDir.entryInfoList(QStringList("*.json"), filters);
    for (const QFileInfo &fileInfo : fileInfoList) {
        QString loopFilePath = fileInfo.absoluteFilePath();
        LoopInfo loopInfo = LoopLoader::loadLoopInfo(loopFilePath);
        if (loopInfo.isValid() && loopInfo.getBpm() == bpmToMatch)
            allInfos.append(loopInfo);
    }

    return allInfos;
}

LoopInfo LoopLoader::loadLoopInfo(const QString &loopFilePath)
{
    QFile file(loopFilePath);
    if (!file.open(QFile::ReadOnly)) {
        qCritical() << "Error loading loop metada:" << file.errorString();
        return LoopInfo();
    }

    if (QFileInfo(file).suffix() != "json") {
        qCritical() << "Error loading loop metada, not a json file" << loopFilePath;
        return LoopInfo();
    }

    QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    QJsonObject root = doc.object();

    quint32 bpm = (root.contains("bpm") ? (root["bpm"].toInt()) : 0);
    quint16 bpi = (root.contains("bpi") ? (root["bpi"].toInt()) : 0);
    bool audioIsEncoded = root.contains("audioFormat") && root["audioFormat"].toString() == "ogg";
    QString loopName = QFileInfo(file).baseName();
    quint8 looperMode = root.contains("looperMode") ? root["looperMode"].toInt() : 0;

    LoopInfo loopInfo(bpm, bpi, loopName, audioIsEncoded, looperMode);

    if (root.contains("layers")) {
        if (root["layers"].isArray()) { // new loop file format
            QJsonArray layers = root["layers"].toArray();
            for (int i = 0; i < layers.size(); ++i) {
                QJsonObject layer = layers.at(i).toObject();
                bool isLocked = layer.contains("locked") ? layer["locked"].toBool() : false;
                float gain = layer.contains("gain") ? layer["gain"].toDouble() : 1.0;
                float pan = layer.contains("pan") ? layer["pan"].toDouble() : 0.0;
                loopInfo.addLayer(isLocked, gain, pan, layer.value("postPan").toBool(false), layer.value("empty").toBool(),
                                  (layer.value("fadeIn").toBool() ? Looper::FadeIn : 0) |
                                  (layer.value("fadeOut").toBool() ? Looper::FadeOut : 0));
            }
        }
        else { // using old loop file format
            int layers = root["layers"].toInt(0);
            for (int l = 0; l < layers; ++l) {
                loopInfo.addLayer(false, 1.0, 0.0);
            }
        }
    }

    return loopInfo;
}
