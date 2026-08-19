#pragma once

#include <atomic>
#include <thread>
#include <mutex>
#include <string>
#include "IVideoSource.h"
#include "AdbTransport.h"

class IStreamTap;

// Implementiert IVideoSource fuer scrcpy im Standalone-Server-Modus
// (raw_stream=true, adb reverse, kein SDL/Display-Client). Enthaelt intern
// zwei konkrete Klassen ohne eigene Interfaces (AdbTransport, H264Decoder) -
// bewusst kein IVideoTransport/IVideoDecoder, solange es nur eine
// Implementierung je Rolle gibt (siehe video-capture-source.md Entscheidung).
class ScrcpyStreamSource : public IVideoSource {
public:
    struct Config {
        std::wstring adbPath = L"adb.exe";
        std::wstring serverJarPath;      // lokaler Pfad zur scrcpy-server-Datei
        std::string deviceSerial;        // leer = einziges/Default-Geraet
        std::string scrcpyVersion;       // muss exakt zur server-Datei passen, z.B. "3.3.3"
        uint16_t localPort = 27183;
        int maxSize = 1920;              // nur video_source=display; 0 = weglassen
        int acceptTimeoutMs = 10000;

        // Siehe AdbTransport::Config — "display" oder "camera" (Android 12+).
        std::string videoSource = "display";
        std::string cameraId;
        std::string cameraFacing;
        std::string cameraSize;
        int cameraFps = 0;
        bool cameraHighSpeed = false;
        int captureOrientation = 0;
    };

    explicit ScrcpyStreamSource(Config config);
    ~ScrcpyStreamSource() override;

    bool start(IFrameSink& sink) override;
    void stop() override;
    bool isRunning() const override;

    // Optionaler passiver Abgriff (Tee) fuer den rohen H.264-Bytestream,
    // VOR dem Decoder (z.B. SessionRecorder). Muss VOR start() gesetzt
    // werden; nullptr = kein Abgriff. Eigentum bleibt beim Aufrufer, das
    // Objekt muss die Quelle ueberleben (bis nach stop()).
    void setStreamTap(IStreamTap* tap) { streamTap_ = tap; }

private:
    void runLoop(IFrameSink& sink);

    Config config_;
    std::thread thread_;
    std::atomic<bool> running_{false};
    std::atomic<bool> stopRequested_{false};

    // Waehrend runLoop() laeuft auf das aktuelle AdbTransport gesetzt, damit
    // stop() aus einem anderen Thread interrupt() aufrufen kann (bricht
    // einen blockierenden read() sauber ab, statt den Thread haengen zu
    // lassen). Geschuetzt durch transportMutex_.
    std::mutex transportMutex_;
    AdbTransport* activeTransport_ = nullptr;

    IStreamTap* streamTap_ = nullptr;
};
