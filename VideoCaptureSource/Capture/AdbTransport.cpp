#include "AdbTransport.h"

#include <vector>
#include <thread>
#include <chrono>

#pragma comment(lib, "ws2_32.lib")

namespace {

std::wstring toWide(const std::string& s) {
    if (s.empty()) return L"";
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring result(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), result.data(), len);
    return result;
}

// Minimalistisches Quoting: reicht fuer Pfade mit Leerzeichen, keine
// eingebetteten Anfuehrungszeichen erwartet (Pfade zu adb/scrcpy-server).
std::wstring quoteArg(const std::wstring& arg) {
    if (arg.find(L' ') == std::wstring::npos) {
        return arg;
    }
    return L"\"" + arg + L"\"";
}

} // namespace

AdbTransport::AdbTransport(Config config) : config_(std::move(config)) {
    WSADATA wsaData;
    wsaInitialized_ = (WSAStartup(MAKEWORD(2, 2), &wsaData) == 0);
}

AdbTransport::~AdbTransport() {
    disconnect();
    if (wsaInitialized_) {
        WSACleanup();
    }
}

bool AdbTransport::runAdbBlocking(const std::wstring& argsLine, std::string& errorOut,
                                   std::string* stdoutOut) {
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE readPipe = nullptr, writePipe = nullptr;
    if (!CreatePipe(&readPipe, &writePipe, &sa, 0)) {
        errorOut = "CreatePipe fehlgeschlagen";
        return false;
    }
    SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = writePipe;
    si.hStdError = writePipe;

    PROCESS_INFORMATION pi{};
    std::wstring cmdLine = quoteArg(config_.adbPath) + L" " + argsLine;
    std::vector<wchar_t> mutableCmd(cmdLine.begin(), cmdLine.end());
    mutableCmd.push_back(L'\0');

    BOOL ok = CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, TRUE,
                              CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(writePipe);

    if (!ok) {
        CloseHandle(readPipe);
        errorOut = "adb konnte nicht gestartet werden (adbPath pruefen)";
        return false;
    }

    std::string output;
    char buf[512];
    DWORD read = 0;
    while (ReadFile(readPipe, buf, sizeof(buf), &read, nullptr) && read > 0) {
        output.append(buf, read);
    }
    CloseHandle(readPipe);

    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);

    if (stdoutOut) *stdoutOut = output;

    if (exitCode != 0) {
        errorOut = "adb-Befehl fehlgeschlagen (exit " + std::to_string(exitCode) + "): " + output;
        return false;
    }
    return true;
}

bool AdbTransport::startAdbShellDetached(const std::wstring& argsLine, std::string& errorOut) {
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    // Direkt ins eigene Konsolenfenster schreiben (wie beim manuellen Test),
    // damit Server-Ausgaben (INFO/DEBUG, Exceptions) live sichtbar sind.
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

    std::wstring cmdLine = quoteArg(config_.adbPath) + L" " + argsLine;
    std::vector<wchar_t> mutableCmd(cmdLine.begin(), cmdLine.end());
    mutableCmd.push_back(L'\0');

    BOOL ok = CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, TRUE,
                              0, nullptr, nullptr, &si, &serverProcess_);
    if (!ok) {
        errorOut = "adb shell (Serverstart) konnte nicht gestartet werden";
        return false;
    }
    serverProcessValid_ = true;
    // Bewusst kein WaitForSingleObject: der Serverprozess laeuft auf dem
    // Geraet und haelt "adb shell" offen, solange die Verbindung steht.
    return true;
}

void AdbTransport::cleanupStaleServer() {
    // Best effort: TerminateProcess auf den lokalen "adb shell"-Client
    // beendet nicht zuverlaessig den Serverprozess auf dem Geraet (Zombie
    // kann den Abstract-Socket-Namen blockieren). Deshalb vor jedem Start
    // aktiv aufraeumen. pkill -f matcht am Kommandozeilen-String,
    // "scrcpy-server.jar" ist Teil des CLASSPATH-Arguments und damit
    // eindeutig genug.
    std::wstring args = L"";
    if (!config_.deviceSerial.empty()) {
        args += L"-s " + quoteArg(toWide(config_.deviceSerial)) + L" ";
    }
    args += L"shell pkill -f scrcpy-server.jar";
    std::string ignored;
    runAdbBlocking(args, ignored); // Fehler bewusst ignoriert (evtl. kein pkill, evtl. nichts zu killen)
}

bool AdbTransport::pushServer(std::string& errorOut) {
    std::wstring args = L"";
    if (!config_.deviceSerial.empty()) {
        args += L"-s " + quoteArg(toWide(config_.deviceSerial)) + L" ";
    }
    args += L"push " + quoteArg(config_.serverJarPath) +
            L" /data/local/tmp/scrcpy-server.jar";
    return runAdbBlocking(args, errorOut);
}

bool AdbTransport::setupReverseTunnel(std::string& errorOut) {
    // Reihenfolge bei "adb reverse" (Gegensatz zu "adb forward"):
    // erst der REMOTE-Name (Abstract-Socket auf dem Geraet), dann das
    // lokale Ziel (unser TCP-Port). Der Server verbindet sich SPAETER zu
    // uns; wir muessen zu diesem Zeitpunkt schon lauschen (openListenSocket
    // laeuft vor diesem Aufruf in connect()).
    std::wstring args = L"";
    if (!config_.deviceSerial.empty()) {
        args += L"-s " + quoteArg(toWide(config_.deviceSerial)) + L" ";
    }
    args += L"reverse localabstract:scrcpy tcp:" + std::to_wstring(config_.localPort);
    return runAdbBlocking(args, errorOut);
}

void AdbTransport::removeReverseTunnel() {
    std::string ignored;
    std::wstring args = L"";
    if (!config_.deviceSerial.empty()) {
        args += L"-s " + quoteArg(toWide(config_.deviceSerial)) + L" ";
    }
    args += L"reverse --remove localabstract:scrcpy";
    runAdbBlocking(args, ignored);
}

bool AdbTransport::startServerProcess(std::string& errorOut) {
    std::wstring args = L"";
    if (!config_.deviceSerial.empty()) {
        args += L"-s " + quoteArg(toWide(config_.deviceSerial)) + L" ";
    }
    // tunnel_forward bewusst WEGGELASSEN -> Default false = Reverse-Modus:
    // der Server VERBINDET SICH ZU UNS, statt selbst zu lauschen. Das ist
    // der Modus, den scrcpy selbst standardmaessig verwendet, gerade weil
    // er die Verbindung race-frei macht (siehe doc/develop.md, Abschnitt
    // "Connection"). raw_stream=true bleibt bestehen (headerloser H.264-Stream).
    //
    // video_source=camera: Geraetekamera statt Display (Android 12+). Optionen
    // entsprechen den scrcpy-Client-Flags (--camera-id, --camera-size, ...).
    args += L"shell CLASSPATH=/data/local/tmp/scrcpy-server.jar app_process / "
            L"com.genymobile.scrcpy.Server " + toWide(config_.scrcpyVersion) +
            L" audio=false control=false cleanup=false raw_stream=true"
            L" video_source=" + toWide(config_.videoSource);

    if (config_.captureOrientation != 0) {
        args += L" capture_orientation=" + std::to_wstring(config_.captureOrientation);
    }

    if (config_.videoSource == "camera") {
        if (!config_.cameraId.empty()) {
            args += L" camera_id=" + toWide(config_.cameraId);
        }
        if (!config_.cameraFacing.empty()) {
            args += L" camera_facing=" + toWide(config_.cameraFacing);
        }
        if (!config_.cameraSize.empty()) {
            args += L" camera_size=" + toWide(config_.cameraSize);
        }
        if (config_.cameraFps > 0) {
            args += L" camera_fps=" + std::to_wstring(config_.cameraFps);
        }
        // High-Speed-Capture ist an feste (Aufloesung, FPS)-Paare gebunden
        // (siehe scrcpy --list-camera-sizes). Ab >30 fps typischerweise noetig;
        // cameraHighSpeed=true erzwingt den Modus auch bei niedrigeren Werten.
        const bool highSpeed = config_.cameraHighSpeed || config_.cameraFps > 30;
        if (highSpeed) {
            args += L" camera_high_speed=true";
        }
    } else if (config_.maxSize > 0) {
        args += L" max_size=" + std::to_wstring(config_.maxSize);
    }

    return startAdbShellDetached(args, errorOut);
}

bool AdbTransport::openListenSocket(std::string& errorOut) {
    listenSocket_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listenSocket_ == INVALID_SOCKET) {
        errorOut = "socket() fuer Listen-Socket fehlgeschlagen";
        return false;
    }

    BOOL reuse = TRUE;
    setsockopt(listenSocket_, SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char*>(&reuse), sizeof(reuse));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(config_.localPort);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    if (bind(listenSocket_, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
        errorOut = "bind() auf 127.0.0.1:" + std::to_string(config_.localPort) +
                   " fehlgeschlagen, WSAGetLastError=" + std::to_string(WSAGetLastError());
        closesocket(listenSocket_);
        listenSocket_ = INVALID_SOCKET;
        return false;
    }

    if (listen(listenSocket_, 1) == SOCKET_ERROR) {
        errorOut = "listen() fehlgeschlagen, WSAGetLastError=" + std::to_string(WSAGetLastError());
        closesocket(listenSocket_);
        listenSocket_ = INVALID_SOCKET;
        return false;
    }

    return true;
}

bool AdbTransport::acceptClient(std::string& errorOut) {
    // Wartet mit Timeout darauf, dass der Geraeteprozess sich zu uns
    // verbindet (adb reverse). Kein Polling/Retry auf connect() mehr -
    // das Betriebssystem weckt uns exakt dann, wenn eine echte, aktuelle
    // Verbindung ankommt.
    fd_set readSet;
    FD_ZERO(&readSet);
    FD_SET(listenSocket_, &readSet);

    timeval timeout{};
    timeout.tv_sec = config_.acceptTimeoutMs / 1000;
    timeout.tv_usec = (config_.acceptTimeoutMs % 1000) * 1000;

    int selectResult = select(0, &readSet, nullptr, nullptr, &timeout);
    if (selectResult == 0) {
        errorOut = "Timeout (" + std::to_string(config_.acceptTimeoutMs) +
                   "ms): Geraet hat sich nicht verbunden (adb reverse pruefen, "
                   "Serverprozess pruefen)";
        return false;
    }
    if (selectResult == SOCKET_ERROR) {
        errorOut = "select() fehlgeschlagen, WSAGetLastError=" + std::to_string(WSAGetLastError());
        return false;
    }

    socket_ = accept(listenSocket_, nullptr, nullptr);
    if (socket_ == INVALID_SOCKET) {
        errorOut = "accept() fehlgeschlagen, WSAGetLastError=" + std::to_string(WSAGetLastError());
        return false;
    }

    // Grosserer Empfangspuffer: bei 720p30 H.264 weniger Gefahr, dass kurze
    // Decoder-Spitzen den TCP-Fenster-Rueckstau und Frame-Drops erzeugen.
    int rcvBuf = 2 * 1024 * 1024;
    setsockopt(socket_, SOL_SOCKET, SO_RCVBUF,
               reinterpret_cast<const char*>(&rcvBuf), sizeof(rcvBuf));

    // Listen-Socket wird nicht mehr gebraucht - ein Client genuegt fuer eine Session.
    closesocket(listenSocket_);
    listenSocket_ = INVALID_SOCKET;
    return true;
}

bool AdbTransport::connect(std::string& errorOut) {
    if (connected_) return true;

    cleanupStaleServer();

    // Kamera-Capture: Display wecken und Xiaomi-Share-Blackout abschalten
    // (zman_share_hide_camera liefert sonst dauerhaft schwarze Frames).
    if (config_.videoSource == "camera") {
        std::string ignored;
        std::wstring prefix = L"";
        if (!config_.deviceSerial.empty()) {
            prefix += L"-s " + quoteArg(toWide(config_.deviceSerial)) + L" ";
        }
        runAdbBlocking(prefix + L"shell settings put secure zman_share_hide_camera 0", ignored);
        runAdbBlocking(prefix + L"shell input keyevent KEYCODE_WAKEUP", ignored);
    }

    if (!openListenSocket(errorOut)) { lastError_ = errorOut; return false; }
    if (!pushServer(errorOut)) {
        lastError_ = errorOut;
        closesocket(listenSocket_);
        listenSocket_ = INVALID_SOCKET;
        return false;
    }
    if (!setupReverseTunnel(errorOut)) {
        lastError_ = errorOut;
        closesocket(listenSocket_);
        listenSocket_ = INVALID_SOCKET;
        return false;
    }
    if (!startServerProcess(errorOut)) {
        lastError_ = errorOut;
        removeReverseTunnel();
        closesocket(listenSocket_);
        listenSocket_ = INVALID_SOCKET;
        return false;
    }
    if (!acceptClient(errorOut)) {
        lastError_ = errorOut;
        removeReverseTunnel();
        if (listenSocket_ != INVALID_SOCKET) {
            closesocket(listenSocket_);
            listenSocket_ = INVALID_SOCKET;
        }
        if (serverProcessValid_) {
            TerminateProcess(serverProcess_.hProcess, 0);
            CloseHandle(serverProcess_.hProcess);
            CloseHandle(serverProcess_.hThread);
            serverProcessValid_ = false;
        }
        cleanupStaleServer();
        return false;
    }

    connected_ = true;
    return true;
}

void AdbTransport::interrupt() {
    std::lock_guard<std::mutex> lock(socketMutex_);
    if (socket_ != INVALID_SOCKET) {
        // shutdown() vor closesocket(): laesst einen parallel blockierenden
        // recv() in read() garantiert mit Fehler/EOF zurueckkehren, auch
        // wenn das Schliessen selbst (durch Handle-Wiederverwendung) knapp
        // mit diesem Aufruf ueberlappt.
        shutdown(socket_, SD_BOTH);
        closesocket(socket_);
        socket_ = INVALID_SOCKET;
    }
}

void AdbTransport::disconnect() {
    {
        std::lock_guard<std::mutex> lock(socketMutex_);
        if (socket_ != INVALID_SOCKET) {
            closesocket(socket_);
            socket_ = INVALID_SOCKET;
        }
    }
    if (listenSocket_ != INVALID_SOCKET) {
        closesocket(listenSocket_);
        listenSocket_ = INVALID_SOCKET;
    }
    removeReverseTunnel();
    if (serverProcessValid_) {
        TerminateProcess(serverProcess_.hProcess, 0);
        CloseHandle(serverProcess_.hProcess);
        CloseHandle(serverProcess_.hThread);
        serverProcessValid_ = false;
    }
    cleanupStaleServer(); // Sicherheitsnetz, falls TerminateProcess den Geraeteprozess nicht mitgerissen hat
    connected_ = false;
}

int AdbTransport::read(uint8_t* buffer, int maxBytes) {
    if (!connected_) {
        lastError_ = "read() ohne aktive Verbindung";
        return -1;
    }
    SOCKET localSocket;
    {
        std::lock_guard<std::mutex> lock(socketMutex_);
        localSocket = socket_;
    }
    if (localSocket == INVALID_SOCKET) {
        lastError_ = "read() nach interrupt()/disconnect()";
        return -1;
    }
    int n = recv(localSocket, reinterpret_cast<char*>(buffer), maxBytes, 0);
    if (n < 0) {
        lastError_ = "recv() fehlgeschlagen, WSAGetLastError=" + std::to_string(WSAGetLastError());
        return -1;
    }
    return n; // 0 = Gegenstelle hat geschlossen
}
