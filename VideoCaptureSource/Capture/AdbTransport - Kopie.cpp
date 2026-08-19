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
    // statt in eine Datei umzuleiten - keine Puffer-/Handle-Unklarheiten.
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
    // kann den Abstract-Socket-Namen blockieren und neue Verbindungen
    // sofort abbrechen lassen). Deshalb vor jedem Start aktiv aufraeumen.
    // pkill -f matcht am Kommandozeilen-String, "scrcpy-server.jar" ist
    // Teil des CLASSPATH-Arguments und damit eindeutig genug.
    std::wstring args = L"";
    if (!config_.deviceSerial.empty()) {
        args += L"-s " + quoteArg(std::wstring(config_.deviceSerial.begin(),
                                                 config_.deviceSerial.end())) + L" ";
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

bool AdbTransport::setupForward(std::string& errorOut) {
    std::wstring args = L"";
    if (!config_.deviceSerial.empty()) {
        args += L"-s " + quoteArg(toWide(config_.deviceSerial)) + L" ";
    }
    args += L"forward tcp:" + std::to_wstring(config_.localPort) +
            L" localabstract:scrcpy";
    return runAdbBlocking(args, errorOut);
}

void AdbTransport::removeForward() {
    std::string ignored;
    std::wstring args = L"";
    if (!config_.deviceSerial.empty()) {
        args += L"-s " + quoteArg(toWide(config_.deviceSerial)) + L" ";
    }
    args += L"forward --remove tcp:" + std::to_wstring(config_.localPort);
    runAdbBlocking(args, ignored);
}

bool AdbTransport::startServerProcess(std::string& errorOut) {
    std::wstring args = L"";
    if (!config_.deviceSerial.empty()) {
        args += L"-s " + quoteArg(toWide(config_.deviceSerial)) + L" ";
    }
    // Standalone-Server-Modus laut scrcpy-Doku (doc/develop.md,
    // "Standalone server"): kein SDL/Display-Client, roher H.264-Stream
    // ohne Frame-Header auf dem geforwardeten Port.
    args += L"shell CLASSPATH=/data/local/tmp/scrcpy-server.jar app_process / "
            L"com.genymobile.scrcpy.Server " + toWide(config_.scrcpyVersion) +
            L" tunnel_forward=true audio=false control=false cleanup=false "
            L"raw_stream=true max_size=" + std::to_wstring(config_.maxSize);
    return startAdbShellDetached(args, errorOut);
}

bool AdbTransport::openSocket(std::string& errorOut) {
    socket_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (socket_ == INVALID_SOCKET) {
        errorOut = "socket() fehlgeschlagen";
        return false;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(config_.localPort);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    // Der Serverprozess braucht nach dem Start einen Moment, bis er auf dem
    // geforwardeten Port lauscht -> kurze Retry-Schleife statt fixer Wartezeit.
    const int maxAttempts = 30;
    for (int attempt = 0; attempt < maxAttempts; ++attempt) {
        if (::connect(socket_, (sockaddr*)&addr, sizeof(addr)) == 0) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    errorOut = "TCP-Verbindung zu 127.0.0.1:" + std::to_string(config_.localPort) +
               " nach " + std::to_string(maxAttempts * 100) + "ms nicht zustande gekommen";
    closesocket(socket_);
    socket_ = INVALID_SOCKET;
    return false;
}

bool AdbTransport::connect(std::string& errorOut) {
    if (connected_) return true;

    cleanupStaleServer();
    if (!pushServer(errorOut)) { lastError_ = errorOut; return false; }
    if (!setupForward(errorOut)) { lastError_ = errorOut; return false; }
    if (!startServerProcess(errorOut)) { lastError_ = errorOut; removeForward(); return false; }
	std::this_thread::sleep_for(std::chrono::seconds(5));
    if (!openSocket(errorOut)) {
        lastError_ = errorOut;
        removeForward();
        if (serverProcessValid_) {
            TerminateProcess(serverProcess_.hProcess, 0);
            CloseHandle(serverProcess_.hProcess);
            CloseHandle(serverProcess_.hThread);
            serverProcessValid_ = false;
        }
        return false;
    }

    connected_ = true;
    return true;
}

void AdbTransport::disconnect() {
    if (socket_ != INVALID_SOCKET) {
        closesocket(socket_);
        socket_ = INVALID_SOCKET;
    }
    removeForward();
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
    int n = recv(socket_, reinterpret_cast<char*>(buffer), maxBytes, 0);
    if (n < 0) {
        lastError_ = "recv() fehlgeschlagen, WSAGetLastError=" + std::to_string(WSAGetLastError());
        return -1;
    }
    return n; // 0 = Gegenstelle hat geschlossen
}
