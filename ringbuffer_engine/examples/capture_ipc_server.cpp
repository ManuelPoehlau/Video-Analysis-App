// Capture-IPC-Server: bindet VideoCaptureSource/RingBufferEngine per Named
// Pipe an ScrcpyDartTrainer (AHK) an - gleiches Transportmuster wie die
// bestehende mpv-IPC-Anbindung dort.
//
// Schritt 1 (dieser Stand): nur lesende Kommandos, kein Encoder noetig.
//   START                          - Capture starten
//   STOP                           - Capture stoppen
//   STATUS                         - laeuft? wie viele Frames im Puffer?
//   CURRENT_SEQ                    - aktuelle Sequenznummer (fuer Marker-Setzen)
// DUMP_CLIP folgt in Schritt 3, sobald der H264Encoder (Schritt 2) steht.
//
// Aufruf:
//   capture_ipc_server.exe <scrcpy-server-Pfad> <scrcpyVersion>

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <filesystem>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>

#include "CaptureSession.h"
#include "ScrcpyCaptureSink.hpp"
#include "ScrcpyStreamSource.h"
#include "rbe/RingBufferEngine.hpp"

namespace fs = std::filesystem;

namespace {

const wchar_t* kPipeName = L"\\\\.\\pipe\\ScrcpyDartTrainerCapture";

// Ein Kommando (eine Zeile) verarbeiten, Antwort (ohne Zeilenumbruch) liefern.
// Format: "OK <daten>" bei Erfolg, "ERR <grund>" bei Fehler - bewusst simpler
// Text statt JSON, da beide Enden (AHK + dieser Server) selbst geschrieben
// werden und volle Kontrolle ueber das Format besteht.
std::string handleCommand(const std::string& line, CaptureSession& session,
                           rbe::RingBufferEngine& engine) {
    std::istringstream iss(line);
    std::string cmd;
    iss >> cmd;
    for (auto& c : cmd) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));

    if (cmd == "START") {
        if (session.isRunning()) return "OK ALREADY_RUNNING";
        return session.start() ? "OK STARTED" : "ERR START_FAILED";
    }
    if (cmd == "STOP") {
        session.stop();
        return "OK STOPPED";
    }
    if (cmd == "STATUS") {
        std::ostringstream oss;
        oss << "OK " << (session.isRunning() ? "RUNNING" : "STOPPED")
            << " frames=" << engine.availableFrames()
            << " capacity=" << engine.capacity()
            << " latestSeq=" << engine.latestSequence();
        return oss.str();
    }
    if (cmd == "CURRENT_SEQ") {
        return "OK " + std::to_string(engine.latestSequence());
    }
    if (cmd.empty()) {
        return "ERR EMPTY_COMMAND";
    }
    return "ERR UNKNOWN_COMMAND";
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "Aufruf: capture_ipc_server.exe <scrcpy-server-Pfad> <scrcpyVersion>\n";
        return 1;
    }

    std::string serverJarPathUtf8 = argv[1];
    std::string scrcpyVersion = argv[2];

    rbe::RingBufferConfig cfg;
    cfg.durationSeconds = 10.0;
    cfg.maxExpectedFps = 60;
    rbe::RingBufferEngine engine(cfg);

    ScrcpyCaptureSink sink(engine);

    ScrcpyStreamSource::Config sourceConfig;
    sourceConfig.serverJarPath = std::wstring(serverJarPathUtf8.begin(), serverJarPathUtf8.end());
    sourceConfig.scrcpyVersion = scrcpyVersion;

    // adb.exe im selben Ordner wie scrcpy-server suchen (Normalfall) - siehe
    // gleiche Logik in main_smoketest.cpp / scrcpy_ringbuffer_demo.cpp.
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

    std::wcout << L"Capture-IPC-Server bereit. Pipe: " << kPipeName << L"\n";
    std::cout << "Kommandos: START, STOP, STATUS, CURRENT_SEQ\n";
    std::cout << "Warte auf Verbindung von AHK...\n";

    while (true) {
        HANDLE pipe = CreateNamedPipeW(
            kPipeName,
            PIPE_ACCESS_DUPLEX,
            PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT,
            1,      // nur ein Client gleichzeitig (AHK)
            4096, 4096,
            0,
            nullptr);

        if (pipe == INVALID_HANDLE_VALUE) {
            std::cerr << "CreateNamedPipeW fehlgeschlagen: " << GetLastError() << "\n";
            break;
        }

        BOOL connected = ConnectNamedPipe(pipe, nullptr)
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
            BOOL ok = ReadFile(pipe, chunk, sizeof(chunk), &bytesRead, nullptr);
            if (!ok || bytesRead == 0) {
                clientAlive = false;
                break;
            }
            buffer.append(chunk, bytesRead);

            size_t pos;
            while ((pos = buffer.find('\n')) != std::string::npos) {
                std::string line = buffer.substr(0, pos);
                buffer.erase(0, pos + 1);
                if (!line.empty() && line.back() == '\r') line.pop_back();

                std::string response = handleCommand(line, session, engine);
                response += "\n";

                DWORD written = 0;
                WriteFile(pipe, response.data(), static_cast<DWORD>(response.size()),
                          &written, nullptr);
            }
        }

        std::cout << "AHK getrennt.\n";
        DisconnectNamedPipe(pipe);
        CloseHandle(pipe);
    }

    session.stop();
    return 0;
}

#else

int main() {
    return 0;
}

#endif
