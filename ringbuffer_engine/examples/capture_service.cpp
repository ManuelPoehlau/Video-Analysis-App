// Kombinierter Capture-Dienst fuer ScrcpyDartTrainer: Live-Ansicht
// (VideoViewer, Hauptthread) + Named-Pipe-Fernsteuerung (Hintergrund-
// Thread) UEBER DIESELBE CaptureSession/RingBufferEngine.
//
// Ersetzt sowohl rbe_scrcpy_camera_viewer.exe als auch
// rbe_capture_ipc_server.exe fuer den echten Trainingsbetrieb - die beiden
// waren als getrennte Prozesse unvereinbar, weil jeder seine eigene
// CaptureSession haette und damit gegeneinander um das Geraet konkurriert
// haette. Als eigenstaendige Demos/Debug-Tools bleiben sie trotzdem
// bestehen.
//
// Kommandos (Named Pipe \\.\pipe\ScrcpyDartTrainerCapture):
//   CONFIGURE key=value key=value ...   - Quelle VOR dem naechsten START setzen
//     source=camera|display  (Default: camera)
//     deviceSerial=<adb-device-id>
//     cameraId=<id>          (z.B. "1"; hat Vorrang vor cameraFacing)
//     cameraFacing=<back|front>
//     cameraSize=<WxH>       (z.B. "1280x720")
//     cameraFps=<fps>        (z.B. 30, 120, 240)
//     cameraHighSpeed=<0|1>
//     maxSize=<px>           (nur display)
//     captureOrientation=<0|90|180|270>
//     bufferSeconds=<s>      (Laenge des Ringpuffers ab dem naechsten START; Default 25,
//                             fuers Face Tracking reicht 1 - spart RAM: 720p ca. 2 GB -> 80 MB)
//     record=<0|1>           (1 = beim naechsten START den rohen H.264-Stream
//                             ohne Re-Encoding als .mkv mitschreiben)
//     recordPath=<pfad>      (Zielpfad der .mkv; darf Leerzeichen enthalten,
//                             muss deshalb der LETZTE Parameter der Zeile sein)
//   START                    - Session mit der zuletzt konfigurierten Quelle starten
//                              (startet ggf. auch die Aufnahme, atomar ab dem
//                              ersten Keyframe)
//   STOP                     - Session stoppen (Viewer-Fenster bleibt offen);
//                              antwortet erst, wenn eine laufende Aufnahme
//                              finalisiert ist
//   STATUS                   - laeuft? wie viele Frames im Puffer?
//   CURRENT_SEQ              - aktuelle Sequenznummer (fuer Marker-Setzen)
//   SET_DELAY_FRAMES <n>     - Live-Anzeige um n Frames verzoegern
//   SET_WINDOW_MODE <normal|maximized|fullscreen>
//   SET_ALWAYS_ON_TOP <0|1>
//
// Aufruf:
//   rbe_capture_service.exe <scrcpy-server-Pfad> <scrcpyVersion>

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <filesystem>
#include <iostream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include <cstdlib>
#include <cctype>

#include "CaptureSession.h"
#include "FrameFeedServer.hpp"
#include "ScrcpyCaptureSink.hpp"
#include "ScrcpyStreamSource.h"
#include "SessionRecorder.h"
#include "VideoViewer.hpp"
#include "rbe/PlaybackController.hpp"
#include "rbe/RingBufferEngine.hpp"

namespace fs = std::filesystem;

namespace {

const wchar_t* kPipeName = L"\\\\.\\pipe\\ScrcpyDartTrainerCapture";

// Gemeinsamer Zustand zwischen Hauptthread (Viewer) und IPC-Thread.
// engine_/sink_ leben fuer die gesamte Prozesslaufzeit (Viewer haengt
// dauerhaft an derselben engine_). session_ wird bei jedem START neu
// gebaut, damit sich die Quelle (Kamera/Display, Aufloesung, ...) pro
// Trainingsstart aendern kann, ohne den Prozess neu zu starten.
struct ServiceState {
    std::wstring adbPathBase;      // Basisverzeichnis fuer adb.exe-Autodetect
    std::wstring serverJarPath;
    std::string scrcpyVersion;

    std::mutex mutex;
    std::unique_ptr<CaptureSession> session;
    std::unique_ptr<ScrcpyCaptureSink> sink;

    // Lebt pro Session (wird bei jedem START neu gebaut, wenn record=1).
    // Muss die Quelle ueberleben - deshalb wird die alte Session in
    // handleStart() explizit VOR dem Recorder abgebaut.
    std::unique_ptr<SessionRecorder> recorder;

    // Zuletzt per CONFIGURE gesetzte Werte, mit sinnvollen Defaults.
    std::string cfgSource = "camera";

    // Explizite ADB-Geraete-ID.
    //
    // Beispiele:
    //   USB:  R58XXXXXXXXXXXX
    //   WLAN: 192.168.3.112:37053
    //
    // Leer = adb verwendet das Standard-/einzige Geraet.
    std::string cfgDeviceSerial;

    std::string cfgCameraId;
    double cfgBufferSeconds = 25.0;
    std::string cfgCameraFacing = "back";
    std::string cfgCameraSize = "1280x720";
    int cfgCameraFps = 30;
    bool cfgCameraHighSpeed = false;
    int cfgMaxSize = 1920;
    int cfgCaptureOrientation = 0;
    bool cfgRecord = false;
    std::string cfgRecordPath;

    rbe::RingBufferEngine* engine = nullptr;
    rbe::PlaybackController* playback = nullptr;
    rbe::VideoViewer* viewer = nullptr;
};

std::vector<std::string> splitWhitespace(const std::string& s) {
    std::istringstream iss(s);
    std::vector<std::string> parts;
    std::string tok;
    while (iss >> tok) parts.push_back(tok);
    return parts;
}

bool splitKeyValue(const std::string& token, std::string& key, std::string& value) {
    auto pos = token.find('=');
    if (pos == std::string::npos) return false;
    key = token.substr(0, pos);
    value = token.substr(pos + 1);
    return true;
}

std::wstring utf8ToWstring(const std::string& s) {
    return std::wstring(s.begin(), s.end()); // ausreichend fuer ASCII-Pfade/IDs hier
}

std::string handleConfigure(ServiceState& state, const std::string& args) {
    // recordPath darf Leerzeichen enthalten (Windows-Pfade) und wird deshalb
    // als "Rest der Zeile ab recordPath=" gelesen - muss also der letzte
    // Parameter sein.
    std::string remainingArgs = args;
    const std::string kRecordPathKey = "recordPath=";

    auto pathPos = remainingArgs.find(kRecordPathKey);
    if (pathPos != std::string::npos) {
        std::string path = remainingArgs.substr(pathPos + kRecordPathKey.size());

        while (!path.empty() &&
               (path.back() == ' ' || path.back() == '\r')) {
            path.pop_back();
        }

        state.cfgRecordPath = path;
        remainingArgs.erase(pathPos);
    }

    for (const auto& token : splitWhitespace(remainingArgs)) {
        std::string key, value;
        if (!splitKeyValue(token, key, value)) continue;

        if (key == "source") {
            state.cfgSource = value;
        }
        else if (key == "deviceSerial") {
            state.cfgDeviceSerial = value;
        }
        else if (key == "cameraId") {
            state.cfgCameraId = value;
        }
        else if (key == "cameraFacing") {
            state.cfgCameraFacing = value;
        }
        else if (key == "cameraSize") {
            state.cfgCameraSize = value;
        }
        else if (key == "cameraFps") {
            state.cfgCameraFps = std::atoi(value.c_str());
        }
        else if (key == "cameraHighSpeed") {
            state.cfgCameraHighSpeed =
                (value == "1" || value == "true");
        }
        else if (key == "maxSize") {
            state.cfgMaxSize = std::atoi(value.c_str());
        }
        else if (key == "captureOrientation") {
            state.cfgCaptureOrientation = std::atoi(value.c_str());
        }
        else if (key == "bufferSeconds") {
            const double seconds = std::atof(value.c_str());
            if (seconds > 0.0) {
                state.cfgBufferSeconds = seconds;
            }
        }
        else if (key == "record") {
            state.cfgRecord =
                (value == "1" || value == "true");
        }
    }

    std::cout << "CONFIGURE: "
              << "source=" << state.cfgSource
              << " deviceSerial=" << state.cfgDeviceSerial
              << "\n";

    return "OK CONFIGURED";
}

std::string handleStart(ServiceState& state) {
    std::lock_guard<std::mutex> lock(state.mutex);

    if (state.session && state.session->isRunning()) {
        return "OK ALREADY_RUNNING";
    }

    ScrcpyStreamSource::Config sourceConfig;

    sourceConfig.serverJarPath = state.serverJarPath;
    sourceConfig.scrcpyVersion = state.scrcpyVersion;
    sourceConfig.adbPath = state.adbPathBase;

    // NEU:
    // Explizites ADB-Geraet an die Scrcpy-Quelle weiterreichen.
    //
    // Leer = bisheriges Verhalten:
    // adb verwendet das einzige/default Geraet.
    sourceConfig.deviceSerial = state.cfgDeviceSerial;

    sourceConfig.captureOrientation = state.cfgCaptureOrientation;

    if (state.cfgSource == "camera") {
        sourceConfig.videoSource = "camera";

        if (!state.cfgCameraId.empty()) {
            sourceConfig.cameraId = state.cfgCameraId;
        }
        else {
            sourceConfig.cameraFacing = state.cfgCameraFacing;
        }

        sourceConfig.cameraSize = state.cfgCameraSize;
        sourceConfig.cameraFps = state.cfgCameraFps;
        sourceConfig.cameraHighSpeed = state.cfgCameraHighSpeed;
        sourceConfig.maxSize = 0;
    }
    else {
        sourceConfig.videoSource = "display";
        sourceConfig.maxSize = state.cfgMaxSize;
    }

    sourceConfig.acceptTimeoutMs = 15000;

    // Neue Session ersetzt eine evtl. vorherige (bereits gestoppte).
    // Dadurch kann sich die Quelle von Start zu Start aendern.
    //
    // Die alte Session zuerst abbauen, weil ihre Quelle noch einen Zeiger
    // auf den alten Recorder (StreamTap) haelt.
    state.session.reset();
    state.recorder.reset();

    auto source =
        std::make_unique<ScrcpyStreamSource>(sourceConfig);

    if (state.cfgRecord && !state.cfgRecordPath.empty()) {
        // Aufnahme startet/stoppt atomar mit der Session:
        // Der Recorder haengt als passiver Byte-Tap VOR dem Decoder
        // an der Quelle und sieht damit garantiert denselben Stream
        // ab dem ersten Keyframe.
        state.recorder =
            std::make_unique<SessionRecorder>(state.cfgRecordPath);

        source->setStreamTap(state.recorder.get());

        std::cout << "Aufnahme konfiguriert: "
                  << state.cfgRecordPath << "\n";
    }

    state.sink =
        std::make_unique<ScrcpyCaptureSink>(*state.engine);

    state.session =
        std::make_unique<CaptureSession>(
            std::move(source),
            *state.sink);

    // WICHTIG:
    // engine_/playback_ leben ueber die gesamte Prozesslaufzeit
    // (nicht pro Session neu angelegt).
    //
    // War der Viewer beim vorherigen STOP noch pausiert, muss die
    // RingBufferEngine fuer den neuen Trainingsstart wieder Frames
    // akzeptieren.
    state.playback->returnToLive();

    // Ringpufferlaenge (bufferSeconds) erst hier anwenden: reconfigure()
    // verwirft den Pufferinhalt, und vor START ist ohnehin keine Session aktiv.
    if (state.engine->config().durationSeconds != state.cfgBufferSeconds) {
        rbe::RingBufferConfig bufferCfg = state.engine->config();
        bufferCfg.durationSeconds = state.cfgBufferSeconds;
        state.engine->reconfigure(bufferCfg);
        std::cout << "Ringpuffer: " << state.cfgBufferSeconds << " s ("
                  << state.engine->capacity() << " Bilder)\n";
    }

    bool ok = state.session->start();

    return ok
        ? "OK STARTED"
        : "ERR START_FAILED";
}

std::string handleStop(ServiceState& state) {
    std::lock_guard<std::mutex> lock(state.mutex);

    if (state.session) {
        // stop() joint den Capture-Thread.
        // Dabei laeuft onStreamEnd() des Recorders durch und die
        // MKV-Datei wird finalisiert.
        state.session->stop();
    }

    std::ostringstream oss;
    oss << "OK STOPPED";

    if (state.recorder) {
        if (state.recorder->failed()) {
            oss << " recordError=1";
        }

        oss << " recordedBytes="
            << state.recorder->bytesWritten();
    }

    return oss.str();
}

std::string handleStatus(ServiceState& state) {
    std::lock_guard<std::mutex> lock(state.mutex);

    bool running =
        state.session && state.session->isRunning();

    std::ostringstream oss;

    oss << "OK "
        << (running ? "RUNNING" : "STOPPED")
        << " frames=" << state.engine->availableFrames()
        << " capacity=" << state.engine->capacity()
        << " latestSeq=" << state.engine->latestSequence();

    if (state.recorder) {
        oss << " recording="
            << ((running && !state.recorder->failed()) ? 1 : 0)
            << " recordedBytes="
            << state.recorder->bytesWritten();
    }

    return oss.str();
}

std::string handleCurrentSeq(ServiceState& state) {
    return "OK " +
           std::to_string(state.engine->latestSequence());
}

std::string handleSetDelayFrames(
    ServiceState& state,
    const std::string& args)
{
    try {
        const uint64_t delayFrames =
            std::stoull(args);

        std::cout
            << "SET_DELAY_FRAMES received: "
            << delayFrames << "\n";

        state.playback->setDelayFrames(delayFrames);

        return "OK DELAY_FRAMES=" +
               std::to_string(delayFrames);
    }
    catch (...) {
        return "ERR INVALID_DELAY_FRAMES";
    }
}

std::string handleSetWindowMode(
    ServiceState& state,
    const std::string& args)
{
    if (args == "normal") {
        state.viewer->setWindowMode(
            rbe::ViewerWindowMode::Normal);
    }
    else if (args == "maximized") {
        state.viewer->setWindowMode(
            rbe::ViewerWindowMode::Maximized);
    }
    else if (args == "fullscreen") {
        state.viewer->setWindowMode(
            rbe::ViewerWindowMode::Fullscreen);
    }
    else {
        return "ERR INVALID_WINDOW_MODE";
    }

    return "OK WINDOW_MODE=" + args;
}

std::string handleSetAlwaysOnTop(
    ServiceState& state,
    const std::string& args)
{
    if (args == "0") {
        state.viewer->setAlwaysOnTop(false);
    }
    else if (args == "1") {
        state.viewer->setAlwaysOnTop(true);
    }
    else {
        return "ERR INVALID_ALWAYS_ON_TOP";
    }

    return "OK ALWAYS_ON_TOP=" + args;
}

std::string handleCommand(
    const std::string& line,
    ServiceState& state)
{
    std::istringstream iss(line);

    std::string cmd;
    iss >> cmd;

    for (auto& c : cmd) {
        c = static_cast<char>(
            std::toupper(
                static_cast<unsigned char>(c)));
    }

    std::string rest;
    std::getline(iss, rest);

    if (!rest.empty() && rest.front() == ' ') {
        rest.erase(0, 1);
    }

    if (cmd == "CONFIGURE") {
        return handleConfigure(state, rest);
    }

    if (cmd == "START") {
        return handleStart(state);
    }

    if (cmd == "STOP") {
        return handleStop(state);
    }

    if (cmd == "STATUS") {
        return handleStatus(state);
    }

    if (cmd == "CURRENT_SEQ") {
        return handleCurrentSeq(state);
    }

    if (cmd == "SET_DELAY_FRAMES") {
        return handleSetDelayFrames(state, rest);
    }

    if (cmd == "SET_WINDOW_MODE") {
        return handleSetWindowMode(state, rest);
    }

    if (cmd == "SET_ALWAYS_ON_TOP") {
        return handleSetAlwaysOnTop(state, rest);
    }

    if (cmd.empty()) {
        return "ERR EMPTY_COMMAND";
    }

    return "ERR UNKNOWN_COMMAND";
}

// Laeuft komplett auf dem Hintergrund-Thread:
// nimmt Verbindungen entgegen, verarbeitet Kommandos,
// bis der Prozess beendet wird.
void ipcThreadMain(ServiceState* state) {
    while (true) {
        HANDLE pipe = CreateNamedPipeW(
            kPipeName,
            PIPE_ACCESS_DUPLEX,
            PIPE_TYPE_MESSAGE |
            PIPE_READMODE_MESSAGE |
            PIPE_WAIT,
            1,
            4096,
            4096,
            0,
            nullptr);

        if (pipe == INVALID_HANDLE_VALUE) {
            std::cerr
                << "CreateNamedPipeW fehlgeschlagen: "
                << GetLastError() << "\n";
            return;
        }

        BOOL connected =
            ConnectNamedPipe(pipe, nullptr)
                ? TRUE
                : (GetLastError() == ERROR_PIPE_CONNECTED);

        if (!connected) {
            CloseHandle(pipe);
            continue;
        }

        std::cout << "AHK verbunden.\n";

        std::string buffer;
        char chunk[512];
        bool clientAlive = true;

        while (clientAlive) {
            DWORD bytesRead = 0;

            BOOL ok = ReadFile(
                pipe,
                chunk,
                sizeof(chunk),
                &bytesRead,
                nullptr);

            if (!ok || bytesRead == 0) {
                clientAlive = false;
                break;
            }

            buffer.append(chunk, bytesRead);

            size_t pos;

            while ((pos = buffer.find('\n'))
                   != std::string::npos) {

                std::string line =
                    buffer.substr(0, pos);

                buffer.erase(0, pos + 1);

                if (!line.empty() &&
                    line.back() == '\r') {
                    line.pop_back();
                }

                std::string response =
                    handleCommand(line, *state) + "\n";

                DWORD written = 0;

                WriteFile(
                    pipe,
                    response.data(),
                    static_cast<DWORD>(
                        response.size()),
                    &written,
                    nullptr);
            }
        }

        std::cout << "AHK getrennt.\n";

        DisconnectNamedPipe(pipe);
        CloseHandle(pipe);
    }
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr
            << "Aufruf: rbe_capture_service.exe "
               "<scrcpy-server-Pfad> <scrcpyVersion>\n";
        return 1;
    }

    std::string serverJarPathUtf8 = argv[1];

    ServiceState state;

    state.serverJarPath =
        utf8ToWstring(serverJarPathUtf8);

    state.scrcpyVersion = argv[2];

    {
        fs::path serverPath(serverJarPathUtf8);
        fs::path candidateAdb =
            serverPath.parent_path() / "adb.exe";

        std::error_code ec;

        if (fs::exists(candidateAdb, ec)) {
            state.adbPathBase =
                candidateAdb.wstring();

            std::cout
                << "adb.exe gefunden: "
                << candidateAdb.string()
                << "\n";
        }
        else {
            std::cout
                << "adb.exe nicht neben scrcpy-server gefunden, "
                   "versuche 'adb.exe' ueber PATH...\n";
        }
    }

    rbe::RingBufferConfig cfg;

    cfg.durationSeconds = state.cfgBufferSeconds; // per CONFIGURE bufferSeconds= aenderbar
    cfg.maxExpectedFps = 30;

    rbe::RingBufferEngine engine(cfg);

    state.engine = &engine;

    std::wcout
        << L"Capture-Service bereit. Pipe: "
        << kPipeName << L"\n";

    rbe::PlaybackController playback(engine);
    state.playback = &playback;

    rbe::VideoViewer viewer(
        playback,
        "Scrcpy Dart Trainer - Live",
        60);

    state.viewer = &viewer;

    std::cout
        << "Kommandos: CONFIGURE, START, STOP, STATUS, "
           "CURRENT_SEQ, SET_DELAY_FRAMES, SET_WINDOW_MODE, "
           "SET_ALWAYS_ON_TOP\n";

    // Bild-Pipe fuer lokale Konsumenten (MediaPipe-Experiment in Mirai-Bastel).
    // Lebt wie der IPC-Thread bis zum Prozessende (bewusst nie geloescht).
    auto* frameFeed = new FrameFeedServer();
    engine.addObserver(frameFeed);
    frameFeed->start();
    std::wcout << L"Bild-Pipe bereit: " << FrameFeedServer::kPipeName << L"\n";

    std::thread ipcThread(
        ipcThreadMain,
        &state);

    ipcThread.detach();

    std::cout
        << "Viewer: Space=Pause/Live, "
           "Links/Rechts=Step, "
           "Shift+Links/Rechts=grosser Sprung, "
           "Esc=Ende\n";

    viewer.show();

    {
        std::lock_guard<std::mutex> lock(
            state.mutex);

        if (state.session) {
            state.session->stop();
        }
    }
    engine.removeObserver(frameFeed);

    std::cout
        << "Viewer geschlossen, Capture gestoppt.\n";

    return 0;
}

#else

int main() {
    return 0;
}

#endif