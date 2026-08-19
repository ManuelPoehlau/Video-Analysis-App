// Verifiziert NUR den Transport (Schritt 2), keine Decodierung.
//
// Aufruf:
//   dump_raw_stream.exe <scrcpy-server-Pfad> <scrcpyVersion> [Sekunden] [adb-Pfad]
//
// Beispiel:
//   dump_raw_stream.exe "C:\Tools\scrcpy\scrcpy-server" 3.3.3 5
//   dump_raw_stream.exe "C:\Tools\scrcpy\scrcpy-server" 3.3.3 5 "C:\platform-tools\adb.exe"
//
// Wird kein adb-Pfad angegeben, wird zuerst neben der scrcpy-server-Datei
// nach adb.exe gesucht (Normalfall bei einer scrcpy-Installation), sonst
// auf "adb.exe" (PATH-Suche durch CreateProcess) zurueckgefallen.
//
// Ergebnis: raw_dump.h264 im aktuellen Verzeichnis.
// Pruefen mit:  ffplay raw_dump.h264
#include <iostream>
#include <fstream>
#include <chrono>
#include <filesystem>
#include "AdbTransport.h"

namespace fs = std::filesystem;

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "Aufruf: dump_raw_stream.exe <scrcpy-server-Pfad> <scrcpyVersion> "
                     "[Sekunden] [adb-Pfad]\n";
        return 1;
    }

    AdbTransport::Config config;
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

    AdbTransport transport(config);

    std::string error;
    std::cout << "Verbinde (push + forward + Serverstart)...\n";
    if (!transport.connect(error)) {
        std::cerr << "Fehler: " << error << "\n";
        std::cerr << "Tipp: adb-Pfad als 4. Argument explizit angeben, falls "
                     "adb.exe woanders liegt.\n";
        return 1;
    }
    std::cout << "Verbunden. Nehme " << seconds << "s Rohstream auf...\n";

    std::ofstream out("raw_dump.h264", std::ios::binary);
    uint8_t buffer[64 * 1024];
    size_t totalBytes = 0;
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);

    while (std::chrono::steady_clock::now() < deadline) {
        int n = transport.read(buffer, sizeof(buffer));
        if (n < 0) {
            std::cerr << "Lesefehler: " << transport.lastError() << "\n";
            break;
        }
        if (n == 0) {
            std::cerr << "Verbindung von der Gegenstelle geschlossen.\n";
            std::cerr << "-> Pruefe scrcpy_server.log (im aktuellen Verzeichnis) auf "
                         "Fehler des Server-Prozesses (Java-Stacktrace, "
                         "Versions-Mismatch, fehlende Rechte).\n";
            break;
        }
        out.write(reinterpret_cast<char*>(buffer), n);
        totalBytes += n;
    }

    out.close();
    transport.disconnect();

    std::cout << totalBytes << " Bytes nach raw_dump.h264 geschrieben.\n";
    std::cout << "Pruefen mit: ffplay raw_dump.h264\n";
    return 0;
}
