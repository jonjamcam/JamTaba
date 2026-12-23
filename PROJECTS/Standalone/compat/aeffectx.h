// Minimal x64 host ABI for the legacy DLLs supported by JamTaba.
// No Steinberg SDK source is required. Only used by the Windows CI build.
#pragma once
#include <cstdint>
#include <cstddef>
#define VSTCALLBACK __cdecl
using VstIntPtr = std::intptr_t;
using VstInt32 = std::int32_t;
struct AEffect;
using audioMasterCallback = VstIntPtr (VSTCALLBACK *)(AEffect*, VstInt32, VstInt32, VstIntPtr, void*, float);
struct AEffect {
    VstInt32 magic;
    audioMasterCallback dispatcher;
    void *legacyProcess, *setParameter, *getParameter;
    VstInt32 numPrograms, numParams, numInputs, numOutputs, flags;
    VstIntPtr resvd1, resvd2;
    VstInt32 initialDelay, realQualities, offQualities;
    float ioRatio;
    void *object, *user;
    VstInt32 uniqueID, version;
    void (VSTCALLBACK *processReplacing)(AEffect*, float**, float**, VstInt32);
    void *doubleProcess;
    char padding[56];
};
struct ERect { short top, left, bottom, right; };
struct VstEvent { VstInt32 type, byteSize, deltaFrames, flags; char data[16]; };
struct VstEvents { VstInt32 numEvents; VstIntPtr reserved; VstEvent *events[2]; };
struct VstMidiEvent {
    VstInt32 type, byteSize, deltaFrames, flags, noteLength, noteOffset;
    char midiData[4], detune, noteOffVelocity, reserved1, reserved2;
};
struct VstTimeInfo {
    double samplePos, sampleRate, nanoSeconds, ppqPos, tempo, barStartPos, cycleStartPos, cycleEndPos;
    VstInt32 timeSigNumerator, timeSigDenominator, smpteOffset, smpteFrameRate, samplesToNextClock, flags;
};
static_assert(sizeof(AEffect)==192 && offsetof(AEffect,processReplacing)==120, "x64 effect ABI");
static_assert(sizeof(VstMidiEvent)==32 && offsetof(VstEvents,events)==16 && sizeof(VstTimeInfo)==88, "x64 event ABI");
enum {
    kEffectMagic=0x56737450, kVstMidiType=1, kVstMidiEventIsRealtime=1,
    kVstTransportChanged=1, kVstTransportPlaying=2, kVstNanosValid=256,
    kVstPpqPosValid=512, kVstTempoValid=1024, kVstBarsValid=2048,
    kVstTimeSigValid=8192, kVstClockValid=32768,
    effFlagsHasEditor=1, effFlagsCanReplacing=16, effFlagsProgramChunks=32, effFlagsIsSynth=256,
    effOpen=0, effClose=1, effSetSampleRate=10, effSetBlockSize=11, effMainsChanged=12,
    effEditGetRect=13, effEditOpen=14, effEditClose=15, effEditIdle=19,
    effGetChunk=23, effSetChunk=24, effProcessEvents=25, effSetBypass=44,
    effGetEffectName=45, effGetVendorString=47, effCanDo=51, effGetVstVersion=58,
    effStartProcess=71, effStopProcess=72,
    audioMasterVersion=1, audioMasterIdle=3, audioMasterWantMidi=6, audioMasterGetTime=7,
    audioMasterProcessEvents=8, audioMasterSizeWindow=15, audioMasterGetSampleRate=16,
    audioMasterGetBlockSize=17, audioMasterGetCurrentProcessLevel=23, audioMasterGetVendorString=32,
    audioMasterGetProductString=33, audioMasterGetVendorVersion=34, audioMasterCanDo=37,
    audioMasterUpdateDisplay=42
};
