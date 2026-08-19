// Stresstest-Programm fuer die Ringpuffer-Engine.
//
// Aufruf:
//   rbe_stress_test test1 [sekunden]   Test 1: 30fps lange laufen lassen,
//                                      dann Pause / 500 zurueck / 500 vor / Live
//   rbe_stress_test test2 [sekunden]   Test 2: 120fps Last, CPU/RAM beobachten
//   rbe_stress_test test3              Test 3: Puffer bewusst ueberlaufen lassen
//   rbe_stress_test all                alle drei nacheinander (mit kurzen Laufzeiten)
//
// Fuer echte Aussagekraft (wie im Testplan beschrieben) test1/test2 mit
// laengerer Laufzeit aufrufen, z.B.:
//   rbe_stress_test test1 300     (5 Minuten)
//   rbe_stress_test test2 60      (1 Minute bei 120fps, dabei Task-Manager beobachten)

#include <chrono>
#include <cstdlib>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <string>
#include <thread>

#if defined(_WIN32)
    #include <windows.h>
    #include <psapi.h>
#else
    #include <fstream>
    #include <sstream>
#endif

#include "FakeCameraSource.hpp"
#include "rbe/PlaybackController.hpp"
#include "rbe/RingBufferEngine.hpp"

using namespace std::chrono_literals;

namespace {

int failCount = 0;

void check(bool condition, const std::string& description) {
    if (condition) {
        std::cout << "  [OK]   " << description << "\n";
    } else {
        std::cout << "  [FAIL] " << description << "\n";
        ++failCount;
    }
}

// Grobe, plattformunabhaengige Ressourcen-Schaetzung.
// residentMB: exakt (ueber /proc bzw. WinAPI).
// cpuPercentApprox: Prozessorzeit/Wandzeit, NICHT durch Kernanzahl geteilt -
// dient nur als grober Trend, fuer exakte Werte bitte Task-Manager/htop parallel beobachten.
struct ResourceSample {
    double residentMB = 0.0;
};

ResourceSample sampleResources() {
    ResourceSample s;
#if defined(_WIN32)
    // Unter MSYS2/MinGW: Link mit -lpsapi
    PROCESS_MEMORY_COUNTERS pmc;
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        s.residentMB = static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
    }
#else
    std::ifstream statusFile("/proc/self/status");
    std::string line;
    while (std::getline(statusFile, line)) {
        if (line.rfind("VmRSS:", 0) == 0) {
            std::istringstream iss(line.substr(6));
            double kb = 0.0;
            iss >> kb;
            s.residentMB = kb / 1024.0;
            break;
        }
    }
#endif
    return s;
}

void printHeader(const std::string& title) {
    std::cout << "\n=== " << title << " ===\n";
}

} // namespace

// --- Test 1: Scrub-Verhalten nach langer Laufzeit --------------------
void runTest1(double seconds) {
    printHeader("Test 1: 30 FPS, " + std::to_string(static_cast<int>(seconds)) +
                "s laufen lassen, dann Pause/500 zurueck/500 vor/Live");

    rbe::RingBufferConfig cfg;
    cfg.durationSeconds = 15.0;
    cfg.maxExpectedFps = 30;
    rbe::RingBufferEngine engine(cfg);
    std::cout << "Kapazitaet: " << engine.capacity() << " Frames\n";

    FakeCameraSource camera(engine, 30);
    camera.start();
    std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<long>(seconds * 1000)));

    rbe::PlaybackController playback(engine);

    const uint64_t liveBefore = engine.latestSequence();
    playback.pause();
    check(playback.currentSequence() == liveBefore, "Pause haelt am zuletzt bekannten Live-Frame");

    playback.step(-500);
    const uint64_t afterBack = playback.currentSequence();
    const uint64_t oldest = engine.oldestAvailableSequence();
    check(afterBack >= oldest, "Nach 500 zurueck: Sequenz nicht unterhalb des Pufferanfangs");
    check(afterBack <= liveBefore, "Nach 500 zurueck: Sequenz kleiner/gleich vorheriger Position");
    auto frameBack = playback.currentFrame();
    check(frameBack.has_value() && frameBack->meta().sequence == afterBack,
          "Nach 500 zurueck: currentFrame() liefert gueltigen, passenden Frame");

    playback.step(500);
    const uint64_t afterForward = playback.currentSequence();
    check(afterForward <= engine.latestSequence(), "Nach 500 vor: Sequenz nicht in der Zukunft");
    check(afterForward >= afterBack, "Nach 500 vor: Sequenz ist wieder groesser als vorher");
    auto frameFwd = playback.currentFrame();
    check(frameFwd.has_value() && frameFwd->meta().sequence == afterForward,
          "Nach 500 vor: currentFrame() liefert gueltigen, passenden Frame");

    playback.returnToLive();
    check(playback.mode() == rbe::PlaybackMode::Live, "returnToLive() setzt Modus auf Live");
    auto liveFrame = playback.currentFrame();
    check(liveFrame.has_value(), "Live-Frame nach Rueckkehr vorhanden");

    check(engine.availableFrames() <= engine.capacity(),
          "Anzahl verfuegbarer Frames ueberschreitet nie die Kapazitaet");

    camera.stop();
    std::cout << "Produzierte Frames gesamt: " << camera.framesProduced() << "\n";
}

// --- Test 2: Last bei 120 FPS -----------------------------------------
void runTest2(double seconds) {
    printHeader("Test 2: 120 FPS Last ueber " + std::to_string(static_cast<int>(seconds)) + "s");

    rbe::RingBufferConfig cfg;
    cfg.durationSeconds = 15.0;
    cfg.maxExpectedFps = 120;
    rbe::RingBufferEngine engine(cfg);
    std::cout << "Kapazitaet: " << engine.capacity() << " Frames\n";
    std::cout << "Watch Task-Manager/htop parallel fuer exakte CPU%.\n";

    FakeCameraSource camera(engine, 120);
    const auto wallStart = std::chrono::steady_clock::now();
    const std::clock_t cpuStart = std::clock();

    camera.start();

    const int totalSteps = std::max(1, static_cast<int>(seconds));
    for (int i = 0; i < totalSteps; ++i) {
        std::this_thread::sleep_for(1s);
        auto res = sampleResources();
        const double elapsed = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - wallStart).count();
        const double achievedFps = camera.framesProduced() / elapsed;
        std::cout << "  t=" << (i + 1) << "s  produziert=" << camera.framesProduced()
                  << "  ~fps=" << std::fixed << std::setprecision(1) << achievedFps
                  << "  RSS=" << std::setprecision(1) << res.residentMB << "MB\n";
    }

    camera.stop();
    const auto wallEnd = std::chrono::steady_clock::now();
    const std::clock_t cpuEnd = std::clock();

    const double wallSeconds = std::chrono::duration<double>(wallEnd - wallStart).count();
    const double achievedFps = camera.framesProduced() / wallSeconds;

    std::cout << "Gesamt: " << camera.framesProduced() << " Frames in " << wallSeconds
              << "s (~" << achievedFps << " fps)\n";
#if defined(_WIN32)
    (void)cpuStart; (void)cpuEnd;  // unter Windows nicht aussagekraeftig, siehe Hinweis
    std::cout << "Hinweis: std::clock() misst unter Windows reale Zeit statt echter "
                 "CPU-Zeit - fuer verlaessliche CPU% bitte den Task-Manager parallel "
                 "beobachten.\n";
#else
    const double cpuSeconds = static_cast<double>(cpuEnd - cpuStart) / CLOCKS_PER_SEC;
    std::cout << "Grobe CPU-Prozessorzeit (alle Threads summiert): " << cpuSeconds
              << "s bei " << wallSeconds << "s Wandzeit (Richtwert, kein Ersatz fuer htop)\n";
#endif

    check(achievedFps > 100.0, "Erreichte FPS nahe genug an 120 (>100)");
    check(engine.availableFrames() <= engine.capacity(), "Puffer bleibt innerhalb der Kapazitaet");
}

// --- Test 3: bewusster Ueberlauf ---------------------------------------
void runTest3() {
    printHeader("Test 3: Puffer bewusst ueberlaufen lassen (Kapazitaet 600, 5000 Frames)");

    rbe::RingBufferConfig cfg;
    cfg.durationSeconds = 10.0;
    cfg.maxExpectedFps = 60;  // 10 * 60 = 600 Slots
    rbe::RingBufferEngine engine(cfg);
    check(engine.capacity() == 600, "Kapazitaet ist wie erwartet 600");

    FakeCameraSource camera(engine, /*fps=*/0);  // fps=0 -> pushBurst() ohne Wartezeit nutzen
    camera.pushBurst(5000);

    check(engine.latestSequence() == 5000, "Neueste Sequenz ist 5000");
    check(!engine.frameAt(1).has_value(), "Frame 1 ist nicht mehr verfuegbar (ueberschrieben)");
    check(!engine.frameAt(4400).has_value(), "Frame 4400 ist nicht mehr verfuegbar (gerade eben ueberschrieben)");
    check(engine.oldestAvailableSequence() == 4401, "Aeltester verfuegbarer Frame ist 4401");
    check(engine.frameAt(4401).has_value(), "Frame 4401 ist verfuegbar (aeltester im Puffer)");
    check(engine.frameAt(5000).has_value(), "Frame 5000 (neuester) ist verfuegbar");

    auto f4401 = engine.frameAt(4401);
    check(f4401.has_value() && f4401->meta().sequence == 4401,
          "Frame 4401 traegt auch tatsaechlich die Sequenznummer 4401 in seinen Metadaten");

    check(engine.availableFrames() == 600, "Verfuegbare Frame-Anzahl entspricht exakt der Kapazitaet");
}

int main(int argc, char** argv) {
    std::string mode = argc > 1 ? argv[1] : "all";
    double seconds = argc > 2 ? std::atof(argv[2]) : -1.0;

    if (mode == "test1") {
        runTest1(seconds > 0 ? seconds : 300.0);
    } else if (mode == "test2") {
        runTest2(seconds > 0 ? seconds : 60.0);
    } else if (mode == "test3") {
        runTest3();
    } else if (mode == "all") {
        runTest1(seconds > 0 ? seconds : 10.0);   // kurz zur schnellen Verifikation
        runTest2(seconds > 0 ? seconds : 5.0);    // kurz zur schnellen Verifikation
        runTest3();
    } else {
        std::cout << "Unbekannter Modus: " << mode << " (erlaubt: test1, test2, test3, all)\n";
        return 2;
    }

    std::cout << "\n=== Zusammenfassung: " << (failCount == 0 ? "ALLE TESTS OK" :
                 std::to_string(failCount) + " FEHLGESCHLAGEN") << " ===\n";
    return failCount == 0 ? 0 : 1;
}
