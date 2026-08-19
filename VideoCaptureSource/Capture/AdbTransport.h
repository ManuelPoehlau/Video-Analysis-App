#pragma once

#include <cstdint>
#include <string>
#include <mutex>

#ifdef _WIN32
  #include <winsock2.h>
  #include <ws2tcpip.h>
  #include <windows.h>
#endif

// Kapselt ausschliesslich Transport: adb push, Reverse-Tunnel, Serverstart im
// scrcpy-Standalone-Modus (raw_stream=true, kein SDL/Display-Client), TCP-
// Verbindung. Kennt kein H.264/FFmpeg, liefert nur rohe Bytes.
//
// Netzwerkrichtung bewusst wie der offizielle scrcpy-Client (Default-Modus):
// WIR oeffnen zuerst einen lokalen Listen-Socket und "adb reverse", DANACH
// starten wir den Server, der sich zu UNS verbindet (nicht umgekehrt).
// Laut scrcpy-Doku (doc/develop.md, Abschnitt "Connection") ist genau das
// der Grund fuer den Default-Modus: "This role inversion guarantees that
// the connection will not fail due to race conditions without polling."
// Der fruehere connect()-Retry-Ansatz (adb forward + wir verbinden) ist der
// in der Doku selbst als "fallback" bezeichnete, race-anfaellige Modus.
//
// Voraussetzung: adb.exe im PATH oder per Config.adbPath angegeben, sowie
// eine lokale scrcpy-server-Datei, deren Versionsstring exakt zu
// Config.scrcpyVersion passt (liegt bei einer normalen scrcpy-Installation
// neben scrcpy.exe, Dateiname "scrcpy-server", ohne Endung).
class AdbTransport {
public:
    struct Config {
        std::wstring adbPath = L"adb.exe";
        std::wstring serverJarPath;      // lokaler Pfad zur scrcpy-server-Datei
        std::string deviceSerial;        // leer = einziges/Default-Geraet
        std::string scrcpyVersion;       // muss exakt zur server-Datei passen, z.B. "3.3.3"
        uint16_t localPort = 27183;
        int maxSize = 1920;              // nur video_source=display; 0 = weglassen
        int acceptTimeoutMs = 10000;     // Wartezeit auf Verbindung vom Geraet (app_process-Kaltstart)

        // Videoquelle: "display" (Screen) oder "camera" (Geraetekamera, Android 12+).
        // Kamera-Optionen greifen nur bei videoSource == "camera".
        std::string videoSource = "display";
        std::string cameraId;            // leer = Auto; sonst z.B. "0" (--list-cameras)
        std::string cameraFacing;        // "front" | "back" | "external", leer = Auto
        std::string cameraSize;          // z.B. "1280x720", leer = Server-Default
        int cameraFps = 0;               // 0 = Android-Default (meist 30)
        bool cameraHighSpeed = false;    // High-Speed-Modus (eingeschraenkte Aufloesungen)
        int captureOrientation = 0;      // 0 = unveraendert, 90 = im Server im Uhrzeigersinn drehen
    };

    explicit AdbTransport(Config config);
    ~AdbTransport();

    AdbTransport(const AdbTransport&) = delete;
    AdbTransport& operator=(const AdbTransport&) = delete;

    // Fuehrt push, adb reverse und Serverstart aus, wartet dann per accept()
    // auf die eingehende Verbindung vom Geraet (mit Timeout).
    bool connect(std::string& errorOut);

    // Entfernt den Reverse-Tunnel, beendet den auf dem Geraet gestarteten
    // Serverprozess (soweit moeglich) und schliesst die Sockets.
    void disconnect();

    // Liest bis zu maxBytes in buffer. Blockierend.
    // > 0: Anzahl gelesener Bytes
    // 0: Gegenstelle hat sauber geschlossen
    // -1: Fehler (siehe lastError())
    int read(uint8_t* buffer, int maxBytes);

    // Thread-sicher aus einem ANDEREN Thread aufrufbar, um ein aktuell
    // blockierendes read() abzubrechen (z.B. beim Stoppen der Quelle).
    // Schliesst den Socket; ein danach laufendes read() liefert -1.
    void interrupt();

    bool isConnected() const { return connected_; }
    const std::string& lastError() const { return lastError_; }

private:
    bool runAdbBlocking(const std::wstring& argsLine, std::string& errorOut,
                         std::string* stdoutOut = nullptr);
    bool startAdbShellDetached(const std::wstring& argsLine, std::string& errorOut);
    void cleanupStaleServer();
    bool pushServer(std::string& errorOut);
    bool setupReverseTunnel(std::string& errorOut);
    void removeReverseTunnel();
    bool startServerProcess(std::string& errorOut);
    bool openListenSocket(std::string& errorOut);
    bool acceptClient(std::string& errorOut);

    Config config_;
    std::string lastError_;
    bool connected_ = false;

#ifdef _WIN32
    SOCKET listenSocket_ = INVALID_SOCKET;
    SOCKET socket_ = INVALID_SOCKET;       // akzeptierte Client-Verbindung, ueber die gelesen wird
    std::mutex socketMutex_;               // schuetzt socket_ bei interrupt() aus anderem Thread
    bool wsaInitialized_ = false;
    PROCESS_INFORMATION serverProcess_{};
    bool serverProcessValid_ = false;
#endif
};
