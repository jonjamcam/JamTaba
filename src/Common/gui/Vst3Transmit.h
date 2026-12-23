#pragma once
#include <algorithm>
#include "audio/vorbis/VorbisEncoder.h"
#include <QThread>
#include <atomic>
#include <thread>
#include <deque>
#include <mutex>
#include <memory>
#include <cmath>

namespace vst3room {
// One audio producer, one encoder. Only the GUI thread touches the NINJAM socket.
class Transmit {
public:
    struct Part { QByteArray bytes; bool first, last; };
    std::atomic<int> peak{0};
    std::atomic<bool> failed{false};
private:
    struct Block {
        unsigned token;
        qint64 time;
        int count;
        float samples[2][512];
    };
    static constexpr unsigned capacity=256;
    std::unique_ptr<Block[]> blocks{new Block[capacity]};
    std::atomic<unsigned> head{0},tail{0},active{0};
    std::atomic<float> nextQuality{0};
    unsigned serial=0;
    std::thread worker;
    std::mutex mutex;
    qint64 changeAt=-1;
    double newPeriod=0;
    std::deque<Part> pending;
    std::atomic<bool> finalizeOpen{false};
    void encode(unsigned token,int rate,qint64 origin,double period,bool voice) {
        std::unique_ptr<vorbis::Encoder> encoder;
        qint64 interval=0,expected=-1;
        bool first=true;
        while(active.load()==token && !failed.load()) {
            const unsigned cursor=tail.load();
            if(cursor==head.load()){QThread::msleep(3);continue;}
            const auto& block=blocks[cursor%capacity];
            if(block.token==token) {
                if(expected>=0 && block.time!=expected) {failed=true;break;}
                expected=block.time+block.count;
                int i=0;
                while(i<block.count && active.load()==token) {
                    const auto now=block.time+i;
                    if(!encoder) {
                        interval=qint64(std::ceil((now-origin-.5)/period));
                        if(!voice)interval=qMax<qint64>(1,interval);
                        auto start=origin+qRound64(interval*period);
                        {
                            std::lock_guard<std::mutex> guard(mutex);
                            if(changeAt>=0 && start>=changeAt && block.time+block.count>changeAt){
                                origin=changeAt;period=newPeriod;changeAt=-1;
                                interval=qMax<qint64>(0,qint64(std::ceil((now-origin-.5)/period)));
                                start=origin+qRound64(interval*period);
                            }
                        }
                        // Voice starts with the first available host sample, including mid-interval.
                        if(voice && start>now){ --interval; start=now; }
                        if(start>=block.time+block.count) break;
                        i=int(start-block.time);
                        encoder.reset(new vorbis::Encoder(2,rate,nextQuality.load()));
                        first=true;
                    }
                    const auto end=origin+qRound64((interval+1)*period);
                    const int n=qMin(block.count-i,int(end-block.time-i));
                    if(n<=0){failed=true;break;}
                    audio::SamplesBuffer input(2,n);
                    for(int c=0;c<2;++c)
                        std::copy_n(block.samples[c]+i,n,input.getSamplesArray(c));
                    i+=n;
                    auto bytes=encoder->encode(input);
                    const bool last=block.time+i==end;
                    if(last) {
                        // Flush before destruction, retaining the encoder's normal cleanup path.
                        bytes+=encoder->encode(audio::SamplesBuffer::ZERO_BUFFER);
                        encoder.reset();
                    }
                    if(!bytes.isEmpty() || last) {
                        std::lock_guard<std::mutex> lock(mutex);
                        if(pending.size()>=256){failed=true;break;}
                        pending.push_back({bytes,first,last});
                        first=false;
                    }
                }
            }
            tail.store(cursor+1);
        }
        // Only close an interval whose first part has left the encoder.
        // Never start a fresh interval while switching Transmit off.
        if(finalizeOpen.load() && encoder && !first && !failed.load()){
            auto bytes=encoder->encode(audio::SamplesBuffer::ZERO_BUFFER);
            std::lock_guard<std::mutex> lock(mutex);
            if(!bytes.isEmpty())pending.push_back({bytes,false,true});
        }
    }
public:
    ~Transmit(){stop();}
    bool enabled() const {return active.load()!=0;}
    QByteArray finishUpload() {
        finalizeOpen.store(true);
        active.store(0);
        if(worker.joinable())worker.join();
        finalizeOpen.store(false);
        // The network thread may still have the end of the previous interval
        // queued when the next encoder starts. Never mix two GUIDs.
        QByteArray bytes;
        for(const auto& part:take()){
            if(part.first)break;
            bytes+=part.bytes;
            if(part.last)return bytes;
        }
        return {};
    }
    void stop() {
        active.store(0);
        if(worker.joinable()) worker.join();
        pending.clear();
        changeAt=-1;
        peak=0;
    }
    void plan(qint64 at,double period){
        std::lock_guard<std::mutex> guard(mutex);
        changeAt=at;newPeriod=period;
    }
    void setQuality(float value) { nextQuality.store(value); }
    bool begin(int rate,float quality,qint64 origin,double period,bool voice=false) {
        stop();
        if(rate<8000 || rate>192000 || !(period>=1)) return false;
        setQuality(quality);
        failed=false;
        if(!++serial) ++serial;
        active=serial;
        try {
            worker=std::thread([=]{
                try {encode(serial,rate,origin,period,voice);}
                catch(...) {failed=true;}
            });
        } catch(...) {active=0;return false;}
        return true;
    }
    std::deque<Part> take() {
        std::deque<Part> result;
        std::lock_guard<std::mutex> lock(mutex);
        result.swap(pending);
        return result;
    }
    void capture(const float* left,const float* right,int frames,qint64 time,int source,float leftGain,float rightGain) {
        const unsigned token=active.load();
        if(!token || failed.load()) return;
        for(int offset=0;offset<frames;offset+=512) {
            const auto cursor=head.load();
            if(cursor-tail.load()>=capacity){failed=true;return;}
            auto& b=blocks[cursor%capacity];
            b.token=token;b.time=time+offset;b.count=qMin(512,frames-offset);
            float level=0;
            for(int c=0;c<2;++c) for(int i=0;i<b.count;++i) {
                const float l=left[offset+i],r=right[offset+i];
                const float input=source==1?l:source==2?r:source==3?.5f*(l+r):(c?r:l);
                const float v=input*(c?rightGain:leftGain);
                const auto safe=std::isfinite(v)?qBound(-1.f,v,1.f):0.f;
                b.samples[c][i]=safe;
                level=qMax(level,std::abs(safe));
            }
            if(int(level*1000)>peak.load()) peak=int(level*1000);
            head.store(cursor+1);
        }
    }
};
}
