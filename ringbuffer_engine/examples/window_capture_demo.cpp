// Demo: greift ein Fenster per Titel-Teilstring ab (Standard: "ScrcpyCapture")
// und misst die Capture-Leistung.
//
// Aufruf:
//   window_capture_demo.exe ["Titel-Teilstring"] [fps]

#ifdef _WIN32

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "WindowCaptureSource.hpp"
#include "rbe/PlaybackController.hpp"
#include "rbe/RingBufferEngine.hpp"

using namespace std::chrono_literals;

namespace {

// Minimaler 24-Bit-BMP-Schreiber
void writeBmp24(const std::string& path, int width, int height, const std::vector<uint8_t>& bgr) {
    const int rowSizeUnpadded = width * 3;
    const int rowSizePadded = (rowSizeUnpadded + 3) & ~3;
    const int paddingBytes = rowSizePadded - rowSizeUnpadded;

    const uint32_t pixelDataSize =
        static_cast<uint32_t>(rowSizePadded) *
        static_cast<uint32_t>(height);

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


    f.put('B');
    f.put('M');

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

        const char* row =
            reinterpret_cast<const char*>(bgr.data()) +
            static_cast<size_t>(y) * rowSizeUnpadded;

        f.write(row, rowSizeUnpadded);

        if (paddingBytes > 0)
            f.write(padding.data(), paddingBytes);
    }
}

}


int main(int argc, char** argv) {

    const std::string titleSubstring =
        argc > 1 ? argv[1] : "ScrcpyCapture";

    const int fps =
        argc > 2 ? std::atoi(argv[2]) : 30;


    rbe::RingBufferConfig cfg;

    cfg.durationSeconds = 10.0;
    cfg.maxExpectedFps = fps;


    rbe::RingBufferEngine engine(cfg);


    std::cout
        << "Suche Fenster mit Titel-Teilstring: \""
        << titleSubstring
        << "\"\n";


    WindowCaptureSource capture(
        engine,
        fps,
        titleSubstring
    );


    auto testStart = std::chrono::steady_clock::now();


    capture.start();


    std::this_thread::sleep_for(2s);


    if (!capture.isWindowFound()) {

        std::cout
            << "WARNUNG: Fenster nicht gefunden.\n";

    }
    else {

        std::cout
            << "Fenster gefunden, Capture laeuft...\n";
    }


    //
    // Capture-Testdauer
    //
    constexpr int testSeconds = 10;


    std::cout
        << "Messe "
        << testSeconds
        << " Sekunden...\n";


    std::this_thread::sleep_for(
        std::chrono::seconds(testSeconds)
    );


    auto testEnd = std::chrono::steady_clock::now();


    double elapsed =
        std::chrono::duration<double>(
            testEnd - testStart
        ).count();



    size_t frames =
        engine.availableFrames();



    double measuredFps =
        frames / elapsed;



    std::cout
        << "\n========== Capture Statistik ==========\n";

    std::cout
        << "Frames gesammelt: "
        << frames
        << "\n";

    std::cout
        << "Zeit: "
        << elapsed
        << " Sekunden\n";

    std::cout
        << "Durchschnitt FPS: "
        << measuredFps
        << "\n";

    std::cout
        << "=======================================\n";



    //
    // Einzelbild speichern
    //

    rbe::PlaybackController playback(engine);

    playback.pause();


    auto frame =
        playback.currentFrame();



    if (frame) {

        writeBmp24(
            "capture_test.bmp",
            frame->meta().width,
            frame->meta().height,
            frame->data()
        );


        std::cout
            << "Frame gespeichert: capture_test.bmp ("
            << frame->meta().width
            << "x"
            << frame->meta().height
            << ")\n";

    }
    else {

        std::cout
            << "Kein Frame verfuegbar.\n";
    }



    capture.stop();


    std::cout
        << "Ringbuffer: "
        << engine.availableFrames()
        << " Frames (Kapazitaet "
        << engine.capacity()
        << ")\n";


    return 0;
}



#else

int main() {
    return 0;
}

#endif