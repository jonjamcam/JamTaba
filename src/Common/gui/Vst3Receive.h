#pragma once
#include "Vst3Transmit.h"
#include "Vst3Voice.h"
#include "audio/core/PanGains.h"
#include "audio/vorbis/Vorbis.h"
#include <QThreadPool>
#include <QRunnable>
#include <QFile>
#include <QStringList>
#include <QByteArray>
#include <vorbis/vorbisfile.h>
#include <atomic>
#include <QHash>
#include <QString>
#include <array>
#include <mutex>
#include <vector>
#include <cmath>
#include <cstring>
#include <chrono>

namespace vst3room {
// One timeline per plugin session. The worker alone decodes and resamples.
// Only mix() runs on the host audio thread.
class Receive {
public:
    struct MeterBlock {
        float peakL=0, peakR=0, energyL=0, energyR=0;
        void add(float l, float r) {
            peakL=qMax(peakL,std::abs(l));
            peakR=qMax(peakR,std::abs(r));
            energyL+=l*l;
            energyR+=r*r;
        }
    };
    struct Meter {
        std::atomic<float> peakL{0}, peakR{0}, rmsL{0}, rmsR{0};
        // Keep each channel's loudest block until the UI drains it.
        void publish(const MeterBlock& block, int count) {
            if(count<=0) return;
            hold(peakL,block.peakL);
            hold(peakR,block.peakR);
            hold(rmsL,std::sqrt(block.energyL/count));
            hold(rmsR,std::sqrt(block.energyR/count));
        }
        static void hold(std::atomic<float>& value, float sample) {
            if(sample>value.load(std::memory_order_relaxed))
                value.store(sample,std::memory_order_relaxed);
        }
        struct Reading { float peakL, peakR, rmsL, rmsR; };
        Reading take() {
            return {peakL.exchange(0),peakR.exchange(0),rmsL.exchange(0),rmsR.exchange(0)};
        }
    };
    struct Strip {
        std::atomic<int> trimDb{0}, gain{100}, pan{0};
        Meter meter;
        std::atomic<int> encodedChannels{0};
        std::atomic<bool> receiving{true}, lowCut{false};
        // Filter history belongs exclusively to the audio thread.
        unsigned filterVersion=0;
        float dcL=0,dcR=0;
        qint64 lastSample=-1;
        std::atomic<bool> mute{false}, solo{false};
        std::atomic<unsigned> version{0};
    };
    Strip strips[64];
    std::atomic<int> clickPan{0};
    Meter clickMeter, roomMeter;
    std::atomic<unsigned> outputMask{1};
    std::atomic<int> clickPair{0}, roomPair{0};
    std::atomic<bool> clickSolo{false}, clickMuted{false};
    std::atomic<int> firstLevel{100},midiOffset{0};
    struct Frame { float l=0, r=0; };
    std::array<std::vector<Frame>,3> kit;
    static size_t readKit(void* dest,size_t bytes,size_t count,void* source){
        if(!bytes || !count) return 0;
        const auto n=static_cast<QFile*>(source)->read(static_cast<char*>(dest),qint64(bytes*count));
        return n>0?size_t(n)/bytes:0;
    }
    // Decode bundled sounds on the editor thread. Only the swap holds the mixer lock.
    bool setKit(const QString& name){
        std::array<std::vector<Frame>,3> result;
        if(!name.isEmpty()){
            const QStringList suffixes={"1st","accent","off"};
            for(int part=0;part<3;++part){
                QFile source(":/metronome/"+name+"_"+suffixes.at(part)+".ogg");
                if(!source.open(QIODevice::ReadOnly)) return false;
                OggVorbis_File file{};
                ov_callbacks callbacks={readKit,nullptr,nullptr,nullptr};
                if(ov_open_callbacks(&source,&file,nullptr,0,callbacks)<0) return false;
                struct Cleanup { OggVorbis_File* f; ~Cleanup(){ov_clear(f);} } cleanup{&file};
                auto* info=ov_info(&file,-1);
                if(!info || info->rate<=0 || info->channels<1 || rate<=0) return false;
                const double step=double(info->rate)/rate;
                std::vector<Frame> samples;
                const int rightChannel=info->channels>1?1:0;
                int section=0;
                while(samples.size()<192000){
                    float** pcm=nullptr;
                    const long n=ov_read_float(&file,&pcm,1024,&section);
                    if(n<0 || section!=0) return false;
                    if(!n) break;
                    for(int j=0;j<n;++j) samples.push_back({pcm[0][j],pcm[rightChannel][j]});
                }
                if(samples.empty()) return false;
                auto& out=result[part];
                for(double at=0;at<samples.size() && out.size()<size_t(rate);at+=step){
                    const size_t n=size_t(at);
                    const auto& a=samples[n];
                    const auto& b=samples[qMin(n+1,samples.size()-1)];
                    const float f=float(at-n);
                    out.push_back({a.l+(b.l-a.l)*f,a.r+(b.r-a.r)*f});
                }
            }
        }
        std::lock_guard<std::mutex> guard(gate);
        kit.swap(result);
        return true;
    }
    std::atomic<int> clickVolume{100};
    std::atomic<bool> click{false};
    std::atomic<int> accentEvery{-1};
    std::atomic<double> hostTempo{0};
    std::atomic<bool> hostMusic{false},hostPlaying{false};
    double hostPpq=0;
    bool offline=false;
    enum Follow { Unlinked, Waiting, Locked, Mismatch, NoPosition, Stopped };
    std::atomic<int> follow{Unlinked},roomTempo{0};
    std::atomic<qint64> delay{0};
    // Single producer (host audio callback), single consumer (MIDI worker).
    struct Pulse { qint64 us; bool first; unsigned generation; int bpm; };
    std::array<Pulse,256> pulsesOut{};
    std::atomic<unsigned> written{0},readIndex{0},outputGeneration{1},overflow{0},expected{0};
    std::atomic<bool> sendPulses{false};
    static qint64 micros(){
        return std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }
    qint64 nextDue=0,lastClockSample=-1;
    unsigned lastGeneration=0;
    void queuePulse(qint64 sample,qint64 target,bool first,int bpm){
        const unsigned generation=outputGeneration.load();
        // Smooth callback jitter using elapsed samples. Reset after a real gap.
        if(lastGeneration==generation && lastClockSample>=0){
            const auto predicted=nextDue+qRound64((sample-lastClockSample)*1000000./rate);
            if(std::abs(target-predicted)<12000) target=predicted+(target-predicted)/32;
        }
        nextDue=target;lastGeneration=generation;lastClockSample=sample;
        ++expected;
        const unsigned head=written.load();
        if(head-readIndex.load()>=pulsesOut.size()){++overflow;return;}
        pulsesOut[head%pulsesOut.size()]={target,first,generation,bpm};
        written.store(head+1);
    }
    std::atomic<int> beats{16};
private:
    QHash<QString,int> ids;
    struct Clip {
        std::vector<Frame> pcm;
        qint64 start=0;
        int id=0;
        unsigned version=0;
        int channels=0;
    };
    std::array<Clip,192> clips;
    size_t allocated=0;
    // One decoder worker publishes complete intervals in receive order.
    // Never enter a new clip in its middle or mix two intervals on one strip.
    void publish(Clip& clip, unsigned gen, bool voice=false) {
        std::lock_guard<std::mutex> lock(gate);
        if(epoch.load()!=gen || anchor<0 || strips[clip.id].version.load()!=clip.version)return;
        const auto now=clock.load()-delay.load();
        if(voice){
            // Small jitter buffer independent of the musical interval.
            clip.start=now+rate/16;
            qint64 tail=now;
            for(const auto& prior:clips)
                if(prior.id==clip.id && prior.version==clip.version && !prior.pcm.empty())
                    tail=qMax(tail,prior.start+qint64(prior.pcm.size()));
            if(tail>now+rate/2)return;
            if(tail>now)clip.start=tail;
        }else{
            auto k=intervalAt(qMax(now,clip.start));
            if(boundary(k)<qMax(now,clip.start))++k;
            for(const auto& prior:clips){
                if(prior.id!=clip.id || prior.version!=clip.version || prior.pcm.empty())continue;
                if(prior.start>=boundary(k))k=intervalAt(prior.start)+1;
            }
            clip.start=boundary(k);
            const auto span=boundary(k+1)-clip.start;
            if(span<=0)return;
            if(qint64(clip.pcm.size())>span)clip.pcm.resize(size_t(span));
        }
        strips[clip.id].encodedChannels=clip.channels;
        for(auto& old:clips) {
            if(!old.pcm.empty() && old.start+qint64(old.pcm.size())>now &&
               strips[old.id].version.load()==old.version) continue;
            if(allocated-old.pcm.size()+clip.pcm.size()>24000000) continue;
            allocated=allocated-old.pcm.size()+clip.pcm.size();
            std::swap(old,clip);
            return;
        }
    }
    std::mutex gate;
    std::atomic<qint64> clock{0};
    std::atomic<unsigned> epoch{0};
    std::atomic<int> queued{0};
    QThreadPool pool,voicePool;
    std::atomic<int> voiceJobs{0};
    std::atomic<bool> provisional{false};
    qint64 anchor = -1, length = 0;
    double exactLength=0;
    // Keep the outgoing and incoming grids together for offsets across beat one.
    qint64 split=-1, edge=0;
    int oldBpi=16,oldBpm=0,newBpi=16,newBpm=0;
    double newLength=0;
    int gridBeats(qint64 k) const {return split<0?beats.load():(k<split?oldBpi:newBpi);}
    int gridTempo(qint64 k) const {return split<0?roomTempo.load():(k<split?oldBpm:newBpm);}
    // Round absolute boundaries instead of accumulating a rounded interval.
    qint64 boundary(qint64 index) const {
        if(split>=0 && index>=split) return edge+qRound64((index-split)*newLength);
        return anchor+rate/2+qRound64(index*exactLength);
    }
    qint64 intervalAt(qint64 sample) const {
        if(split>=0 && sample>=edge) return split+qint64(std::floor((sample-edge+.5)/newLength));
        return qint64(std::floor((sample-anchor-rate/2+.5)/exactLength));
    }
    struct Task final : QRunnable {
        Receive& bus;
        unsigned generation;
        QByteArray data;
        int offset=0;
        qint64 when, frames;
        int id;
        unsigned version;
        Task(Receive& b, QByteArray d, qint64 w, qint64 n,int player,unsigned v)
            :bus(b),generation(b.epoch.load()),data(d),when(w),frames(n),id(player),version(v){}
        ~Task() override { --bus.queued; }
        static size_t readData(void* dst,size_t size,size_t count,void* source) {
            auto& t=*static_cast<Task*>(source);
            if (!size) return 0;
            const auto items=qMin(count,size_t(t.data.size()-t.offset)/size);
            std::memcpy(dst,t.data.constData()+t.offset,items*size);
            t.offset+=int(items*size);
            return items;
        }
        void run() override {
            if (generation!=bus.epoch.load()) return;
            OggVorbis_File file{};
            ov_callbacks callbacks={readData,nullptr,nullptr,nullptr};
            if (ov_open_callbacks(this,&file,nullptr,0,callbacks)<0) return;
            struct Close { OggVorbis_File* f; ~Close(){ov_clear(f);} } close{&file};
            const auto* info=ov_info(&file,-1);
            if (!info || info->channels<1 || info->channels>2 || info->rate<8000 || info->rate>192000) return;
            const int channels=info->channels;
            const double ratio=double(info->rate)/bus.rate;
            std::vector<Frame> pcm;
            int section=0;
            while (generation==bus.epoch.load() && pcm.size()<frames*ratio+2) {
                float** samples=nullptr;
                const long n=ov_read_float(&file,&samples,2048,&section);
                if (n<0 || section!=0) return;
                if (!n) break;
                for(int i=0;i<n;++i) pcm.push_back({samples[0][i],samples[channels-1][i]});
            }
            if (pcm.empty()) return;
            Clip result;
            result.id=id; result.version=version; result.start=when; result.channels=channels;
            // Match fractional boundaries at the host rate. Correct only small
            // codec/resampler shortfalls, never stretch a truncated recording.
            const auto available=qRound64(pcm.size()/ratio);
            const bool nearEnough=available<frames && frames-available<=qMin<qint64>(frames/100,bus.rate/100);
            const auto total=nearEnough?frames:qMin(frames,available);
            if(total<=0)return;
            const double step=nearEnough?double(pcm.size())/total:ratio;
            result.pcm.resize(size_t(total));
            for(qint64 j=0;j<total;++j) {
                const double at=j*step;
                const size_t i=qMin(size_t(at),pcm.size()-1);
                const auto a=pcm[i], b=pcm[qMin(i+1,pcm.size()-1)];
                const float f=float(at-i);
                result.pcm[size_t(j)]={a.l+(b.l-a.l)*f,a.r+(b.r-a.r)*f};
            }
            bus.publish(result,generation);
        }
    };
public:
    // 64 beats at 40 BPM take 96 seconds. Keep the same limit for
    // the initial clock, votes, receive scheduling and outgoing audio.
    static constexpr int maxIntervalMs=120000;
    int rate=48000;
    struct Local {
        std::atomic<int> source{0},volume{100},pan{0};
        std::atomic<bool> mute{false},solo{false};
        Transmit encoder;
    };
    Local local[2];
    std::atomic<unsigned> sending{0};
    void stopLocal(){
        sending=0;
        for(auto& channel:local)channel.encoder.stop();
    }
    void capture(const float* l,const float* r,int n,int i) {
        const unsigned mask=sending.load();
        if(!mask)return;
        const auto now=clock.load();
        if(mask&(1u<<i)){
            auto& ch=local[i];
            // The bridge applies input mute before adding independent loop playback.
            const float level=ch.volume.load()*.01f;
            const float pan=ch.pan.load()*.01f;
            ch.encoder.capture(l,r,n,now,0,level*qMin(1.f,1.f-pan),level*qMin(1.f,1.f+pan));
        }
    }
    bool arm(double ms,float quality,unsigned mask,unsigned voices=0) {
        stopLocal();
        if(!mask || ms<100 || ms>maxIntervalMs)return false;
        if(split<0){
            if(provisional && length==qRound64(ms*rate/1000.)){
                std::lock_guard<std::mutex> lock(gate);
                provisional=false;
            }else if(schedule(ms)<0)return false;
        }
        for(int i=0;i<2;++i)if(mask&(1u<<i)){
            if(!startInput(i,quality,(voices&(1u<<i))!=0)){
                stopLocal();
                return false;
            }
        }
        sending=mask;
        return true;
    }
    bool startInput(int i,float quality,bool voice){
        if(anchor<0 || !length)return false;
        const auto d=delay.load();
        const bool changed=split>=0 && clock.load()-d>=edge;
        const auto origin=(changed?edge:boundary(0))+d;
        auto& tx=local[i].encoder;
        if(!tx.begin(rate,voice?vorbis::EncoderQualityLow:quality,origin,
                     changed?newLength:exactLength,voice))return false;
        if(split>=0 && !changed)tx.plan(edge+d,newLength);
        return true;
    }
    std::atomic<int> volume{100};
    std::atomic<bool> muted{false};
    int progress() const {
        const auto now=clock.load()-delay.load();
        if (anchor<0 || now<boundary(0)) return -1;
        return int(1000*(now-boundary(intervalAt(now)))/exactLength);
    }
    // Non-blocking snapshot of the same sample grid used by the room click.
    struct LoopGrid {
        qint64 now=0, first=0, last=0;
        int bpm=0, bpi=0;
        unsigned generation=0;
    };
    bool loopGrid(LoopGrid& grid, int offset=0) {
        std::unique_lock<std::mutex> guard(gate,std::try_to_lock);
        if(!guard || anchor<0 || length<=0 || follow.load()==Waiting)return false;
        grid.now=clock.load()-delay.load()+offset;
        if(grid.now<boundary(0) && follow.load()!=Locked)return false;
        const auto k=intervalAt(grid.now);
        grid.first=boundary(k); grid.last=boundary(k+1);
        grid.bpm=gridTempo(k); grid.bpi=gridBeats(k);
        grid.generation=epoch.load();
        return grid.bpm>0 && grid.bpi>0 && grid.last>grid.now && grid.first<=grid.now;
    }
    unsigned generation() const { return epoch.load(); }
    Receive(){pool.setMaxThreadCount(1);voicePool.setMaxThreadCount(1);}
    ~Receive(){++epoch;pool.clear();pool.waitForDone();voicePool.waitForDone();}
    int lookup(const QString& key) const { return ids.value(key,-1); }
    int player(const QString& key) {
        if(ids.contains(key)) return ids.value(key);
        for(int i=0;i<64;++i) if(!ids.values().contains(i)) {
            ids.insert(key,i);
            return i;
        }
        return -1;
    }
    void forget(const QString& key) {
        if(!ids.contains(key)) return;
        auto& t=strips[ids.take(key)];
        ++t.version;
        t.receiving=true; t.lowCut=false; t.solo=false; t.mute=false; t.trimDb=0; t.gain=100; t.pan=0; t.meter.take(); t.encodedChannels=0;
    }
    void reset(bool clearPlayers=true) {
        stopLocal();
        ++epoch; pool.clear();
        if(clearPlayers) for(const auto& key:ids.keys()) forget(key);
        std::array<Clip,192> old;
        std::lock_guard<std::mutex> lock(gate);
        ++outputGeneration;
        delay=0;
        if(clearPlayers){
            follow=Unlinked;roomTempo=0;
            for(auto& channel:local){channel.solo=false;channel.mute=false;}
        }
        else if(follow.load()==Locked || follow.load()==Waiting) follow=Mismatch;
        provisional=false; anchor=-1; roomMeter.take(); clickMeter.take(); allocated=0; split=-1;
        clips.swap(old);
    }
    int beat() const {
        const auto now=clock.load()-delay.load();
        if(follow.load()==Waiting || anchor<0 || (now<boundary(0) && follow.load()!=Locked)) return -1;
        const auto k=intervalAt(now);
        return int((now-boundary(k))*gridBeats(k)/(boundary(k+1)-boundary(k)));
    }
    void configure(int bpm,int bpi) {
        if(bpm<=0 || bpi<=0) return;
        const double ms=60000.*bpi/bpm;
        if(ms<100 || ms>maxIntervalMs || bpi>192)return;
        if(anchor>=0 && roomTempo.load()>0 && follow.load()!=Waiting){
            std::lock_guard<std::mutex> guard(gate);
            const auto now=clock.load()-delay.load();
            if(split>=0 && now>=edge){
                anchor=edge-rate/2;exactLength=newLength;length=qRound64(exactLength);
                beats=newBpi;roomTempo=newBpm;split=-1;
            }
            if(split<0){
                if(bpm==roomTempo.load() && bpi==beats.load())return;
                split=qMax<qint64>(0,intervalAt(now)+1);
                edge=anchor+rate/2+qRound64(split*exactLength);
                oldBpm=roomTempo.load();oldBpi=beats.load();
            }
            newBpm=bpm;newBpi=bpi;newLength=ms*rate/1000.;
            provisional=false;
            for(auto& ch:local)if(ch.encoder.enabled())ch.encoder.plan(edge+delay.load(),newLength);
            return;
        }
        if(anchor>=0 && std::abs(exactLength-ms*rate/1000.)>.00001)
            reset(false); // Discard queued old intervals. Re-anchor on the next server packet.
        roomTempo=bpm;
        beats=qBound(1,bpi,192);
        if(anchor<0 && ms>=100 && ms<=maxIntervalMs && rate>=8000 && rate<=192000) {
            std::lock_guard<std::mutex> lock(gate);
            exactLength=ms*rate/1000.;
            length=qRound64(exactLength);
            anchor=clock.load();
            provisional=true;
        }
    }
    qint64 schedule(double ms) {
        if (!std::isfinite(ms) || ms<100 || ms>maxIntervalMs || rate<8000 || rate>192000) return -1;
        const auto n=qRound64(ms*rate/1000.);
        const auto now=clock.load();
        // Allow two receive periods before beat one. Do not move the
        // metronome, DAW, MIDI or transmit origin.
        constexpr qint64 lead=2;
        if(split>=0){
            const auto k=intervalAt(now+rate/2);
            const auto nearest=(now+rate/2-boundary(k))*2>=boundary(k+1)-boundary(k)?k+1:k;
            return boundary(nearest+lead);
        }
        if (anchor<0 || length!=n || provisional) {
            reset(false);
            std::lock_guard<std::mutex> lock(gate);
            anchor=now; length=n; exactLength=ms*rate/1000.;
        }
        // Snap streams arriving in the same interval to one playback boundary.
        const auto index=qRound64((now-anchor)/exactLength);
        return boundary(index+lead);
    }
    void submitVoice(std::shared_ptr<VoiceStream> stream,QByteArray bytes,int id,unsigned version,unsigned gen){
        if(id<0 || id>=64 || !stream || bytes.isEmpty() || bytes.size()>65536 || voiceJobs.load()>=128)return;
        ++voiceJobs;
        voicePool.start(QRunnable::create([this,stream,bytes,id,version,gen]{
            if(gen==epoch.load() && strips[id].version.load()==version){
                Clip clip;
                clip.id=id; clip.version=version;
                clip.channels=stream->push(bytes,rate,clip.pcm);
                if(clip.channels && !clip.pcm.empty())publish(clip,gen,true);
            }
            --voiceJobs;
        }));
    }
    void submit(const QByteArray& bytes,qint64 when,int id=0) {
        if (id<0 || id>=64 || when<0 || queued.load()>=32 || !bytes.startsWith("OggS")) return;
        if(anchor<0)return;
        ++queued;
        const auto k=intervalAt(when);
        const auto frames=boundary(k+1)-boundary(k);
        if(frames>0)pool.start(new Task(*this,bytes,when,frames,id,strips[id].version.load()));
        else --queued;
    }
    void mix(float* const* outputs,int frames,int law,bool localSolo) {
        const bool emitClock=sendPulses.load() && !offline;
        const auto callbackTime=emitClock?micros():0;
        const auto start=clock.fetch_add(frames);
        std::unique_lock<std::mutex> lock(gate,std::try_to_lock);
        if(!lock || anchor<0 || !length) return;
        int state=follow.load();
        if(state==Waiting || state==Locked){
            int desired=state;
            if(std::abs(hostTempo.load()-roomTempo.load())>.01) desired=Mismatch;
            else if(!hostPlaying.load()) {
                if(state==Waiting) return;
                desired=Stopped;
            } else if(!hostMusic.load()) desired=NoPosition;
            else if(state==Waiting){
                const double hostBeat=std::fmod(hostPpq,double(qMax(1,beats.load())));
                const bool changed=split>=0 && start>=edge;
                const double cycle=changed?newLength:exactLength;
                const auto span=qRound64(cycle);
                const auto relative=start-(changed?edge:boundary(0))-qRound64(hostBeat*cycle/beats.load());
                delay=((relative%span)+span)%span;
                provisional=false;
                desired=Locked;
            }
            if(desired!=state){
                ++outputGeneration;
                follow.compare_exchange_strong(state,desired);
            }
        }
        const bool locked=follow.load()==Locked;
        if(!locked && split<0) delay=0;
        const auto playback=start-delay.load();
        const float gain=muted.load() ? 0.f : volume.load()*.005f;
        bool solo=false;
        for(auto& t:strips) if(t.receiving.load() && t.solo.load()) {solo=true;break;}
        const int clockShift=qRound(midiOffset.load()*rate/1000.);
        const float downGain=firstLevel.load()*.01f;
        const int accent=accentEvery.load();

        const bool ticking=click.load() && !clickMuted.load();
        const bool isolate=ticking && clickSolo.load();
        const auto clickBalance=audio::panGains(clickPan.load()*.01f,law);
        const float alpha=1.f-std::exp(-502.654825f/rate); // 80 Hz
        MeterBlock clickBlock, roomBlock;
        auto* clickOut=outputs + 2*clickPair.load();
        auto* roomOut=outputs + 2*roomPair.load();
        const bool shared=clickOut[0]==roomOut[0];
        const bool cue=clickOut[0]!=outputs[0];
        const float clickGain=(!cue && muted.load())?0.f:clickVolume.load()*.005f;
        for(int offset=0;offset<frames;offset+=256) {
            Frame sum[256]{};
            const int count=qMin(256,frames-offset);
            const auto pos=playback+offset;
            for(const auto& clip:clips) {
                if(clip.pcm.empty() || clip.start>=pos+count || clip.start+qint64(clip.pcm.size())<=pos) continue;
                auto& t=strips[clip.id];
                if(isolate || !t.receiving.load() || t.version.load()!=clip.version || t.mute.load() || (solo && !t.solo.load())) continue;
                const float x=t.gain.load()*.01f, g=x*x*x*std::pow(10.f,t.trimDb.load()/20.f), pan=t.pan.load()*.01f;
                const float gl=g*qMin(1.f,1.f-pan), gr=g*qMin(1.f,1.f+pan);
                const bool cut=t.lowCut.load();
                MeterBlock stripBlock;
                const int end=int(qMin<qint64>(count,clip.start+qint64(clip.pcm.size())-pos));
                for(int i=int(qMax<qint64>(0,clip.start-pos));i<end;++i) {
                    const auto& v=clip.pcm[size_t(pos+i-clip.start)];
                    float a=v.l*gl,b=v.r*gr;
                    if(!std::isfinite(a) || !std::isfinite(b)) continue;
                    if(cut) {
                        if(t.filterVersion!=clip.version || t.lastSample+1!=pos+i) {
                            t.dcL=t.dcR=0;
                            t.filterVersion=clip.version;
                        }
                        t.lastSample=pos+i;
                        t.dcL+=alpha*(a-t.dcL);
                        t.dcR+=alpha*(b-t.dcR);
                        a-=t.dcL; b-=t.dcR;
                    }
                    sum[i].l+=a;sum[i].r+=b;
                    stripBlock.add(a,b);
                }
                t.meter.publish(stripBlock,count);
            }
            auto index=intervalAt(pos);
            auto downbeat=boundary(index), next=boundary(index+1);
            if(emitClock){
                // Shift only the MIDI grid, allowing early as well as delayed pulses.
                const auto shifted=pos-clockShift;
                auto k=intervalAt(shifted);

                while(boundary(k)<shifted+count){
                    const qint64 pulses=gridBeats(k)*24;
                    const auto base=boundary(k), period=boundary(k+1)-base;
                    const auto rel=qMax<qint64>(0,shifted-base);
                    const qint64 first=rel?((rel-1)*pulses)/period+1:0;
                    if(k>=0 || locked) for(auto tick=first;tick<pulses;++tick){
                        const auto delta=base+(tick*period+pulses-1)/pulses-shifted;
                        if(delta>=count) break;
                        queuePulse(start+offset+delta,callbackTime+2500+qRound64((offset+delta)*1000000./rate),tick==0,gridTempo(k));
                    }
                    ++k;
                }
            }
            for(int i=0;i<count;++i) {
                if(pos+i>=next) {downbeat=next;next=boundary(++index+1);}
                const auto elapsed=pos+i-downbeat;
                Frame pulse{};
                if(ticking && (index>=0 || locked)) {
                    const int bpi=gridBeats(index);
                    const auto phase=elapsed*bpi;
                    const auto period=next-downbeat;
                    const float seconds=float(phase%period)/(float(rate)*bpi);
                    const bool first=phase<period;
                    const bool strong=accent<0?first:accent>0 && (phase/period)%accent==0;
                    const auto& sound=kit[strong?(first?0:1):2];
                    if(sound.empty()){
                        if(seconds<.025f) pulse.l=pulse.r=.24f*std::sin((strong?11058.f:6911.f)*seconds)*(1.f-40.f*seconds);
                    } else {
                        const auto n=size_t((phase%period)/bpi);
                        if(n<sound.size()) pulse={.5f*sound[n].l,.5f*sound[n].r};
                    }
                    if(first){pulse.l*=downGain;pulse.r*=downGain;}
                }
                const float tickL=pulse.l*clickGain*clickBalance.left;
                const float tickR=pulse.r*clickGain*clickBalance.right;
                clickBlock.add(tickL,tickR);
                const float roomL=sum[i].l*gain, roomR=sum[i].r*gain;
                roomBlock.add(roomL,roomR);
                if(!localSolo){
                    const int frame=offset+i;
                    roomOut[0][frame]+=qBound(-1.f,roomL+(shared?tickL:0.f),1.f);
                    roomOut[1][frame]+=qBound(-1.f,roomR+(shared?tickR:0.f),1.f);
                    if(!shared){
                        clickOut[0][frame]+=qBound(-1.f,tickL,1.f);
                        clickOut[1][frame]+=qBound(-1.f,tickR,1.f);
                    }
                }
            }
        }
        if(split>=0 && playback+frames>=edge){beats=newBpi;roomTempo=newBpm;}
        clickMeter.publish(clickBlock,frames);
        roomMeter.publish(roomBlock,frames);
    }
};
}
