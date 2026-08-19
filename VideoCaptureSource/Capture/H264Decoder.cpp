#include "H264Decoder.h"

#include <chrono>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
#include <libavutil/imgutils.h>
}

namespace {
int64_t nowMicros() {
    return std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}
} // namespace

H264Decoder::H264Decoder() = default;

H264Decoder::~H264Decoder() {
    close();
}

bool H264Decoder::init(std::string& errorOut) {
    codec_ = avcodec_find_decoder(AV_CODEC_ID_H264);
    if (!codec_) {
        errorOut = "H.264-Decoder nicht in dieser FFmpeg-Build verfuegbar";
        return false;
    }

    codecCtx_ = avcodec_alloc_context3(codec_);
    if (!codecCtx_) {
        errorOut = "avcodec_alloc_context3 fehlgeschlagen";
        return false;
    }

    if (avcodec_open2(codecCtx_, codec_, nullptr) < 0) {
        errorOut = "avcodec_open2 fehlgeschlagen";
        close();
        return false;
    }

    parser_ = av_parser_init(AV_CODEC_ID_H264);
    if (!parser_) {
        errorOut = "av_parser_init fehlgeschlagen";
        close();
        return false;
    }

    decodedFrame_ = av_frame_alloc();
    bgrFrame_ = av_frame_alloc();
    packet_ = av_packet_alloc();
    if (!decodedFrame_ || !bgrFrame_ || !packet_) {
        errorOut = "av_frame_alloc/av_packet_alloc fehlgeschlagen";
        close();
        return false;
    }

    return true;
}

void H264Decoder::close() {
    if (swsCtx_) { sws_freeContext(swsCtx_); swsCtx_ = nullptr; }
    if (bgrFrame_) { av_frame_free(&bgrFrame_); }
    if (decodedFrame_) { av_frame_free(&decodedFrame_); }
    if (packet_) { av_packet_free(&packet_); }
    if (parser_) { av_parser_close(parser_); parser_ = nullptr; }
    if (codecCtx_) { avcodec_free_context(&codecCtx_); }
    codec_ = nullptr;
    currentWidth_ = 0;
    currentHeight_ = 0;
    currentSrcFormat_ = -1;
    currentColorSpace_ = -1;
    currentColorRange_ = -1;
}

bool H264Decoder::ensureSwsContext(int width, int height, int srcFormat,
                                   int colorSpace, int colorRange,
                                   std::string& errorOut) {
    if (swsCtx_ && width == currentWidth_ && height == currentHeight_ &&
        srcFormat == currentSrcFormat_ && colorSpace == currentColorSpace_ &&
        colorRange == currentColorRange_) {
        return true; // unveraendert, nichts zu tun
    }

    if (swsCtx_) {
        sws_freeContext(swsCtx_);
        swsCtx_ = nullptr;
    }

    AVPixelFormat srcPix = static_cast<AVPixelFormat>(srcFormat);
    // Deprecated yuvj*-Formate auf yuv* + full-range abbilden.
    int srcRange = (colorRange == AVCOL_RANGE_JPEG) ? 1 : 0;
    switch (srcPix) {
        case AV_PIX_FMT_YUVJ420P: srcPix = AV_PIX_FMT_YUV420P; srcRange = 1; break;
        case AV_PIX_FMT_YUVJ422P: srcPix = AV_PIX_FMT_YUV422P; srcRange = 1; break;
        case AV_PIX_FMT_YUVJ444P: srcPix = AV_PIX_FMT_YUV444P; srcRange = 1; break;
        default: break;
    }
    if (colorRange == AVCOL_RANGE_MPEG) {
        srcRange = 0;
    }

    // SWS_FULL_CHR_H_INT|SWS_ACCURATE_RND: ohne diese Flags liefert swscale
    // bekanntermassen schlechte Chroma-Interpolation (violette/blockige
    // Kanten an Kontrastuebergaengen). Siehe FFmpeg ticket #1582.
    const int swsFlags = SWS_BILINEAR | SWS_FULL_CHR_H_INT | SWS_ACCURATE_RND;

    swsCtx_ = sws_getContext(width, height, srcPix,
                              width, height, AV_PIX_FMT_BGR24,
                              swsFlags, nullptr, nullptr, nullptr);
    if (!swsCtx_) {
        errorOut = "sws_getContext fehlgeschlagen";
        return false;
    }

    // Android-Kamera-/Bildschirm-Encoder signalisieren den Farbraum im
    // H.264-Stream oft gar nicht (colorSpace == AVCOL_SPC_UNSPECIFIED).
    // BT.601 (SWS_CS_DEFAULT) ist der historische ffmpeg-Fallback, passt
    // aber nur zu SD-Inhalten (<720p, analoges TV). Unsere Streams laufen
    // durchgehend in HD (720p/1080p) - dafuer ist praktisch immer BT.709
    // der tatsaechliche Farbraum, auch wenn er nicht signalisiert wird.
    // Falsches 601-statt-709 erzeugt genau die Farbsaeume an Kontrastkanten
    // (haeufig violett/magenta), die hier beobachtet wurden.
    int coeffIdx = SWS_CS_ITU709; // Default fuer HD-Inhalt ohne Signalisierung
    switch (colorSpace) {
        case AVCOL_SPC_BT709: coeffIdx = SWS_CS_ITU709; break;
        case AVCOL_SPC_BT470BG:
        case AVCOL_SPC_SMPTE170M: coeffIdx = SWS_CS_ITU601; break;
        case AVCOL_SPC_SMPTE240M: coeffIdx = SWS_CS_SMPTE240M; break;
        default: break;
    }
    const int* coeffs = sws_getCoefficients(coeffIdx);
    sws_setColorspaceDetails(swsCtx_, coeffs, srcRange, coeffs, 1,
                             0, 1 << 16, 1 << 16);

    av_frame_unref(bgrFrame_);
    bgrFrame_->format = AV_PIX_FMT_BGR24;
    bgrFrame_->width = width;
    bgrFrame_->height = height;
    // align=1: dicht gepackt (width*3), passt zu GDI StretchDIBits/BI_RGB.
    if (av_frame_get_buffer(bgrFrame_, 1) < 0) {
        errorOut = "av_frame_get_buffer (BGR24-Zielpuffer) fehlgeschlagen";
        sws_freeContext(swsCtx_);
        swsCtx_ = nullptr;
        return false;
    }

    currentWidth_ = width;
    currentHeight_ = height;
    currentSrcFormat_ = srcFormat;
    currentColorSpace_ = colorSpace;
    currentColorRange_ = colorRange;

    if (sessionCallback_) {
        sessionCallback_(width, height);
    }
    return true;
}

void H264Decoder::processPacket(AVPacket* packet) {
    if (avcodec_send_packet(codecCtx_, packet) < 0) {
        return; // defektes/unvollstaendiges Paket - naechstes abwarten statt abzubrechen
    }

    while (true) {
        int ret = avcodec_receive_frame(codecCtx_, decodedFrame_);
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
            break;
        }
        if (ret < 0) {
            break;
        }

        std::string swsError;
        if (!ensureSwsContext(decodedFrame_->width, decodedFrame_->height,
                              decodedFrame_->format,
                              decodedFrame_->colorspace,
                              decodedFrame_->color_range,
                              swsError)) {
            av_frame_unref(decodedFrame_);
            continue; // naechster Frame, evtl. mit gueltiger Aufloesung
        }

        sws_scale(swsCtx_, decodedFrame_->data, decodedFrame_->linesize, 0,
                  decodedFrame_->height, bgrFrame_->data, bgrFrame_->linesize);

        if (frameCallback_) {
            FrameView view{};
            view.data = bgrFrame_->data[0];
            view.width = currentWidth_;
            view.height = currentHeight_;
            view.strideBytes = bgrFrame_->linesize[0];
            // Kein Container/keine Frame-Header im raw_stream -> keine PTS aus
            // dem Stream verfuegbar. Wir stempeln bewusst mit der lokalen
            // Ankunftszeit (Wanduhr), passend fuer einen Live-Capture-Ringbuffer.
            view.ptsUs = nowMicros();
            frameCallback_(view);
        }

        av_frame_unref(decodedFrame_);
    }
}

bool H264Decoder::feed(const uint8_t* data, int size, std::string& errorOut) {
    if (!codecCtx_ || !parser_) {
        errorOut = "H264Decoder nicht initialisiert (init() aufrufen)";
        return false;
    }

    const uint8_t* cursor = data;
    int remaining = size;

    while (remaining > 0) {
        uint8_t* outData = nullptr;
        int outSize = 0;

        int consumed = av_parser_parse2(parser_, codecCtx_, &outData, &outSize,
                                         cursor, remaining, AV_NOPTS_VALUE,
                                         AV_NOPTS_VALUE, 0);
        if (consumed < 0) {
            errorOut = "av_parser_parse2 fehlgeschlagen";
            return false;
        }

        cursor += consumed;
        remaining -= consumed;

        if (outSize > 0) {
            packet_->data = outData;
            packet_->size = outSize;
            processPacket(packet_);
        }
    }
    return true;
}
