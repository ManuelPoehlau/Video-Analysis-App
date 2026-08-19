#pragma once

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "IStreamTap.h"

// Vorwaertsdeklarationen statt FFmpeg-Header (gleiches Muster wie
// H264Decoder.h): FFmpeg bleibt ein Implementierungsdetail der .cpp.
struct AVCodecParserContext;
struct AVCodecContext;
struct AVFormatContext;
struct AVStream;
struct AVPacket;

// Schreibt den rohen H.264-Elementarstream einer Capture-Session ohne
// Re-Encoding (Stream-Copy) in eine Matroska-Datei (session.mkv).
//
// Arbeitsteilung:
//   - Capture-Thread (via IStreamTap): kopiert Chunks nur in eine
//     begrenzte Queue und stempelt die Ankunftszeit - kein Parsen,
//     kein Disk-I/O, kein Blockieren.
//   - Writer-Thread: zerlegt die Chunks per eigenem FFmpeg-Parser in
//     Access Units, extrahiert SPS/PPS als Extradata und muxt die AUs
//     mit Ankunftszeitstempeln (raw_stream=true liefert keine PTS) in
//     den Matroska-Container.
//
// Fehlerverhalten: jeder Fehler (Platte voll, Mux-Fehler, Queue-
// Ueberlauf) beendet nur die Aufnahme (failed() liefert true, Meldung
// auf stderr) - der Capture-Datenfluss laeuft unveraendert weiter.
//
// Kennt weder H264Decoder noch CaptureSession noch rbe::* - bekommt nur
// Bytes rein und schreibt eine Datei raus.
class SessionRecorder : public IStreamTap {
public:
    // outputPath: Zielpfad der .mkv (UTF-8; FFmpeg behandelt Pfade auch
    // unter Windows als UTF-8).
    explicit SessionRecorder(std::string outputPath);
    ~SessionRecorder() override;

    SessionRecorder(const SessionRecorder&) = delete;
    SessionRecorder& operator=(const SessionRecorder&) = delete;

    // IStreamTap - wird vom Capture-Thread aufgerufen.
    void onStreamStart() override;
    void onStreamData(const uint8_t* data, int size) override;
    void onStreamEnd() override; // blockiert, bis die Datei finalisiert ist

    bool failed() const;
    std::string outputPath() const { return outputPath_; }
    // Bisher gemuxte Bytes (komprimiert), fuer STATUS-Ausgaben.
    uint64_t bytesWritten() const;

private:
    struct Chunk {
        std::vector<uint8_t> data;
        int64_t arrivalUs = 0; // steady_clock, Mikrosekunden
    };

    void writerLoop();
    void processChunk(const uint8_t* data, int size, int64_t arrivalUs);
    void handleAccessUnit(const uint8_t* data, int size, int64_t arrivalUs);
    bool ensureMuxer(const uint8_t* auData, int auSize, std::string& errorOut);
    void finalizeMuxer();
    void fail(const std::string& message);

    const std::string outputPath_;

    // Queue Capture-Thread -> Writer-Thread.
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<Chunk> queue_;
    size_t queuedBytes_ = 0;
    bool stopRequested_ = false;
    bool failed_ = false;
    uint64_t bytesWritten_ = 0;

    std::thread writerThread_;
    bool writerStarted_ = false;

    // Nur vom Writer-Thread benutzt.
    AVCodecParserContext* parser_ = nullptr;
    AVCodecContext* parserCodecCtx_ = nullptr;
    AVFormatContext* formatCtx_ = nullptr;
    AVStream* stream_ = nullptr;
    AVPacket* packet_ = nullptr;
    bool headerWritten_ = false;
    int64_t firstAuArrivalUs_ = -1;
    int64_t lastPtsMs_ = -1;
};
