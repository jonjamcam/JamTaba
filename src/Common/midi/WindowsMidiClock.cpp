#include <QStringList>
#include <windows.h>
#include <mmsystem.h>

namespace vst3room {
void midiPriority(bool on) {
    if(on){
        timeBeginPeriod(1);
        SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_ABOVE_NORMAL);
    } else timeEndPeriod(1);
}
QStringList clockDevices() {
    QStringList result;
    const UINT n=midiOutGetNumDevs();
    for(UINT i=0;i<n;++i) {
        MIDIOUTCAPSW caps{};
        result.append(midiOutGetDevCapsW(i,&caps,sizeof(caps))==MMSYSERR_NOERROR
            ?QString::fromWCharArray(caps.szPname):QString());
    }
    return result;
}
void* connectClock(int index,const QString& expected) {
    MIDIOUTCAPSW caps{};
    if(index<0 || midiOutGetDevCapsW(UINT(index),&caps,sizeof(caps))!=MMSYSERR_NOERROR ||
       QString::fromWCharArray(caps.szPname)!=expected) return nullptr;
    HMIDIOUT device=nullptr;
    if(midiOutOpen(&device,UINT(index),0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR) return nullptr;
    return device;
}
bool sendClock(void* handle) {
    return midiOutShortMsg(static_cast<HMIDIOUT>(handle),0xF8)==MMSYSERR_NOERROR;
}
bool sendTransport(void* handle,bool start) {
    return midiOutShortMsg(static_cast<HMIDIOUT>(handle),start?0xFA:0xFC)==MMSYSERR_NOERROR;
}
void closeClock(void* handle) {
    if(handle) midiOutClose(static_cast<HMIDIOUT>(handle));
}
}
