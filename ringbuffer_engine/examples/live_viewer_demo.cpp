// Demo: verdrahtet WindowCaptureSource (scrcpy-Fenster) -> RingBufferEngine
// -> PlaybackController -> VideoViewer zu einem ersten funktionierenden
// Live-Bild. Noch keine Bedienung (Pause/Step) im Viewer - playback bleibt
// im Live-Modus, das ist der naechste Schritt.
//
// Aufruf:
//   live_viewer_demo.exe ["Titel-Teilstring"] [fps]

#ifdef _WIN32

#include <cstdlib>
#include <string>

#include "VideoViewer.hpp"
#include "WindowCaptureSource.hpp"
#include "rbe/PlaybackController.hpp"
#include "rbe/RingBufferEngine.hpp"

int main(int argc, char** argv) {
    const std::string titleSubstring = argc > 1 ? argv[1] : "ScrcpyCapture";
    const int fps = argc > 2 ? std::atoi(argv[2]) : 30;

    rbe::RingBufferConfig cfg;
    cfg.durationSeconds = 15.0;
    cfg.maxExpectedFps = fps;
    rbe::RingBufferEngine engine(cfg);

    WindowCaptureSource capture(engine, fps, titleSubstring);
    capture.start();

    rbe::PlaybackController playback(engine);
    // Bleibt automatisch im Live-Modus, bis spaeter Pause/Step eingebaut wird.

    rbe::VideoViewer viewer(playback, "RingBuffer Live Viewer", 60);
    viewer.show();  // blockiert bis das Fenster geschlossen wird

    capture.stop();
    return 0;
}

#else
int main() {
    return 0;  // Windows-spezifische Demo
}
#endif
