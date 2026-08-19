// Einfaches Einstiegsbeispiel - siehe stress_test.cpp fuer die harten Tests.

#include <chrono>
#include <iostream>
#include <thread>

#include "FakeCameraSource.hpp"
#include "rbe/PlaybackController.hpp"
#include "rbe/RingBufferEngine.hpp"

using namespace std::chrono_literals;

int main() {
    rbe::RingBufferConfig cfg;
    cfg.durationSeconds = 10.0;
    cfg.maxExpectedFps = 60;

    rbe::RingBufferEngine engine(cfg);
    std::cout << "Ringpuffer-Kapazitaet: " << engine.capacity() << " Frames\n";

    FakeCameraSource camera(engine, /*fps=*/60);
    camera.start();

    std::this_thread::sleep_for(2s);

    rbe::PlaybackController playback(engine);

    playback.pause();
    std::cout << "Pausiert bei Sequenz " << playback.currentSequence() << "\n";

    playback.step(-30);
    std::cout << "Nach 30 Frames zurueck: Sequenz " << playback.currentSequence()
              << " (verfuegbar: " << engine.availableFrames() << " Frames im Puffer)\n";

    playback.step(5);
    std::cout << "Nach 5 Frames vor: Sequenz " << playback.currentSequence() << "\n";

    playback.returnToLive();
    std::cout << "Zurueck zu Live: Sequenz " << playback.currentSequence() << "\n";

    camera.stop();
    return 0;
}
