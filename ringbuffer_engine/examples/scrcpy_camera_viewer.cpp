// Live-Viewer: scrcpy Kamera -> RingBufferEngine -> PlaybackController -> VideoViewer
//
// Aufruf:
//   rbe_scrcpy_camera_viewer.exe <scrcpy-server-Pfad> <scrcpyVersion>
//       [cameraFacing|cameraId] [cameraSize] [cameraFps]
//
// Beispiel (stabiler Default):
//   rbe_scrcpy_camera_viewer.exe C:\Users\Manuel\scrcpy\scrcpy-server 3.3.3
//   rbe_scrcpy_camera_viewer.exe ... 3.3.3 back 1280x720 30
//
// Tasten im Viewer:
//   Space  Pause / Live
//   Left   ein Frame zurueck
//   Right  ein Frame vor
//   Esc    Fenster schliessen

#ifdef _WIN32

#include <cctype>
#include <filesystem>
#include <iostream>
#include <string>

#include "ScrcpyCaptureSink.hpp"
#include "VideoViewer.hpp"
#include "rbe/PlaybackController.hpp"
#include "rbe/RingBufferEngine.hpp"

#include "CaptureSession.h"
#include "ScrcpyStreamSource.h"

namespace fs = std::filesystem;

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "Aufruf: rbe_scrcpy_camera_viewer.exe <scrcpy-server-Pfad> "
                     "<scrcpyVersion> [cameraFacing|cameraId] [cameraSize] [cameraFps]\n";
        return 1;
    }

    ScrcpyStreamSource::Config sourceConfig;
    {
        std::string serverJarPathUtf8 = argv[1];
        sourceConfig.serverJarPath =
            std::wstring(serverJarPathUtf8.begin(), serverJarPathUtf8.end());
        sourceConfig.scrcpyVersion = argv[2];
        sourceConfig.videoSource = "camera";
        sourceConfig.cameraFacing = "back";
        sourceConfig.cameraSize = "1280x720";
        sourceConfig.cameraFps = 30;
        sourceConfig.cameraHighSpeed = false;
        sourceConfig.maxSize = 0;
        sourceConfig.acceptTimeoutMs = 15000;

        if (argc >= 4) {
            std::string camSel = argv[3];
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
        if (argc >= 5) {
            sourceConfig.cameraSize = argv[4];
        }
        if (argc >= 6) {
            sourceConfig.cameraFps = std::stoi(argv[5]);
            sourceConfig.cameraHighSpeed = false;
        }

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

    rbe::RingBufferConfig cfg;
    cfg.durationSeconds = 15.0;
    cfg.maxExpectedFps = sourceConfig.cameraFps > 0 ? sourceConfig.cameraFps : 30;
    if (cfg.maxExpectedFps < 30) {
        cfg.maxExpectedFps = 30;
    }
    rbe::RingBufferEngine engine(cfg);

    ScrcpyCaptureSink sink(engine);
    CaptureSession session(std::make_unique<ScrcpyStreamSource>(sourceConfig), sink);

    std::cout << "Starte Kamera-Capture (video_source=camera"
              << ", size=" << sourceConfig.cameraSize
              << ", fps=" << sourceConfig.cameraFps
              << ")...\n";
    if (!session.start()) {
        std::cerr << "session.start() fehlgeschlagen\n";
        return 1;
    }

    rbe::PlaybackController playback(engine);
    // Live-Modus ist Default; Pause/Step ueber Tasten im VideoViewer.

    std::cout << "Viewer: Space=Pause/Live, Links/Rechts=Step, Esc=Ende\n";
    rbe::VideoViewer viewer(playback, "Scrcpy Camera Live Viewer", 60);
    viewer.show(); // blockiert bis Fenster geschlossen

    session.stop();
    std::cout << "Capture beendet. Ringbuffer hatte zuletzt "
              << engine.availableFrames() << " Frames.\n";
    return 0;
}

#else

int main() {
    return 0;
}

#endif
