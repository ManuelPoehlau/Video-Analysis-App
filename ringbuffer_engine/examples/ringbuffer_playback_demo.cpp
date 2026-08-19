// DVR Test:
// scrcpy Fenster -> WindowCaptureSource -> RingBuffer -> PlaybackController
//
// Ablauf:
// 1. Aufnahme
// 2. Pause
// 3. 5 Sekunden zurueckspringen
// 4. Frame als BMP speichern
//
// Aufruf:
//   ringbuffer_playback_demo.exe ["Titel-Teilstring"] [fps]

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


void writeBmp24(
    const std::string& path,
    int width,
    int height,
    const std::vector<uint8_t>& bgr
) {

    const int rowSizeUnpadded = width * 3;
    const int rowSizePadded = (rowSizeUnpadded + 3) & ~3;
    const int paddingBytes = rowSizePadded - rowSizeUnpadded;


    const uint32_t pixelDataSize =
        static_cast<uint32_t>(rowSizePadded) *
        static_cast<uint32_t>(height);


    const uint32_t fileSize =
        54 + pixelDataSize;



    std::ofstream f(
        path,
        std::ios::binary
    );


    if (!f) {

        std::cout
            << "Konnte BMP nicht schreiben\n";

        return;
    }



    auto put16 =
        [&](uint16_t v)
        {
            f.put(static_cast<char>(v & 0xff));
            f.put(static_cast<char>((v >> 8) & 0xff));
        };


    auto put32 =
        [&](uint32_t v)
        {
            f.put(static_cast<char>(v & 0xff));
            f.put(static_cast<char>((v >> 8) & 0xff));
            f.put(static_cast<char>((v >> 16) & 0xff));
            f.put(static_cast<char>((v >> 24) & 0xff));
        };



    // BMP Header

    f.put('B');
    f.put('M');

    put32(fileSize);
    put32(0);
    put32(54);



    // DIB Header

    put32(40);

    put32(
        static_cast<uint32_t>(width)
    );

    // top-down BMP
    put32(
        static_cast<uint32_t>(-height)
    );

    put16(1);
    put16(24);

    put32(0);
    put32(pixelDataSize);

    put32(2835);
    put32(2835);

    put32(0);
    put32(0);



    std::vector<char> padding(
        static_cast<size_t>(paddingBytes),
        0
    );



    for (int y = 0; y < height; y++) {

        const char* row =
            reinterpret_cast<const char*>(
                bgr.data()
            )
            +
            static_cast<size_t>(y)
            *
            rowSizeUnpadded;



        f.write(
            row,
            rowSizeUnpadded
        );


        if (paddingBytes > 0)
            f.write(
                padding.data(),
                paddingBytes
            );
    }
}



}



int main(
    int argc,
    char** argv
) {


    const std::string titleSubstring =
        argc > 1
        ? argv[1]
        : "ScrcpyCapture";


    const int fps =
        argc > 2
        ? std::atoi(argv[2])
        : 30;



    rbe::RingBufferConfig cfg;


    cfg.durationSeconds = 15.0;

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



    capture.start();



    std::this_thread::sleep_for(2s);



    if (!capture.isWindowFound()) {

        std::cout
            << "Fenster nicht gefunden\n";

        capture.stop();

        return 1;
    }



    std::cout
        << "Fenster gefunden\n";



    constexpr int recordSeconds = 15;



    std::cout
        << "Aufnahme laeuft fuer "
        << recordSeconds
        << " Sekunden...\n";



    std::this_thread::sleep_for(
        std::chrono::seconds(recordSeconds)
    );



    std::cout
        << "\nFrames im Ringbuffer: "
        << engine.availableFrames()
        << "\n";



    rbe::PlaybackController playback(
        engine
    );



    //
    // DVR Test
    //

    playback.pause();



    uint64_t live =
        playback.currentSequence();



    std::cout
        << "Live Frame: "
        << live
        << "\n";



    //
    // 5 Sekunden zurueck
    // bei ca. 25 FPS:
    // 125 Frames
    //

    constexpr int framesBack = 125;



    playback.step(
        -framesBack
    );



    uint64_t old =
        playback.currentSequence();



    std::cout
        << "Zurueck gesprungen auf Frame: "
        << old
        << "\n";


    std::cout
        << "Differenz: "
        << live - old
        << " Frames\n";



    auto frame =
        playback.currentFrame();



    if (frame) {


        writeBmp24(
            "playback_minus5sec.bmp",
            frame->meta().width,
            frame->meta().height,
            frame->data()
        );


        std::cout
            << "Gespeichert: playback_minus5sec.bmp\n";


        std::cout
            << "Aufloesung: "
            << frame->meta().width
            << "x"
            << frame->meta().height
            << "\n";


    }
    else {


        std::cout
            << "Kein Frame gefunden\n";

    }



    capture.stop();



    std::cout
        << "Test beendet\n";


    return 0;
}



#else

int main()
{
    return 0;
}

#endif