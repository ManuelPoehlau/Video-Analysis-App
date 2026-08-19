#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include "FrameView.h"

// Vorwaertsdeklarationen statt FFmpeg-Header hier einzubinden, damit dieses
// Interface FFmpeg nicht in jede Uebersetzungseinheit durchreicht, die nur
// mit H264Decoder arbeiten will (z.B. ScrcpyStreamSource.h).
struct AVCodecParserContext;
struct AVCodec;
struct AVCodecContext;
struct SwsContext;
struct AVFrame;
struct AVPacket;

// Kein Demuxer noetig: der Rohstream aus VideoCaptureSource/AdbTransport ist
// bereits ein headerloser H.264-Elementarstream (raw_stream=true), keine
// Container-Verpackung. Wir parsen NAL-Unit-Grenzen direkt per
// AVCodecParserContext und dekodieren, statt AVFormatContext/avio zu bemuehen.
//
// Kennt weder adb noch scrcpy noch die RingBufferEngine - bekommt nur Bytes
// rein (feed()) und liefert BGR24-FrameViews per Callback raus.
class H264Decoder {
public:
    using FrameCallback = std::function<void(const FrameView&)>;
    using SessionCallback = std::function<void(int width, int height)>;

    H264Decoder();
    ~H264Decoder();

    H264Decoder(const H264Decoder&) = delete;
    H264Decoder& operator=(const H264Decoder&) = delete;

    bool init(std::string& errorOut);
    void close();

    // Wird bei jedem dekodierten Frame aufgerufen (synchron, innerhalb feed()).
    void setFrameCallback(FrameCallback cb) { frameCallback_ = std::move(cb); }

    // Wird beim ersten bekannten Frame und bei jeder Aufloesungsaenderung
    // aufgerufen, VOR dem naechsten onFrame-Callback fuer diese Aufloesung.
    void setSessionCallback(SessionCallback cb) { sessionCallback_ = std::move(cb); }

    // Nimmt einen beliebig geschnittenen Byte-Chunk aus dem Rohstream entgegen
    // (z.B. direkt das, was AdbTransport::read() liefert). Chunks muessen
    // NICHT an NAL-Unit-Grenzen ausgerichtet sein - der Parser puffert intern.
    // Loest ueber die Callbacks 0..n Frames aus.
    bool feed(const uint8_t* data, int size, std::string& errorOut);

private:
    void processPacket(AVPacket* packet);
    // srcFormat/colorSpace/colorRange: FFmpeg-Enums als int, damit FFmpeg
    // nicht in diesen Header durchreicht (siehe Kommentar oben).
    bool ensureSwsContext(int width, int height, int srcFormat,
                          int colorSpace, int colorRange, std::string& errorOut);

    const AVCodec* codec_ = nullptr;
    AVCodecContext* codecCtx_ = nullptr;
    AVCodecParserContext* parser_ = nullptr;
    SwsContext* swsCtx_ = nullptr;
    AVFrame* decodedFrame_ = nullptr;
    AVFrame* bgrFrame_ = nullptr;
    AVPacket* packet_ = nullptr;

    int currentWidth_ = 0;
    int currentHeight_ = 0;
    int currentSrcFormat_ = -1; // AV_PIX_FMT_NONE
    int currentColorSpace_ = -1;
    int currentColorRange_ = -1;

    FrameCallback frameCallback_;
    SessionCallback sessionCallback_;
};
