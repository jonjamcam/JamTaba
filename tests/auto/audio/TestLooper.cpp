#include <QFile>
#include <QFutureWatcher>
#include <cmath>
#include <QFileInfo>
#include "TestLooper.h"

#include <QString>
#include <QTemporaryDir>
#include "looper/LooperPersistence.h"
#include "file/WaveFileWriter.h"
#include "audio/core/SamplesBuffer.h"
#include <QTest>
#include <QtGlobal>

#include "looper/Looper.h"
#include "looper/LooperLayer.h"

using namespace audio;

void TestLooper::savedLoopTail()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("layer_0.wav");
    for (uint source : {44100u, 48000u, 96000u}) {
        SamplesBuffer saved(2, source);
        saved.zero();
        for (uint i = source - source / 20; i < source; ++i) {
            saved.set(0, i, 0.5f);
            saved.set(1, i, -0.5f);
        }
        WaveFileWriter().write(path, saved, source, 16);
        for (uint host : {44100u, 48000u}) {
            SamplesBuffer restored(2, host);
            QVERIFY(LoopLoader::loadAudioFile(path, host, restored));
            QCOMPARE(restored.getFrameLenght(), host);
            QVERIFY(restored.get(0, host - 1) > 0.45f);
            QVERIFY(restored.get(1, host - 1) < -0.45f);
            QCOMPARE(restored.get(0, host / 2), 0.f);
        }
    }
}

void TestLooper::layerBalance()
{
    LooperLayer layer;
    layer.prepareForNewCycle(2, false);
    SamplesBuffer input(2, 2);
    input.zero();
    input.set(0, 0, 0.5f);
    input.set(1, 1, -0.25f);
    layer.setSamples(input);

    auto check = [&](float left, float right) {
        SamplesBuffer output(2, 2);
        output.zero();
        layer.mixTo(output, 2, 0, 1.f);
        QVERIFY(qAbs(output.get(0, 0) - left) < 1e-6f);
        QVERIFY(qAbs(output.get(1, 1) - right) < 1e-6f);
        QCOMPARE(output.get(1, 0), 0.f);
        QCOMPARE(output.get(0, 1), 0.f);
    };
    check(0.5f, -0.25f);
    layer.setPan(-1.f);
    check(0.5f, 0.f);
    layer.setPan(1.f);
    check(0.f, -0.25f);
    layer.setPan(0.5f);
    check(0.25f, -0.25f);
    layer.setPan(0.f);
    check(0.5f, -0.25f);
    layer.setPanContext(0, false);
    check(0.5f * 0.70710678f, -0.25f * 0.70710678f);
    layer.setPanContext(0, true);
    check(0.5f, -0.25f);
    layer.setPanContext(1, false);
    check(0.5f, -0.25f);
    layer.setPan(1.f);
    check(0.f, -0.25f * 1.41421356f);
}

void TestLooper::tenLayers()
{
    Looper looper;
    looper.setLayers(10, true);
    QCOMPARE(int(looper.getLayers()), 10);
    looper.setLayerGain(8, 0.25f);
    looper.setLayerGain(9, 0.75f);
    QCOMPARE(looper.getLayerGain(8), 0.25f);
    QCOMPARE(looper.getLayerGain(9), 0.75f);
    looper.setLayers(11, true);
    QCOMPARE(int(looper.getLayers()), 10);
}

void TestLooper::monitoringWhenPlayLockedAndHearAllAreChecked() // testing second problem described in #823
{
    const uint cycleLenght = 2;
    const uint layers = 2;

    Looper looper;
    looper.setLayers(layers, true);

    Looper::Mode modes[] = {Looper::Sequence, Looper::SelectedLayer, Looper::AllLayers};

    for (auto mode : modes) {
        looper.setMode(mode);

        // 'checking' the checkboxes
        looper.setOption(Looper::PlayLockedLayers, true);
        looper.setOption(Looper::HearAllLayers, true);

        looper.setLayerLockedState(0, true); // locking first layer

        // simulate pre-recorded material
        looper.startNewCycle(cycleLenght);
        for (uint l = 0; l < layers; ++l) {
            QString value = QString::number(l+1);
            looper.setLayerSamples(l, createBuffer(value + ", " + value));
            looper.setLayerPan(l, -1); // avoiding pan law in expected values
        }

        looper.selectLayer(1); // second layer, first layer is locked
        looper.clearCurrentLayer();

        // waiting to record
        looper.toggleRecording();
        Q_ASSERT(looper.isWaitingToRecord());

        // recording
        looper.startNewCycle(cycleLenght);
        Q_ASSERT(looper.isRecording());
        QVERIFY(looper.getCurrentLayerIndex() == 1);

        // check if monitoring is correct
        SamplesBuffer samples = createBuffer("2, 2");
        looper.addBuffer(samples); // recording '2, 2'

        looper.mixToBuffer(samples);

        checkExpectedValues("3, 3", samples);

        looper.startNewCycle(cycleLenght); // stop
    }
}

void TestLooper::hearLockedLayersOnlyAfterRecord()
{
    // testing first problem described in #823

    const uint layers = 3;
    const uint cycleLenght = 2;

    Looper looper;
    looper.setLayers(layers, true);
    looper.setMode(Looper::Sequence);

    // simulate pre-recorded material in first 3 layers
    looper.startNewCycle(cycleLenght);
    for (uint l = 0; l < layers; ++l) {
        QString value = QString::number(l+1);
        looper.setLayerSamples(l, createBuffer(value + ", " + value));
        looper.setLayerPan(l, -1); // avoiding pan law in expected values
    }

    // lock the 2 first layers
    looper.setLayerLockedState(0, true);
    looper.setLayerLockedState(1, true);

    // 'checking' the "play locked" checkbox
    looper.setOption(Looper::PlayLockedLayers, true);

    // focusing in unlocked layer
    looper.selectLayer(layers - 1); // focusing the last layer

    // recording
    looper.toggleRecording();
    Q_ASSERT(looper.isWaitingToRecord());

    looper.startNewCycle(cycleLenght);
    Q_ASSERT(looper.isRecording());
    QVERIFY(looper.getCurrentLayerIndex() == 2);

    looper.addBuffer(createBuffer("1, 1"));

    // auto stop recording when start new cycle
    looper.startNewCycle(cycleLenght);
    Q_ASSERT(looper.isPlaying());

    // check if the first layer content (the first locked layer) will be played correctly
    QCOMPARE(looper.getCurrentLayerIndex(), static_cast<quint8>(0)); // check if the looper is playing the first locked layer (first layer)

    SamplesBuffer out(1, cycleLenght);
    looper.mixToBuffer(out);
    checkExpectedValues("1, 1", out); // checking if the first locked layer is rendered correctly

    looper.startNewCycle(cycleLenght); // go to next (2nd) locked layer

    out.zero();
    looper.mixToBuffer(out);
    checkExpectedValues("2, 2", out); // checking if the second locked layer is rendered correctly

    // checking if the next layer will be the first (because we playing locked layers only)
    out.zero();
    looper.startNewCycle(cycleLenght); // now the current layer is 0
    QVERIFY(looper.getCurrentLayerIndex() == static_cast<quint8>(0));
    looper.mixToBuffer(out);
    checkExpectedValues("1, 1", out);
}

void TestLooper::waitingToRecordAndPreserveRecordedMaterialWhenSkipRecording()
{
    QFETCH(QString, preRecordedSamples);
    QFETCH(bool, overdubbing);

    const quint8 layers = 1;

    Looper looper;
    looper.setLayers(layers, true);
    looper.setMode(Looper::SelectedLayer);
    looper.setOption(Looper::Overdub, overdubbing);
    looper.setOption(Looper::HearAllLayers, true);

    for (int l = 0; l < layers; ++l) {
        looper.setLayerPan(l, -1); // avoiding pan law in expected values
    }

    //create pre recorded content
    looper.startNewCycle(2);
    looper.setLayerSamples(0, createBuffer(preRecordedSamples));

    checkExpectedValues(preRecordedSamples, looper.getLayersSamples().first());

    looper.selectLayer(0);
    looper.toggleRecording(); // waiting state
    Q_ASSERT(looper.isWaitingToRecord());

    looper.addBuffer(createBuffer(("0, 0"))); // always input silence to test if pre recorded material will be erased

    SamplesBuffer out(2, 2);
    looper.mixToBuffer(out);

    looper.toggleRecording(); // abort recording

    looper.startNewCycle(2);
    looper.togglePlay();

    checkExpectedValues(preRecordedSamples, out);
}

void TestLooper::waitingToRecordAndPreserveRecordedMaterialWhenSkipRecording_data()
{
    QTest::addColumn<QString>("preRecordedSamples");
    QTest::addColumn<bool>("overdubbing");

    QTest::newRow("Test overdubbing = false") << QString("1, 1") << false;
    //QTest::newRow("Test overdubbing = true") << QString("1, 1") << true;

}

void TestLooper::autoPlayAfterRecording()
{
    QFETCH(quint8, layers);
    QFETCH(quint8, recLayer);
    QFETCH(Looper::Mode, looperMode);
    QFETCH(QList<quint8>, lockedLayers);
    QFETCH(QList<quint8>, expectedRecLayers);

    Looper looper;
    looper.setLayers(layers, true);
    looper.selectLayer(recLayer);
    looper.setMode(looperMode);
    looper.setOption(Looper::Overdub, false);

    for (quint8 lockedLayer : lockedLayers)
        looper.setLayerLockedState(lockedLayer, true);

    looper.toggleRecording(); // waiting state

    for (quint8 i = 0; i < expectedRecLayers.size(); ++i) {
        looper.startNewCycle(2);
        QCOMPARE(looper.getCurrentLayerIndex(), expectedRecLayers.at(i));
    }
    looper.startNewCycle(2); // start a new cycle to stop recording

    QVERIFY(looper.isPlaying());
}

void TestLooper::autoPlayAfterRecording_data()
{
    QTest::addColumn<Looper::Mode>("looperMode");
    QTest::addColumn<quint8>("layers");
    QTest::addColumn<quint8>("recLayer");
    QTest::addColumn<QList<quint8>>("lockedLayers");
    QTest::addColumn<QList<quint8>>("expectedRecLayers");

    QTest::newRow("Sequence, 4 layers, no locked layers, rec layer=0")
            << Looper::Sequence       // looper mode
            << quint8(4)              // layers
            << quint8(0)              // rec layer
            << (QList<quint8>())      // locked layers
            << (QList<quint8>() << 0 << 1 << 2 << 3);     // expected rec layers

    QTest::newRow("Sequence, 4 layers, no locked layers, rec layer=2")
            << Looper::Sequence       // looper mode
            << quint8(4)              // layers
            << quint8(2)              // rec layer
            << (QList<quint8>())      // locked layers
            << (QList<quint8>() << 2 << 3);     // expected rec layers

    QTest::newRow("Sequence, 4 layers, no locked layers, rec layer=3")
            << Looper::Sequence       // looper mode
            << quint8(4)              // layers
            << quint8(3)              // rec layer
            << (QList<quint8>())      // locked layers
            << (QList<quint8>() << 3);     // expected rec layers


    QTest::newRow("Sequence, 4 layers, first layer locked, rec layer=0")
            << Looper::Sequence                 // looper mode
            << quint8(4)                        // layers
            << quint8(0)                        // rec layer
            << (QList<quint8>() << 0)           // locked layers
            << (QList<quint8>() << 1 << 2 << 3);// expected recording layers

    QTest::newRow("Sequence, 4 layers, first layer locked, rec layer=2")
            << Looper::Sequence                 // looper mode
            << quint8(4)                        // layers
            << quint8(2)                        // rec layer
            << (QList<quint8>() << 0)           // locked layers
            << (QList<quint8>() << 2 << 3);// expected recording layers

    QTest::newRow("AllLayers, 4 layers, first layer locked, rec layer=1")
            << Looper::AllLayers                 // looper mode
            << quint8(4)                        // layers
            << quint8(1)                        // rec layer
            << (QList<quint8>() << 0)           // locked layers
            << (QList<quint8>() << 1 << 2 << 3);// expected recording layers

    QTest::newRow("Sequence, 4 layers, 2nd layer locked, rec layer=0")
            << Looper::Sequence                 // looper mode
            << quint8(4)                        // layers
            << quint8(0)                        // rec layer
            << (QList<quint8>() << 1)           // locked layers
            << (QList<quint8>() << 0 << 2 << 3);// expected recording layers

    QTest::newRow("Sequence, 4 layers, 3rd layer locked, rec layer=0")
            << Looper::Sequence                 // looper mode
            << quint8(4)                        // layers
            << quint8(0)                        // rec layer
            << (QList<quint8>() << 2)           // locked layers
            << (QList<quint8>() << 0 << 1 << 3);// expected recording layers

    QTest::newRow("Sequence, 4 layers, First 2 layers locked, rec layer=0")
            << Looper::Sequence                 // looper mode
            << quint8(4)                        // layers
            << quint8(0)                        // rec layer
            << (QList<quint8>() << 0 << 1)      // locked layers
            << (QList<quint8>() << 2 << 3);// expected recording layers

    QTest::newRow("Sequence, 4 layers, Last 2 layers locked, rec layer=0")
            << Looper::Sequence                 // looper mode
            << quint8(4)                        // layers
            << quint8(0)                        // rec layer
            << (QList<quint8>() << 2 << 3)      // locked layers
            << (QList<quint8>() << 0 << 1);// expected recording layers

    QTest::newRow("Sequence, 4 layers, Last 2 layers locked, rec layer=3")
            << Looper::Sequence                 // looper mode
            << quint8(4)                        // layers
            << quint8(3)                        // rec layer
            << (QList<quint8>() << 2 << 3)      // locked layers
            << (QList<quint8>() << 0 << 1);// expected recording layers

}

void TestLooper::invalidRecordingStart()
{
    QFETCH(quint8, layers);
    QFETCH(quint8, recLayer);
    QFETCH(Looper::Mode, looperMode);
    QFETCH(QList<quint8>, lockedLayers);

    Looper looper;
    looper.setLayers(layers, true);
    looper.selectLayer(recLayer);
    looper.setMode(looperMode);

    for (quint8 lockedLayer : lockedLayers)
        looper.setLayerLockedState(lockedLayer, true);

    looper.toggleRecording(); // try rec in invalid state

    QVERIFY(looper.isStopped());
}

void TestLooper::invalidRecordingStart_data()
{
    QTest::addColumn<Looper::Mode>("looperMode");
    QTest::addColumn<quint8>("layers");
    QTest::addColumn<quint8>("recLayer");
    QTest::addColumn<QList<quint8>>("lockedLayers");

    QTest::newRow("Sequence, 4 layers, rec layer=0, all layers locked")
            << Looper::Sequence                         // looper mode
            << quint8(4)                                // layers
            << quint8(0)                                // rec layer
            << (QList<quint8>() << 0 << 1 << 2 << 3);    // locked layers
}

void TestLooper::playing()
{
    QFETCH(quint8, layers);
    QFETCH(QSet<quint8>, lockedLayers);
    QFETCH(QList<quint8>, expectedCurrentLayers);

    Looper looper;
    looper.setLayers(layers, true);
    looper.selectLayer(layers - 1); // simulate looper in last layer, and in next interval the layer will be the first
    looper.setMode(Looper::Sequence);
    looper.setOption(Looper::PlayLockedLayers, !lockedLayers.isEmpty());

    // lock layers
    for (int l = 0; l < looper.getLayers(); ++l) {
        if (lockedLayers.contains(l))
            looper.setLayerLockedState(l, true);
    }

    looper.play();

    for (int l = 0; l < expectedCurrentLayers.size(); ++l) {
        looper.startNewCycle(2); // start new cycle and increment layer index
        Q_ASSERT(looper.getCurrentLayerIndex() == expectedCurrentLayers.at(l));
    }
}

void TestLooper::playing_data()
{
    QTest::addColumn<quint8>("layers");
    QTest::addColumn<QSet<quint8>>("lockedLayers");
    QTest::addColumn<QList<quint8>>("expectedCurrentLayers");

    QTest::newRow("4 layers, no locked layers") << quint8(4) << (QSet<quint8>()) << (QList<quint8>() << 0 << 1 << 2 << 3);
    QTest::newRow("4 layers, 1st layer locked, playing locked only") << quint8(4) << (QSet<quint8>() << 0) << (QList<quint8>() << 0 << 0 << 0 << 0);
    QTest::newRow("1 layers, 1st layer locked, playing locked only") << quint8(1) << (QSet<quint8>() << 0) << (QList<quint8>() << 0);
    QTest::newRow("2 layers, All layers locked, playing locked only") << quint8(2) << (QSet<quint8>() << 0 << 1) << (QList<quint8>() << 0 << 1);
    QTest::newRow("2 layers, 1st layer locked, playing locked only") << quint8(2) << (QSet<quint8>() << 0) << (QList<quint8>() << 0 << 0);
    QTest::newRow("2 layers, 2nd layer locked, playing locked only") << quint8(2) << (QSet<quint8>() << 1) << (QList<quint8>() << 1 << 1);
}

void TestLooper::recordAndHearingIncommingAudioThroughLooperLayerSettings()
{
    QFETCH(QString, incommingSamples);
    QFETCH(float, recLayerGain);
    QFETCH(quint8, recLayer);
    QFETCH(quint8, layers);
    QFETCH(QString, expectedSamples);
    QFETCH(bool, hearingAllLayers);
    QFETCH(bool, playingLockedLayers);
    QFETCH(Looper::Mode, looperMode);
    QFETCH(QList<quint8>, lockedLayers);

    Looper looper;
    looper.setMode(looperMode);
    looper.setLayers(layers, true);

    for (uint l = 0; l < layers; ++l)
        looper.setLayerPan(l, -1); // avoiding pan law in expected values

    QVERIFY(recLayer < layers);
    QVERIFY(lockedLayers.size() <= layers);

    looper.setLayerGain(recLayer, recLayerGain);

    looper.setOption(Looper::HearAllLayers, hearingAllLayers);
    looper.setOption(Looper::PlayLockedLayers, playingLockedLayers);

    for (quint8 lockedLayer : lockedLayers)
        looper.setLayerLockedState(lockedLayer, true);

    looper.selectLayer(recLayer);

    looper.startNewCycle(incommingSamples.size());
    looper.toggleRecording(); // waiting to record
    QVERIFY(looper.isWaitingToRecord());

    // recording
    looper.startNewCycle(incommingSamples.size());
    Q_ASSERT(looper.isRecording());

    SamplesBuffer buffer = createBuffer(incommingSamples);
    looper.addBuffer(buffer);   // rec
    looper.mixToBuffer(buffer); // render

    checkExpectedValues(expectedSamples, buffer);
}

void TestLooper::recordAndHearingIncommingAudioThroughLooperLayerSettings_data()
{
    QTest::addColumn<QString>("incommingSamples");
    QTest::addColumn<float>("recLayerGain");
    QTest::addColumn<quint8>("recLayer");
    QTest::addColumn<quint8>("layers");
    QTest::addColumn<QString>("expectedSamples");
    QTest::addColumn<bool>("hearingAllLayers");
    QTest::addColumn<bool>("playingLockedLayers");
    QTest::addColumn<Looper::Mode>("looperMode");
    QTest::addColumn<QList<quint8>>("lockedLayers");

    QTest::newRow("50% gain, Hearing all layers, playing locked, Sequence mode, no locked layers")
            << QString("2, 2")  // incomming samples
            << 0.5f             // rec layer gain
            << quint8(0)        // rec layer
            << quint8(1)        // layers
            << QString("1, 1")  // expected samples
            << true             // hearingAllLayers
            << true             // playingLockedLayers
            << Looper::Sequence
            << QList<quint8>(); // locked layers

    QTest::newRow("50% gain, Hearing all layers, playing locked, Selected Layer mode, first layer locked")
            << QString("4, 4")  // incomming samples
            << 0.5f             // layer gain
            << quint8(1)        // rec layer
            << quint8(2)        // layers
            << QString("2, 2")  // expected samples
            << true             // hearingAllLayers
            << true             // playingLockedLayers
            << Looper::SelectedLayer
            << (QList<quint8>() << 0); // locked layers

    QTest::newRow("50% gain, Playing locked, ALL Layers mode, first layer locked")
            << QString("4, 4")  // incomming samples
            << 0.5f             // layer gain
            << quint8(1)        // rec layer
            << quint8(2)        // layers
            << QString("2, 2")  // expected samples
            << false             // hearingAllLayers
            << true             // playingLockedLayers
            << Looper::AllLayers
            << (QList<quint8>() << 0); // locked layers
}

void TestLooper::waitingToRecordAndHearingIncommingAudioThroughLooperLayerSettings()
{
    QFETCH(QString, incommingSamples);
    QFETCH(float, layerGain);
    QFETCH(QString, expectedSamples);

    Looper looper;
    looper.setMode(Looper::SelectedLayer);
    looper.setLayers(1, true);
    looper.setLayerPan(0, -1); // avoiding pan law in expected values

    looper.setLayerGain(0, layerGain);

    looper.startNewCycle(incommingSamples.size());
    looper.toggleRecording(); // waiting to record
    Q_ASSERT(looper.isWaitingToRecord());

    looper.addBuffer(createBuffer(incommingSamples));

    SamplesBuffer out(2, expectedSamples.size());
    looper.mixToBuffer(out);

    checkExpectedValues(expectedSamples, out);
}

void TestLooper::waitingToRecordAndHearingIncommingAudioThroughLooperLayerSettings_data()
{
    QTest::addColumn<QString>("incommingSamples");
    QTest::addColumn<float>("layerGain");
    QTest::addColumn<QString>("expectedSamples");

    QTest::newRow("50% gain I")
            << QString("2, 2") // incomming samples
            << 0.5f  // layer gain
            << QString("1, 1"); // expected samples

    QTest::newRow("50% gain II")
            << QString("4, 4") // incomming samples
            << 0.5f  // layer gain
            << QString("2, 2"); // expected samples
}

void TestLooper::waitingToRecordAndHearingPreRecordedMaterial()
{
    QFETCH(Looper::Mode, looperMode);
    QFETCH(QString, expectedSamples);

    const quint8 layers = 2;
    bool overdubbing = true;

    Looper looper;
    looper.setLayers(layers, true);

    //create content in all layers
    looper.setMode(Looper::Sequence);
    looper.toggleRecording();
    for (int l = 0; l < layers; ++l) {
        looper.setLayerPan(l, -1); // avoiding pan law in expected values
        looper.startNewCycle(2);
        Q_ASSERT(looper.isRecording());
        QString value(QString::number(1)); // (1, 1) in all layers
        looper.addBuffer(createBuffer(value + ", " + value));
    }
    looper.stop(); // finish recording
    Q_ASSERT(looper.isStopped());

    looper.setMode(looperMode); // switch to test looper mode
    looper.setOption(Looper::Overdub, overdubbing);
    looper.setOption(Looper::HearAllLayers, true);
    looper.selectLayer(0);// recording in first layer

    looper.toggleRecording(); // waiting state
    Q_ASSERT(looper.isWaitingToRecord());

    SamplesBuffer out = createBuffer("0, 0");
    looper.mixToBuffer(out);
    checkExpectedValues(expectedSamples, out);
}

void TestLooper::waitingToRecordAndHearingPreRecordedMaterial_data()
{
    QTest::addColumn<Looper::Mode>("looperMode");
    QTest::addColumn<QString>("expectedSamples");

    QTest::newRow("Hearing pre record material while Waiting (SELECTED mode)")
            << Looper::SelectedLayer
            << QString("2, 2");

    QTest::newRow("Hearing pre record material while Waiting (ALL_LAYERS mode)")
            << Looper::AllLayers
            << QString("2, 2");

    QTest::newRow("Hearing pre record material while Waiting (Sequence mode)")
            << Looper::Sequence
            << QString("2, 2"); // hear is activated by default in this test
}

void TestLooper::recording()
{
    QFETCH(Looper::Mode, looperMode);
    QFETCH(quint8, layers);
    QFETCH(QList<quint8>, recordingLayers);
    QFETCH(bool, hearAllLayers);
    QFETCH(bool, overdubbing);
    QFETCH(QString, defaultLayersContent);
    QFETCH(QString, inputSamples);
    QFETCH(QString, expectedFirstOutput);
    QFETCH(QString, expectedSecondOutput);

    Looper looper;
    looper.setLayers(layers, true);
    for (uint l = 0; l < layers; ++l)
        looper.setLayerPan(l, -1); // 100% left to not apply pan law in expected values

    //create content in all layers
    looper.setMode(Looper::Sequence);
    looper.toggleRecording();
    for (int l = 0; l < layers; ++l) {
        looper.startNewCycle(2);
        looper.addBuffer(createBuffer(defaultLayersContent));
    }
    looper.stop(); // finish recording default layers content

    looper.setMode(looperMode);
    looper.setOption(Looper::Overdub, overdubbing);
    looper.setOption(Looper::HearAllLayers, hearAllLayers);

    looper.selectLayer(recordingLayers.first());

    looper.toggleRecording(); // waiting state

    QString expectedOutputs[] = {expectedFirstOutput, expectedSecondOutput};

    for (int i = 0; i < 2; ++i) {
        looper.startNewCycle(2);
        Q_ASSERT(looper.getCurrentLayerIndex() == recordingLayers.at(i));
        SamplesBuffer buffer = createBuffer(inputSamples);
        looper.addBuffer(buffer);
        looper.mixToBuffer(buffer);
        checkExpectedValues(expectedOutputs[i], buffer);
    }
}

void TestLooper::recording_data()
{
    QTest::addColumn<Looper::Mode>("looperMode");
    QTest::addColumn<quint8>("layers");
    QTest::addColumn<QList<quint8>>("recordingLayers");
    QTest::addColumn<bool>("hearAllLayers");
    QTest::addColumn<bool>("overdubbing");
    QTest::addColumn<QString>("defaultLayersContent");
    QTest::addColumn<QString>("inputSamples");
    QTest::addColumn<QString>("expectedFirstOutput");
    QTest::addColumn<QString>("expectedSecondOutput");

    Looper::Mode modes[] = {Looper::Sequence, Looper::SelectedLayer};
    for (int layer = 0; layer < 4; ++layer) {
        for (Looper::Mode mode : modes) {
            QString title(Looper::getModeString(mode) + " mode, 4 layers, rec layer( " + QString::number(layer) + "), Overdubbing");
            QTest::newRow(title.toUtf8().data())
                    << mode // looperMode
                    << quint8(4)        // layers
                    << (QList<quint8>() << layer << layer)        // recordingLayer
                    << false            // hearAllLayers
                    << true             // overdubbing
                    << QString("1, 1")  // defaultLayersContent
                    << QString("1, 1")  // inputSamples
                    << QString("2, 2")  // expectedFirstOutput
                    << QString("3, 3"); // expectedSecondOutput
        }
    }

    QTest::newRow("Sequence mode, 4 layers, rec layer = 0, overdubbing, hearing all")
            << Looper::Sequence // looperMode
            << quint8(4)        // layers
            << (QList<quint8>() << 0 << 0)        // recordingLayer
            << true             // hearAllLayers
            << true             // overdubbing
            << QString("1, 1")  // defaultLayersContent
            << QString("1, 1")  // inputSamples
            << QString("5, 5")  // expectedFirstOutput
            << QString("6, 6"); // expectedSecondOutput

    QTest::newRow("Sequence mode, 4 layers, rec layer = 0")
            << Looper::Sequence // looperMode
            << quint8(4)        // layers
            << (QList<quint8>() << 0 << 1)        // recordingLayer
            << false            // hearAllLayers
            << false            // overdubbing
            << QString("0, 0")  // defaultLayersContent
            << QString("1, 1")  // inputSamples
            << QString("1, 1")  // expectedFirstOutput
            << QString("1, 1"); // expectedSecondOutput


    QTest::newRow("ALL_LAYERS mode, 4 layers, rec layer = 1, overdubbing, hearing all")
            << Looper::AllLayers // looperMode
            << quint8(4)        // layers
            << (QList<quint8>() << 1 << 1)        // recordingLayers
            << true             // hearAllLayers (always ON in ALL_LAYERS mode)
            << true             // overdubbing
            << QString("1, 1")  // defaultLayersContent
            << QString("1, 1")  // inputSamples
            << QString("5, 5")  // expectedFirstOutput
            << QString("6, 6"); // expectedSecondOutput

    QTest::newRow("ALL_LAYERS mode, 4 layers, rec layer = 0, hearing all (always ON in this mode)")
            << Looper::AllLayers       // looperMode
            << quint8(4)                // layers
            << (QList<quint8>() << 0 << 1)   // recordingLayers
            << true                     // hearAllLayers (always ON in ALL_LAYERS mode)
            << false                    // overdubbing
            << QString("1, 1")          // defaultLayersContent
            << QString("1, 1")          // inputSamples
            << QString("4, 4")          // expectedFirstOutput
            << QString("4, 4");         // expectedSecondOutput

    QTest::newRow("SELECTED_LAYERS mode, 4 layers, rec layer = 2, overdubbing, hear all")
            << Looper::SelectedLayer // looperMode
            << quint8(4)        // layers
            << (QList<quint8>() << 2 << 2)        // recordingLayers
            << true             // hearAllLayers
            << true             // overdubbing
            << QString("1, 1")  // defaultLayersContent
            << QString("1, 1")  // inputSamples
            << QString("5, 5")  // expectedFirstOutput
            << QString("6, 6"); // expectedSecondOutput

}

void TestLooper::resizeLayersAndCopySamples()
{
    QFETCH(QStringList, initialBuffer);
    QFETCH(QStringList, finalBuffer);

    Looper looper;
    looper.setLayers(1, true);

    // simulate recording
    looper.toggleRecording();
    looper.startNewCycle(initialBuffer.count());
    Q_ASSERT(looper.isRecording());
    looper.addBuffer(createBuffer(initialBuffer.join(',')));

    uint newSamplesPerCycle = finalBuffer.count();
    looper.startNewCycle(newSamplesPerCycle); // force recording stop, resize and copy samples

    SamplesBuffer out(1, newSamplesPerCycle);
    looper.setLayerPan(0, -1); // 100% left to not apply pan law in expected values
    looper.mixToBuffer(out);
    checkExpectedValues(finalBuffer.join(','), out);
}

void TestLooper::resizeLayersAndCopySamples_data()
{
    QTest::addColumn<QStringList>("initialBuffer");
    QTest::addColumn<QStringList>("finalBuffer");

    QTest::newRow("3 samples resized to 6") << (QStringList() << "1" << "2" << "3") << (QStringList() << "1" << "2" << "3" << "1" << "2" << "3");
    QTest::newRow("2 samples, resized to 6") << (QStringList() << "1" << "2") << (QStringList() << "1" << "2" << "1" << "2" << "1" << "2");
    QTest::newRow("2 samples, resized to 8") << (QStringList() << "1" << "2") << (QStringList() << "1" << "2" << "1" << "2" << "1" << "2" << "1" << "2");
    QTest::newRow("4 samples, resized to 2") << (QStringList() << "1" << "2" << "3" << "4") << (QStringList() << "1" << "2");
    QTest::newRow("4 samples, resized to 3") << (QStringList() << "1" << "2" << "3" << "4") << (QStringList() << "1" << "2" << "3");
    QTest::newRow("2 samples, resized to 3") << (QStringList() << "1" << "2") << (QStringList() << "1" << "2" << "1");
    QTest::newRow("2 samples, resized to 5") << (QStringList() << "1" << "2") << (QStringList() << "1" << "2" << "1" << "2" << "1");
}

void TestLooper::firstUnlockedLayer()
{
    QFETCH(quint8, maxLayers);
    QFETCH(QList<quint8>, lockedLayers);
    QFETCH(quint8, currentLayer);
    QFETCH(int, expectedRecordingLayer);
    QFETCH(bool, isWaiting);

    Looper looper;
    looper.setMode(Looper::SelectedLayer);
    looper.setLayers(maxLayers, true);
    looper.selectLayer(currentLayer);

    for (quint8 layer : lockedLayers)
        looper.setLayerLockedState(layer, true);

    looper.toggleRecording(); // activate recording and check the currentLayerIndex

    QVERIFY(looper.getCurrentLayerIndex() == expectedRecordingLayer);
    QVERIFY(looper.isWaitingToRecord() == isWaiting);

}

void TestLooper::firstUnlockedLayer_data()
{
    QTest::addColumn<quint8>("maxLayers");
    QTest::addColumn<QList<quint8>>("lockedLayers");
    QTest::addColumn<quint8>("currentLayer");
    QTest::addColumn<int>("expectedRecordingLayer");
    QTest::addColumn<bool>("isWaiting"); //expected looper state

    QTest::newRow("One layer, no lock") << quint8(1) << QList<quint8>() << quint8(0) << int(0) << true;
    QTest::newRow("One layer, first layer locked") << quint8(1) << (QList<quint8>() << 0) << quint8(0) << int(0) << false;

    QTest::newRow("2 layers, second layer locked, current layer=0") << quint8(2) << (QList<quint8>() << 1) << quint8(0) << int(0) << true;
    QTest::newRow("2 layers, second layer locked, current layer=1") << quint8(2) << (QList<quint8>() << 1) << quint8(1) << int(0) << true;
    QTest::newRow("2 layers, first layer locked, current layer=0") << quint8(2) << (QList<quint8>() << 0) << quint8(0) << int(1) << true;

    QTest::newRow("4 layers, no lock, current layer=3") << quint8(4) << QList<quint8>() << quint8(3) << int(3) << true;
    QTest::newRow("4 layers, fist layer locked, current layer=0") << quint8(4) << (QList<quint8>() << 0) << quint8(0) << int(1) << true;
    QTest::newRow("4 layers, fist layer locked, current layer=1") << quint8(4) << (QList<quint8>() << 0) << quint8(1) << int(1) << true;
    QTest::newRow("4 layers, fist layer locked, current layer=2") << quint8(4) << (QList<quint8>() << 0) << quint8(2) << int(2) << true;
    QTest::newRow("4 layers, third layer locked, current layer=0") << quint8(4) << (QList<quint8>() << 2) << quint8(0) << int(0) << true;
    QTest::newRow("4 layers, first 3 layers locked, current layer=2") << quint8(4) << (QList<quint8>() << 0 << 1 << 2) << quint8(2) << int(3) << true;
    QTest::newRow("4 layers, layers 0 and 2 locked, current layer=2") << quint8(4) << (QList<quint8>() << 0 << 2) << quint8(2) << int(3) << true;
    QTest::newRow("4 layers, layers last 3 layers locked, current layer=2") << quint8(4) << (QList<quint8>() << 1 << 2 << 3) << quint8(2) << int(0) << true;

    QTest::newRow("4 layers, all layers locked, can't record") << quint8(4) << (QList<quint8>() << 0 << 1 << 2 << 3) << quint8(0) << int(0) << false;

}

void TestLooper::multiBufferTest()
{

    audio::Looper looper;
    looper.setLayers(1, true);

    looper.toggleRecording();

    const uint cycleLenghtInSamples = 6;

    looper.startNewCycle(cycleLenghtInSamples);
    Q_ASSERT(looper.isRecording());

    looper.setLayerPan(0, -1); // 100% left to not apply pan law in expected values
    looper.addBuffer(createBuffer("1,2,3"));
    auto outBuffer = SamplesBuffer(1, 3);
    looper.mixToBuffer(outBuffer);

    looper.addBuffer(createBuffer("4,5,6"));
    outBuffer = SamplesBuffer(1, 3);
    looper.mixToBuffer(outBuffer);

    SamplesBuffer out(1, 3);
    looper.startNewCycle(cycleLenghtInSamples);

    Q_ASSERT(looper.isPlaying());

    looper.mixToBuffer(out);
    checkExpectedValues("1,2,3", out);
    out.zero();
    looper.mixToBuffer(out);
    checkExpectedValues("4,5,6", out);

    out.zero();

    looper.startNewCycle(cycleLenghtInSamples);
    looper.mixToBuffer(out);
    checkExpectedValues("1, 2, 3", out);
    out.zero();
    looper.mixToBuffer(out);
    checkExpectedValues("4, 5, 6", out);

    // Master mute preserves dry input and advances playback. Solo must leave
    // the rendered buffer (also used by the room send) unchanged.
    looper.startNewCycle(cycleLenghtInSamples);
    looper.setMasterMuted(true);
    looper.setMasterSoloed(true);
    auto live = createBuffer("7, 8, 9");
    QVERIFY(!looper.mixToBuffer(live));
    checkExpectedValues("7, 8, 9", live);
    looper.setMasterMuted(false);
    out.zero();
    looper.mixToBuffer(out);
    checkExpectedValues("4, 5, 6", out);
}

SamplesBuffer TestLooper::createBuffer(QString comaSeparatedValues)
{
    QStringList values;
    if(!comaSeparatedValues.isEmpty())
        values.append(comaSeparatedValues.split(","));
    SamplesBuffer buffer(1, values.size());
    for (int i = 0; i < values.size(); ++i) {
        buffer.set(0, i, values.at(i).toFloat());
    }
    return buffer;
}

void TestLooper::checkExpectedValues(QString comaSeparatedExpectedValues, const SamplesBuffer &buffer)
{
    QStringList expectedValues;
    if(!comaSeparatedExpectedValues.isEmpty())
        expectedValues.append(comaSeparatedExpectedValues.split(","));

    //QCOMPARE(buffer.getFrameLenght(), expectedValues.size());
    for (int i = 0; i < expectedValues.size(); ++i) {
        QCOMPARE(buffer.get(0, i), expectedValues.at(i).toFloat());
    }
}

void TestLooper::retainedLoopRateChange()
{
    Looper loop(Looper::AllLayers, 1);
    uint rate = 44100;
    loop.startNewCycle(rate * 8);
    SamplesBuffer take(2, rate * 8);
    take.zero();
    for (uint i = rate * 7; i < rate * 8; ++i) {
        take.set(0, i, 0.5f);
        take.set(1, i, -0.5f);
    }
    loop.setLayerSamples(0, take, true);
    loop.setLayerLockedState(0, true);
    for (uint next : {48000u, 96000u, 44100u}) {
        loop.convertSampleRate(rate, next, next == 96000 ? 0 : next * 8);
        QCOMPARE(loop.getIntervalLenght(), next * 8);
        loop.startNewCycle(next * 8);
        auto samples = loop.getLayersSamples().first();
        QCOMPARE(samples.getFrameLenght(), next * 8);
        QCOMPARE(samples.getSamplesArray(0)[next * 7 - 100], 0.f);
        QCOMPARE(samples.getSamplesArray(0)[next * 7 + 100], 0.5f);
        QCOMPARE(samples.getSamplesArray(1)[next * 8 - 1], -0.5f);
        rate = next;
    }
}


void TestLooper::hostBpiChange()
{
    Looper loop(Looper::Sequence, 3);
    loop.prepareHostCycle(16);
    SamplesBuffer take(2, 16);
    for (uint i = 0; i < 16; ++i) {
        take.set(0, i, float(i + 1));
        take.set(1, i, -float(i + 1));
    }
    for (int layer = 0; layer < 3; ++layer)
        loop.setLayerSamples(layer, take, false);
    loop.play();
    for (uint frames : {8u, 16u, 32u}) {
        const int previous = loop.getCurrentLayerIndex();
        loop.prepareHostCycle(frames);
        QVERIFY(loop.isPlaying());
        QCOMPARE(int(loop.getCurrentLayerIndex()), (previous + 1) % 3);
        QCOMPARE(loop.getIntervalLenght(), frames);
        auto audio = loop.getLayersSamples().first();
        QCOMPARE(audio.getFrameLenght(), qMax(16u, frames));
        for (uint i = 0; i < frames; ++i)
            QCOMPARE(audio.getSamplesArray(0)[i], float(i % 16 + 1));
    }
}

void TestLooper::tempoStretch()
{
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    Looper loop(Looper::AllLayers, 2);
    const int rate = 44100;
    SamplesBuffer take(2, rate);
    for (int i = 0; i < rate; ++i) {
        const float x = 0.5f * std::sin(6.283185307179586 * 440 * i / rate);
        take.set(0, i, x);
        take.set(1, i, -x);
    }
    loop.startNewCycle(rate);
    loop.setLayerSamples(1, take, true);
    loop.setLayerLockedState(1, true);
    loop.play();
    int previous = 120;
    for (int bpm : {101, 140, 120}) {
        const uint before = loop.getIntervalLenght();
        const uint frames = rate * 120 / bpm;
        loop.prepareHostCycle(frames);
        loop.changeTempo(previous, bpm, rate, before);
        QTRY_VERIFY(!loop.isStretching());
        QVERIFY(loop.isPlaying());
        QVERIFY(loop.layerIsLocked(1) && loop.layerIsPostPan(1));
        QCOMPARE(loop.stretchOrigin(1), bpm == 120 ? 0 : 120);
        QCOMPARE(loop.stretchOrigin(0), 0);
        auto rendered = loop.getLayersSamples().first();
        QCOMPARE(rendered.getFrameLenght(), frames);
        int crossings = 0;
        for (uint i = 0; i < frames; ++i) {
            const float left = rendered.get(0, i);
            QVERIFY(left == -rendered.get(1, i));
            if (i && left > 0 && rendered.get(0, i - 1) <= 0) ++crossings;
            if (bpm == 120) QVERIFY(left == take.get(0, i));
        }
        QVERIFY(qAbs(double(crossings) * rate / frames - 440) < 4);
        previous = bpm;
    }
    QCOMPARE(loop.stretchOrigin(), 0);
    loop.prepareHostCycle(52920);
    loop.changeTempo(120, 100, rate, rate);
    QTRY_VERIFY(!loop.isStretching());
    LoopSaver saver(folder.path(), &loop);
    QVERIFY(QDir(folder.path()).mkdir("blocked.json"));
    QVERIFY(!saver.save("blocked", 100, 2, false, 0.5f, rate, 16));
    QCOMPARE(loop.stretchOrigin(), 120);
    QVERIFY(loop.canSave());
    QVERIFY(saver.save("copy", 100, 2, false, 0.5f, rate, 16));
    QVERIFY(QFileInfo::exists(folder.filePath("copy/layer_1.wav")));
    QCOMPARE(loop.stretchOrigin(), 0);
    QVERIFY(!loop.canSave());
}

void TestLooper::tempoSaveAndReload()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Looper loop(Looper::AllLayers, 1);
    loop.enableHostGuard();
    loop.startNewCycle(44100);
    SamplesBuffer take(2, 44100);
    take.zero();
    loop.setLayerSamples(0, take);
    LoopSaver saver(dir.path(), &loop);
    for (bool ogg : {false, true}) {
        loop.prepareHostCycle(52920);
        loop.changeTempo(120, 100, 44100, 44100);
        QTRY_VERIFY(!loop.isStretching());
        QVERIFY(loop.isStopped());
        QCOMPARE(loop.stretchOrigin(), 120);
        loop.setLayerFades(0, Looper::FadeOut);
        QVERIFY(saver.save("test", 100, 2, ogg, 0.5f, 44100, 16));
        QCOMPARE(loop.stretchOrigin(), 0);
        loop.prepareHostCycle(44100);
        loop.changeTempo(100, 120, 44100, 52920);
        QTRY_VERIFY(!loop.isStretching());
        QCOMPARE(loop.stretchOrigin(), 100);
        const auto infos = LoopLoader::loadLoopsInfo(dir.path(), 100);
        QCOMPARE(infos.size(), 1);
        loop.prepareHostCycle(52920);
        loop.setLayerFades(0, 0);
        LoopLoader(dir.path()).load(infos.first(), &loop, 44100, 52920);
        QCOMPARE(loop.layerFades(0), int(Looper::FadeOut));
        QCOMPARE(loop.stretchOrigin(), 0);
        QVERIFY(loop.layerIsValid(0));
        loop.prepareHostCycle(44100);
        loop.setLayerSamples(0, take);
    }
}

void TestLooper::tempoSuperseded()
{
    Looper loop(Looper::AllLayers, 1);
    loop.enableHostGuard();
    loop.prepareHostCycle(44100);
    SamplesBuffer take(2, 44100);
    take.zero();
    take.set(0, 2000, 0.75f);
    loop.setLayerSamples(0, take);
    loop.play();
    loop.prepareHostCycle(52920);
    loop.changeTempo(120, 100, 44100, 44100);
    loop.prepareHostCycle(44100);
    loop.changeTempo(100, 120, 44100, 52920);
    QTRY_VERIFY(!loop.isStretching());
    QCOMPARE(loop.stretchBpm(), 120);
    QCOMPARE(loop.stretchOrigin(), 0);
    QVERIFY(loop.isPlaying());
    QCOMPARE(loop.getLayersSamples().first().get(0, 2000), 0.75f);

    // A disconnect while the next job is pending must prevent auto-resume.
    loop.prepareHostCycle(52920);
    loop.changeTempo(120, 100, 44100, 44100);
    loop.stop();
    QTRY_VERIFY(loop.findChildren<QFutureWatcherBase *>().isEmpty());
    QVERIFY(loop.isStopped());
    QCOMPARE(loop.stretchBpm(), 120);
}

void TestLooper::restoreTempoAndBpi()
{
    Looper loop(Looper::AllLayers, 1);
    loop.prepareHostCycle(44100);
    SamplesBuffer take(2, 44100);
    take.zero();
    take.set(1, 44099, 0.75f);
    loop.setLayerSamples(0, take);
    loop.prepareHostCycle(52920);
    loop.changeTempo(120, 100, 44100, 44100);
    QTRY_VERIFY(!loop.isStretching());
    loop.prepareHostCycle(26460);
    QCOMPARE(loop.stretchOrigin(), 120);
    loop.prepareHostCycle(22050);
    loop.changeTempo(100, 120, 44100, 26460);
    QTRY_VERIFY(!loop.isStretching());
    loop.prepareHostCycle(44100);
    QCOMPARE(loop.stretchOrigin(), 0);
    QCOMPARE(loop.getLayersSamples().first().get(1, 44099), 0.75f);
}

void TestLooper::armWithPendingLayerMute()
{
    Looper loop(Looper::AllLayers, 1);
    loop.startNewCycle(4);
    loop.setLayerSamples(0, createBuffer("1,2,3,4"));
    loop.setLayerPan(0, -1);
    loop.play();
    loop.setLayerLockedState(0, true);
    loop.nextMuteState(0);
    loop.setLayers(2);

    SamplesBuffer out(2, 2);
    out.zero();
    loop.mixToBuffer(out);
    checkExpectedValues("1,2", out);
    loop.toggleRecording();
    QVERIFY(loop.isWaitingToRecord());
    QCOMPARE(int(loop.getCurrentLayerIndex()), 1);
    loop.addBuffer(createBuffer("0,0"));
    out.zero();
    loop.mixToBuffer(out);
    checkExpectedValues("3,4", out);

    loop.startNewCycle(4);
    QVERIFY(loop.isRecording());
    loop.addBuffer(createBuffer("0,0"));
    out.zero();
    loop.mixToBuffer(out);
    checkExpectedValues("0,0", out);
    checkExpectedValues("1,2,3,4", loop.getLayersSamples().first());

    // A real stop must still settle the queued unmute without a window.
    loop.toggleRecording();
    loop.nextMuteState(0);
    loop.stop();
    loop.play();
    out.zero();
    loop.mixToBuffer(out);
    checkExpectedValues("3,4", out);
}

void TestLooper::mutedInputCapture()
{
    for (bool post : {false, true}) {
        for (bool overdub : {false, true}) {
            Looper loop(Looper::AllLayers, 2);
            loop.setOption(Looper::Overdub, overdub);
            loop.startNewCycle(4);
            loop.setLayerSamples(0, createBuffer("1,2,3,4"));
            loop.setLayerLockedState(0, true);
            if (overdub) loop.setLayerSamples(1, createBuffer("5,5,5,5"), post);
            loop.setLayerPan(0, -1);
            loop.setLayerPan(1, -1);
            loop.play();
            loop.toggleRecording();
            QVERIFY(loop.isWaitingToRecord());

            // The live path is gated after capture. Only old layers should
            // reach either the monitor or the send during count-in and take.
            const auto input = createBuffer("10,20");
            SamplesBuffer out(2, 2);
            for (int pass = 0; pass < 2; ++pass) {
                for (int offset : {0, 2}) {
                    out.zero();
                    loop.addBuffer(input, 2, post, true);
                    QVERIFY(loop.mixToBuffer(out));
                    for (int i = 0; i < 2; ++i) {
                        QCOMPARE(out.get(0, i), float(offset + i + 1 + (overdub ? 5 : 0)));
                        QCOMPARE(out.get(1, i), 0.f);
                    }
                }
                if (!pass) loop.startNewCycle(4);
            }
            QVERIFY(loop.isRecording());
            QCOMPARE(loop.layerIsPostPan(1), post);
            checkExpectedValues(overdub ? "15,25,15,25" : "10,20,10,20",
                                loop.getLayersSamples().at(1));
            loop.toggleRecording();
            loop.startNewCycle(4);
            loop.addBuffer(input, 2, post, true);
            out.zero();
            loop.mixToBuffer(out);
            checkExpectedValues(overdub ? "16,27" : "11,22", out);
        }
    }
}

void TestLooper::boundaryFades()
{
    for (uint rate : {44100u, 48000u, 96000u}) {
        Looper loop(Looper::AllLayers, 2);
        loop.startNewCycle(512);
        loop.setFadeRate(rate);
        SamplesBuffer take(2, 512);
        for (int i = 0; i < 512; ++i) {
            take.set(0, i, 0.5f);
            take.set(1, i, -0.25f);
        }
        loop.setLayerSamples(0, take);
        loop.play();
        QCOMPARE(loop.layerFades(0), 0);
        const int ramp = qRound(rate * 0.002);
        for (int flags : {1, 2, 3, 0}) {
            loop.setLayerFades(0, flags);
            QCOMPARE(loop.layerFades(1), 0);
            loop.setHostPosition(0);
            for (int offset = 0; offset < 512; offset += 32) {
                SamplesBuffer out(2, 32);
                out.zero();
                loop.mixToBuffer(out);
                for (int i = 0; i < 32; ++i) {
                    const int pos = offset + i;
                    float gain = 1.f;
                    if (flags & Looper::FadeIn) gain = qMin(gain, float(pos) / ramp);
                    if (flags & Looper::FadeOut) gain = qMin(gain, float(511 - pos) / ramp);
                    QVERIFY(qAbs(out.get(0, i) - 0.5f * gain) < 1e-6f);
                    QVERIFY(qAbs(out.get(1, i) + 0.25f * gain) < 1e-6f);
                }
            }
        }
        loop.setLayerFades(0, Looper::FadeIn);
        loop.clearLayer(0);
        QCOMPARE(loop.layerFades(0), 0);
    }
}

void TestLooper::legacyBoundaryFades()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    for (const QByteArray &layers : {QByteArray("1"), QByteArray("[{}]")}) {
        QFile file(dir.filePath("legacy.json"));
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(QByteArray("{\"bpm\":120,\"bpi\":16,\"layers\":") + layers + "}");
        file.close();
        const auto loops = LoopLoader::loadLoopsInfo(dir.path(), 120);
        QCOMPARE(loops.size(), 1);
        const auto tracks = loops.first().getLayersInfo();
        QCOMPARE(tracks.size(), 1);
        QCOMPARE(tracks.first().fades, 0);
    }
}
