// Demo: nimmt den Videostream direkt von scrcpy (VideoCaptureSource-Modul),
// nicht mehr per Fenster-Screenshot (PrintWindow/BitBlt), und speist ihn in
// die bestehende RingBufferEngine.
//
// Aufruf:
//   scrcpy_ringbuffer_demo.exe <scrcpy-server-Pfad> <scrcpyVersion> [Sekunden]
//       [videoSource] [cameraFacing|cameraId] [cameraSize] [cameraFps]
//
// Beispiele:
//   ... 3.3.3 8                          # Display (Default)
//   ... 3.3.3 8 camera back 1280x720 30  # Back-Kamera
//   ... 3.3.3 8 camera 0 1280x720 30     # Kamera-ID 0

#ifdef _WIN32

#include <chrono>
#include <cstdint>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "ScrcpyCaptureSink.hpp"
#include "rbe/PlaybackController.hpp"
#include "rbe/RingBufferEngine.hpp"

#include "CaptureSession.h"
#include "ScrcpyStreamSource.h"

namespace fs = std::filesystem;
using namespace std::chrono_literals;

namespace {

// Minimaler 24-Bit-BMP-Schreiber (aus window_capture_demo.cpp uebernommen)
void writeBmp24(const std::string& path, int width, int height, const std::vector<uint8_t>& bgr) {
    const int rowSizeUnpadded = width * 3;
    const int rowSizePadded = (rowSizeUnpadded + 3) & ~3;
    const int paddingBytes = rowSizePadded - rowSizeUnpadded;

    const uint32_t pixelDataSize =
        static_cast<uint32_t>(rowSizePadded) * static_cast<uint32_t>(height);
    const uint32_t fileSize = 54 + pixelDataSize;

    std::ofstream f(path, std::ios::binary);
    if (!f) {
        std::cout << "Konnte " << path << " nicht schreiben.\n";
        return;
    }

    auto put16 = [&](uint16_t v) {
        f.put(static_cast<char>(v & 0xFF));
        f.put(static_cast<char>((v >> 8) & 0xFF));
    };
    auto put32 = [&](uint32_t v) {
        f.put(static_cast<char>(v & 0xFF));
        f.put(static_cast<char>((v >> 8) & 0xFF));
        f.put(static_cast<char>((v >> 16) & 0xFF));
        f.put(static_cast<char>((v >> 24) & 0xFF));
    };

    f.put('B'); f.put('M');
    put32(fileSize);
    put32(0);
    put32(54);
    put32(40);
    put32(static_cast<uint32_t>(width));
    put32(static_cast<uint32_t>(-height));
    put16(1);
    put16(24);
    put32(0);
    put32(pixelDataSize);
    put32(2835);
    put32(2835);
    put32(0);
    put32(0);

    std::vector<char> padding(static_cast<size_t>(paddingBytes), 0);
    for (int y = 0; y < height; y++) {
        const char* row = reinterpret_cast<const char*>(bgr.data()) +
                           static_cast<size_t>(y) * rowSizeUnpadded;
        f.write(row, rowSizeUnpadded);
        if (paddingBytes > 0) f.write(padding.data(), paddingBytes);
    }
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "Aufruf: scrcpy_ringbuffer_demo.exe <scrcpy-server-Pfad> "
                     "<scrcpyVersion> [Sekunden] [videoSource] "
                     "[cameraFacing|cameraId] [cameraSize] [cameraFps]\n";
        return 1;
    }

    std::string serverJarPathUtf8 = argv[1];
    std::string scrcpyVersion = argv[2];
    int testSeconds = argc >= 4 ? std::stoi(argv[3]) : 10;

    ScrcpyStreamSource::Config sourceConfig;
    sourceConfig.serverJarPath = std::wstring(serverJarPathUtf8.begin(), serverJarPathUtf8.end());
    sourceConfig.scrcpyVersion = scrcpyVersion;

    if (argc >= 5) {
        sourceConfig.videoSource = argv[4];
    }
    if (sourceConfig.videoSource == "camera") {
        // Stabiler Default fuer Dart-Capture: Back-Cam 720p30 (kein High-Speed).
        // Framerate spaeter weiter per Argument/UI waehlbar.
        sourceConfig.cameraFacing = "back";
        sourceConfig.cameraSize = "1280x720";
        sourceConfig.cameraFps = 30;
        sourceConfig.cameraHighSpeed = false;
        sourceConfig.maxSize = 0;
        sourceConfig.acceptTimeoutMs = 15000;

        if (argc >= 6) {
            std::string camSel = argv[5];
            bool allDigits = !camSel.empty();
            for (char c : camSel) {
                if (!std::isdigit(static_cast<unsigned char>(c))) {
                    allDigits = false;
                    break;
                }
            }
            if (allDigits) {
                sourceConfig.cameraId = camSel;
                sourceConfig.cameraFacing.clear();
            } else {
                sourceConfig.cameraFacing = camSel;
            }
        }
        if (argc >= 7) {
            sourceConfig.cameraSize = argv[6];
        }
        if (argc >= 8) {
            sourceConfig.cameraFps = std::stoi(argv[7]);
            // High-Speed nur bewusst bei >30; 30fps-Pfad bleibt immer normal.
            sourceConfig.cameraHighSpeed = false;
        }
    }

    rbe::RingBufferConfig cfg;
    cfg.durationSeconds = 10.0;
    cfg.maxExpectedFps = sourceConfig.cameraFps > 0 ? sourceConfig.cameraFps : 60;
    if (cfg.maxExpectedFps < 60) {
        cfg.maxExpectedFps = 60;
    }
    rbe::RingBufferEngine engine(cfg);

    ScrcpyCaptureSink sink(engine); // Adapter: VideoCaptureSource -> RingBufferEngine

    // adb.exe im selben Ordner wie scrcpy-server suchen (Normalfall bei
    // einer scrcpy-Installation) - sonst ueber PATH (adb.exe Default).
    {
        fs::path serverPath(serverJarPathUtf8);
        fs::path candidateAdb = serverPath.parent_path() / "adb.exe";
        std::error_code ec;
        if (fs::exists(candidateAdb, ec)) {
            sourceConfig.adbPath = candidateAdb.wstring();
            std::cout << "adb.exe gefunden: " << candidateAdb.string() << "\n";
        } else {
            std::cout << "adb.exe nicht neben scrcpy-server gefunden, "
                         "versuche 'adb.exe' ueber PATH...\n";
        }
    }

    CaptureSession session(std::make_unique<ScrcpyStreamSource>(sourceConfig), sink);

    const bool highSpeed = sourceConfig.cameraHighSpeed || sourceConfig.cameraFps > 30;
    std::cout << "Starte Capture ueber VideoCaptureSource (scrcpy"
              << ", video_source=" << sourceConfig.videoSource;
    if (sourceConfig.videoSource == "camera") {
        if (!sourceConfig.cameraId.empty()) {
            std::cout << ", camera_id=" << sourceConfig.cameraId;
        }
        if (!sourceConfig.cameraFacing.empty()) {
            std::cout << ", camera_facing=" << sourceConfig.cameraFacing;
        }
        if (!sourceConfig.cameraSize.empty()) {
            std::cout << ", camera_size=" << sourceConfig.cameraSize;
        }
        if (sourceConfig.cameraFps > 0) {
            std::cout << ", camera_fps=" << sourceConfig.cameraFps;
        }
        std::cout << ", high_speed=" << (highSpeed ? "true" : "false");
    }
    std::cout << ")...\n";
    if (!session.start()) {
        std::cerr << "session.start() fehlgeschlagen\n";
        return 1;
    }

    // Kurz auf ersten Frame warten, damit Connect/Warmup die FPS-Messung
    // nicht nach unten verfaelscht.
    std::cout << "Warte auf ersten Frame...\n";
    auto waitDeadline = std::chrono::steady_clock::now() + 15s;
    while (engine.availableFrames() == 0 &&
           std::chrono::steady_clock::now() < waitDeadline) {
        std::this_thread::sleep_for(50ms);
    }
    if (engine.availableFrames() == 0) {
        std::cerr << "Kein Frame innerhalb von 15s empfangen\n";
        session.stop();
        return 1;
    }

    const uint64_t seqAtStart = engine.latestSequence();
    auto testStart = std::chrono::steady_clock::now();
    std::cout << "Messe " << testSeconds << " Sekunden (seq=" << seqAtStart
              << ", buffer=" << engine.availableFrames() << ")...\n";
    std::this_thread::sleep_for(std::chrono::seconds(testSeconds));
    auto testEnd = std::chrono::steady_clock::now();

    double elapsed = std::chrono::duration<double>(testEnd - testStart).count();
    const uint64_t seqAtEnd = engine.latestSequence();
    const uint64_t framesDuringMeasure =
        seqAtEnd >= seqAtStart ? (seqAtEnd - seqAtStart) : 0;
    double measuredFps = framesDuringMeasure / elapsed;

    std::cout << "\n========== Capture Statistik ==========\n";
    std::cout << "Frames im Messfenster: " << framesDuringMeasure << "\n";
    std::cout << "Zeit: " << elapsed << " Sekunden\n";
    std::cout << "Durchschnitt FPS: " << measuredFps << "\n";
    std::cout << "Ringbuffer belegt: " << engine.availableFrames()
              << " / " << engine.capacity() << "\n";
    std::cout << "=======================================\n";

    // Einzelbild speichern, exakt wie im bisherigen PrintWindow/BitBlt-Demo
    rbe::PlaybackController playback(engine);
    playback.pause();
    auto frame = playback.currentFrame();

    if (frame) {
        writeBmp24("scrcpy_capture_test.bmp", frame->meta().width, frame->meta().height,
                   frame->data());
        std::cout << "Frame gespeichert: scrcpy_capture_test.bmp ("
                  << frame->meta().width << "x" << frame->meta().height << ")\n";
    } else {
        std::cout << "Kein Frame verfuegbar.\n";
    }

    session.stop();
    std::cout << "Ringbuffer: " << engine.availableFrames() << " Frames (Kapazitaet "
              << engine.capacity() << ")\n";

    return 0;
}

#else

int main() {
    return 0;
}

#endif
