#pragma once
#include <vorbis/codec.h>
#include <QByteArray>
#include <cstring>

namespace vst3room {
// One Ogg stream per GUID. Retain partial pages between TCP messages.
// All push calls are serialized on the session's voice worker.
class VoiceStream {
    ogg_sync_state sync{};
    ogg_stream_state stream{};
    vorbis_info info{};
    vorbis_comment comments{};
    vorbis_dsp_state dsp{};
    vorbis_block block{};
    bool opened=false, ready=false, valid=true;
    int headers=0;
    double phase=0;
    long inputBytes=0;
public:
    VoiceStream(){
        ogg_sync_init(&sync);
        vorbis_info_init(&info);
        vorbis_comment_init(&comments);
    }
    VoiceStream(const VoiceStream&)=delete;
    ~VoiceStream(){
        if(ready) vorbis_block_clear(&block);
        if(dsp.vi) vorbis_dsp_clear(&dsp);
        vorbis_comment_clear(&comments);
        vorbis_info_clear(&info);
        if(opened) ogg_stream_clear(&stream);
        ogg_sync_clear(&sync);
    }
    template<class Buffer>
    int push(const QByteArray& bytes,int rate,Buffer& out){
        if(!valid || bytes.isEmpty())return 0;
        valid=false;
        inputBytes+=bytes.size();
        if(inputBytes>8*1024*1024 || (headers<3 && inputBytes>128*1024))return 0;
        auto* dest=ogg_sync_buffer(&sync,bytes.size());
        if(!dest)return 0;
        std::memcpy(dest,bytes.constData(),bytes.size());
        if(ogg_sync_wrote(&sync,bytes.size()))return 0;
        ogg_page page{};
        int result;
        while((result=ogg_sync_pageout(&sync,&page))>0){
            if(!opened){
                if(!ogg_page_bos(&page) || ogg_stream_init(&stream,ogg_page_serialno(&page)))return 0;
                opened=true;
            }
            if(ogg_stream_pagein(&stream,&page))return 0;
            ogg_packet packet{};
            int status;
            while((status=ogg_stream_packetout(&stream,&packet))>0){
                if(headers<3){
                    if(vorbis_synthesis_headerin(&info,&comments,&packet))return 0;
                    if(info.channels<1 || info.channels>2 || info.rate<8000 || info.rate>192000)return 0;
                    if(++headers==3){
                        if(vorbis_synthesis_init(&dsp,&info) || vorbis_block_init(&dsp,&block))return 0;
                        ready=true;
                    }
                    continue;
                }
                if(vorbis_synthesis(&block,&packet) || vorbis_synthesis_blockin(&dsp,&block))return 0;
                float** pcm=nullptr;
                const int n=vorbis_synthesis_pcmout(&dsp,&pcm);
                if(n<0)return 0;
                const double step=double(info.rate)/rate;
                while(phase<n){
                    if(out.size()>=size_t(rate))return 0;
                    const int i=int(phase);
                    out.push_back({pcm[0][i],pcm[info.channels-1][i]});
                    phase+=step;
                }
                phase-=n;
                if(n)vorbis_synthesis_read(&dsp,n);
            }
            if(status<0 || stream.body_fill-stream.body_returned>128*1024)return 0;
        }
        valid=result==0;
        return valid && ready ? info.channels : 0;
    }
};
}
