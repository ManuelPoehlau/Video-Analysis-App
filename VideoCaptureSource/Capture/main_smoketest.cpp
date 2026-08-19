#include <iostream>
#include <thread>
#include <chrono>
#include <filesystem>
#include "CaptureSession.h"
#include "ScrcpyStreamSource.h"

namespace fs = std::filesystem;

// Platzhalter fuer RingBufferEngine, nur um die Verdrahtung zu pruefen.
class DummySink : public IFrameSink {
public:
    void onSessionStart(int width, int height) override {
        std::cout << "onSessionStart " << width << "x" << height << "\n";
    }
    void onFrame(const FrameView&) override {
        frameCount_++;
    }
    void onSourceError(const std::string& message) override {
        std::cout << "onSourceError: " << message << "\n";
    }
    int frameCount() const { return frameCount_; }

private:
    int frameCount_ = 0;
};

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "Aufruf: main_smoketest.exe <scrcpy-server-Pfad> <scrcpyVersion> "
                     "[Sekunden] [adb-Pfad]\n";
        return 1;
    }

    ScrcpyStreamSource::Config config;
    std::string serverJarPathUtf8 = argv[1];
    config.serverJarPath = std::wstring(serverJarPathUtf8.begin(), serverJarPathUtf8.end());
    config.scrcpyVersion = argv[2];
    int seconds = argc >= 4 ? std::stoi(argv[3]) : 5;

    if (argc >= 5) {
        std::string adbPathUtf8 = argv[4];
        config.adbPath = std::wstring(adbPathUtf8.begin(), adbPathUtf8.end());
    } else {
        // adb.exe im selben Ordner wie scrcpy-server suchen (Normalfall).
        fs::path serverPath(serverJarPathUtf8);
        fs::path candidateAdb = serverPath.parent_path() / "adb.exe";
        std::error_code ec;
        if (fs::exists(candidateAdb, ec)) {
            config.adbPath = candidateAdb.wstring();
            std::cout << "adb.exe gefunden: " << candidateAdb.string() << "\n";
        } else {
            std::cout << "adb.exe nicht neben scrcpy-server gefunden, "
                         "versuche 'adb.exe' ueber PATH...\n";
        }
    }

    DummySink sink;
    CaptureSession session(std::make_unique<ScrcpyStreamSource>(config), sink);

    if (!session.start()) {
        std::cerr << "start() fehlgeschlagen\n";
        return 1;
    }

    std::cout << "isRunning: " << session.isRunning() << "\n";
    std::this_thread::sleep_for(std::chrono::seconds(seconds));

    session.stop();
    std::cout << "isRunning nach stop: " << session.isRunning() << "\n";
    std::cout << "Empfangene Frames: " << sink.frameCount() << "\n";
    return 0;
}
