#pragma once
#include <cstring>
#include <QImage>
#include <QPainter>
#include <QVector>
#include <QByteArray>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/opt.h>
#include <libswscale/swscale.h>
}

namespace vst3room {
// JamTaba JTBv carries raw Annex B H.264. Restrict decoding to that codec,
// with no container probing or external I/O. All codec calls run off the mixer.
class VideoCodec {
    AVCodecContext *ctx=nullptr;
    AVFrame *frame=av_frame_alloc();
    AVPacket *packet=av_packet_alloc();
    AVCodecParserContext *parser=nullptr;
    SwsContext *scale=nullptr;
    int64_t pts=0;
    bool initEncoder(){
        auto *codec=avcodec_find_encoder_by_name("libx264");
        if(!codec || !(ctx=avcodec_alloc_context3(codec)))return false;
        ctx->width=320; ctx->height=240;
        ctx->time_base={1,10}; ctx->framerate={10,1};
        ctx->pix_fmt=AV_PIX_FMT_YUV420P;
        ctx->bit_rate=160000; ctx->gop_size=20; ctx->max_b_frames=0;
        ctx->thread_count=1;
        av_opt_set(ctx->priv_data,"preset","veryfast",0);
        av_opt_set(ctx->priv_data,"tune","zerolatency",0);
        av_opt_set(ctx->priv_data,"x264-params","repeat-headers=1:annexb=1",0);
        if(avcodec_open2(ctx,codec,nullptr)<0)return false;
        frame->format=ctx->pix_fmt; frame->width=320; frame->height=240;
        return av_frame_get_buffer(frame,32)>=0;
    }
public:
    VideoCodec()=default;
    VideoCodec(const VideoCodec&)=delete;
    ~VideoCodec(){
        if(parser)av_parser_close(parser);
        sws_freeContext(scale);
        av_packet_free(&packet);
        av_frame_free(&frame);
        avcodec_free_context(&ctx);
    }
    QByteArray encode(const QImage& image){
        if(!frame || !packet || image.isNull() || (!ctx && !initEncoder()))return {};
        if(av_frame_make_writable(frame)<0)return {};
        // Preserve the legacy 320x240 wire format without stretching the camera.
        QImage rgb(ctx->width,ctx->height,QImage::Format_RGB888);
        if(rgb.isNull())return {};
        rgb.fill(Qt::black);
        {
            QPainter painter(&rgb);
            painter.setRenderHint(QPainter::SmoothPixmapTransform);
            const auto size=image.size().scaled(rgb.size(),Qt::KeepAspectRatio);
            painter.drawImage(QRect((rgb.width()-size.width())/2,(rgb.height()-size.height())/2,
                                    size.width(),size.height()),image);
        }
        const uint8_t* src[4]={rgb.constBits()};
        const int strides[4]={rgb.bytesPerLine()};
        scale=sws_getCachedContext(scale,rgb.width(),rgb.height(),AV_PIX_FMT_RGB24,
            320,240,AV_PIX_FMT_YUV420P,SWS_BILINEAR,nullptr,nullptr,nullptr);
        if(!scale || sws_scale(scale,src,strides,0,rgb.height(),frame->data,frame->linesize)!=240)return {};
        frame->pts=pts++;
        if(avcodec_send_frame(ctx,frame)<0 || avcodec_receive_packet(ctx,packet)<0)return {};
        QByteArray bytes(reinterpret_cast<const char*>(packet->data),packet->size);
        av_packet_unref(packet);
        return bytes;
    }

    using Frames=QVector<QImage>;
    Frames decode(QByteArray data){
        auto *codec=avcodec_find_decoder(AV_CODEC_ID_H264);
        if(!codec || !frame || !packet || data.isEmpty() || data.size()>8*1024*1024)return {};
        parser=av_parser_init(AV_CODEC_ID_H264);
        ctx=avcodec_alloc_context3(codec);
        if(!parser || !ctx)return {};
        ctx->max_pixels=640*480;
        ctx->thread_count=1;
        if(avcodec_open2(ctx,codec,nullptr)<0)return {};
        Frames frames;
        auto drain=[&]{
            while(avcodec_receive_frame(ctx,frame)==0){
                if(frame->width<1 || frame->height<1 || frame->width>640 || frame->height>480 ||
                   frames.size()>=1200 || frame->format!=AV_PIX_FMT_YUV420P)return false;
                // Fit the displayed frame, including non-square H.264 pixels, within the thumbnail budget.
                const auto sar=frame->sample_aspect_ratio;
                double aspect=double(frame->width)/frame->height;
                if(sar.num>0 && sar.den>0)aspect*=double(sar.num)/sar.den;
                const int width=aspect>=4.0/3.0 ? 160 : qMax(1,qRound(120*aspect));
                const int height=aspect>=4.0/3.0 ? qMax(1,qRound(160/aspect)) : 120;
                QImage image(width,height,QImage::Format_RGB888);
                if(image.isNull())return false;
                uint8_t* dst[4]={image.bits()};
                int lines[4]={image.bytesPerLine()};
                scale=sws_getCachedContext(scale,frame->width,frame->height,AV_PIX_FMT_YUV420P,
                    width,height,AV_PIX_FMT_RGB24,SWS_BILINEAR,nullptr,nullptr,nullptr);
                if(!scale || sws_scale(scale,frame->data,frame->linesize,0,frame->height,dst,lines)!=height)return false;
                frames.append(image);
                av_frame_unref(frame);
            }
            return true;
        };
        int remaining=data.size();
        data.append(QByteArray(AV_INPUT_BUFFER_PADDING_SIZE,0));
        auto *ptr=reinterpret_cast<const uint8_t*>(data.constData());
        for(int pass=0;pass<2500;++pass){
            const bool flush=!remaining;
            uint8_t* bytes=nullptr;
            int size=0;
            const int used=av_parser_parse2(parser,ctx,&bytes,&size,ptr,remaining,AV_NOPTS_VALUE,AV_NOPTS_VALUE,0);
            if(used<0 || used>remaining || (!flush && !used && !size))return {};
            if(size){
                if(size<0 || size>8*1024*1024 || av_new_packet(packet,size)<0)return {};
                std::memcpy(packet->data,bytes,size);
                const int result=avcodec_send_packet(ctx,packet);
                av_packet_unref(packet);
                if(result<0 || !drain())return {};
            }
            if(flush){
                if(avcodec_send_packet(ctx,nullptr)<0 || !drain())return {};
                return frames;
            }
            ptr+=used; remaining-=used;
        }
        return {};
    }
};
}
