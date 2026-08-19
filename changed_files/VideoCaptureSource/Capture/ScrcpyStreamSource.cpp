#include "ScrcpyStreamSource.h"
#include "IFrameSink.h"
#include "IStreamTap.h"
#include "H264Decoder.h"

ScrcpyStreamSource::ScrcpyStreamSource(Config config) : config_(std::move(config)) {
}

ScrcpyStreamSource::~ScrcpyStreamSource() {
    stop();
}

bool ScrcpyStreamSource::start(IFrameSink& sink) {
    if (running_) {
        return true; // schon aktiv
    }
    stopRequested_ = false;
    running_ = true;
    thread_ = std::thread(&ScrcpyStreamSource::runLoop, this, std::ref(sink));
    return true;
}

void ScrcpyStreamSource::stop() {
    stopRequested_ = true;
    {
        std::lock_guard<std::mutex> lock(transportMutex_);
        if (activeTransport_) {
            activeTransport_->interrupt(); // bricht einen blockierenden read() sofort ab
        }
    }
    if (thread_.joinable()) {
        thread_.join();
    }
    running_ = false;
}

bool ScrcpyStreamSource::isRunning() const {
    return running_;
}

void ScrcpyStreamSource::runLoop(IFrameSink& sink) {
    AdbTransport::Config transportConfig;
    transportConfig.adbPath = config_.adbPath;
    transportConfig.serverJarPath = config_.serverJarPath;
    transportConfig.deviceSerial = config_.deviceSerial;
    transportConfig.scrcpyVersion = config_.scrcpyVersion;
    transportConfig.localPort = config_.localPort;
    transportConfig.maxSize = config_.maxSize;
    transportConfig.acceptTimeoutMs = config_.acceptTimeoutMs;
    transportConfig.videoSource = config_.videoSource;
    transportConfig.cameraId = config_.cameraId;
    transportConfig.cameraFacing = config_.cameraFacing;
    transportConfig.cameraSize = config_.cameraSize;
    transportConfig.cameraFps = config_.cameraFps;
    transportConfig.cameraHighSpeed = config_.cameraHighSpeed;
    transportConfig.captureOrientation = config_.captureOrientation;

    AdbTransport transport(transportConfig);
    {
        std::lock_guard<std::mutex> lock(transportMutex_);
        activeTransport_ = &transport;
    }

    std::string error;
    if (!transport.connect(error)) {
        sink.onSourceError("AdbTransport::connect fehlgeschlagen: " + error);
        std::lock_guard<std::mutex> lock(transportMutex_);
        activeTransport_ = nullptr;
        return;
    }

    H264Decoder decoder;
    if (!decoder.init(error)) {
        sink.onSourceError("H264Decoder::init fehlgeschlagen: " + error);
        transport.disconnect();
        std::lock_guard<std::mutex> lock(transportMutex_);
        activeTransport_ = nullptr;
        return;
    }

    decoder.setSessionCallback([&sink](int width, int height) {
        sink.onSessionStart(width, height);
    });
    decoder.setFrameCallback([&sink](const FrameView& frame) {
        sink.onFrame(frame);
    });

    if (streamTap_) {
        streamTap_->onStreamStart();
    }

    uint8_t buffer[64 * 1024];
    while (!stopRequested_) {
        int n = transport.read(buffer, sizeof(buffer));
        if (stopRequested_) {
            break; // interrupt() kann read() mit Fehler beendet haben - kein echter Fehler, nur Stop
        }
        if (n < 0) {
            sink.onSourceError("Transport-Lesefehler: " + transport.lastError());
            break;
        }
        if (n == 0) {
            sink.onSourceError("Verbindung vom Geraet geschlossen");
            break;
        }

        // Passiver Abgriff des rohen Streams (Tee), bewusst VOR dem Decoder:
        // der Tap kopiert nur in seine Queue und blockiert nicht (siehe
        // IStreamTap-Vertrag) - die Live-Pipeline bleibt unbeeinflusst.
        if (streamTap_) {
            streamTap_->onStreamData(buffer, n);
        }

        std::string feedError;
        if (!decoder.feed(buffer, n, feedError)) {
            sink.onSourceError("Decoder-Fehler: " + feedError);
            break;
        }
    }

    if (streamTap_) {
        streamTap_->onStreamEnd(); // finalisiert z.B. die Aufnahmedatei
    }

    decoder.close();
    transport.disconnect();

    std::lock_guard<std::mutex> lock(transportMutex_);
    activeTransport_ = nullptr;
}
