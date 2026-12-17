#pragma once

// Gibt das jeweils NEUESTE Bild der RingBufferEngine ueber eine eigene Named
// Pipe an einen lokalen Konsumenten weiter (z.B. das MediaPipe-Experiment in
// Mirai-Bastel, experiments/face_tracking_mediapipe/phone_source.py).
//
// Haengt als rbe::IFrameObserver an der Engine - Quelle, Decoder, Recorder,
// Viewer und die Steuer-Pipe bleiben unveraendert. Bewusst duenn wie
// ScrcpyCaptureSink.hpp, kein neues Interface.
//
// Ablauf (Pull, keine Warteschlange):
//   Client schreibt:  "NEXT <lastSeq> <timeoutMs>\n"
//   Server wartet bis zu timeoutMs auf ein Bild mit sequence > lastSeq und
//   antwortet mit einem 64-Byte-Kopf (FeedHeader) plus den Pixeln.
//   Gibt es kein neueres Bild: status=1 (Timeout), keine Pixel.
// Dadurch bekommt der Client immer das aktuellste Bild; was er zwischendurch
// verpasst, sieht er an Luecken in 'seq'. Der Capture-Thread wartet nie auf
// den Client: onFrameAvailable() tauscht nur einen shared_ptr (keine Pixel-
// Kopie) und weckt den Pipe-Thread.
//
// Zeit: captureUs = FrameMeta::captureTime (steady_clock, Ankunft nach dem
// Dekodieren, siehe ScrcpyCaptureSink), sentUs = steady_clock beim Senden.
// Beide aus derselben Uhr -> sentUs - captureUs = Alter des Bildes im Dienst.
//
// Lebensdauer: Das Objekt wird wie der IPC-Thread fuer die ganze Prozess-
// laufzeit angelegt (new, nie geloescht, Thread detached). Vor dem Abbau der
// Engine removeObserver() aufrufen.

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

#include "rbe/Frame.hpp"
#include "rbe/IFrameObserver.hpp"

#pragma pack(push, 1)
struct FeedHeader {
    char     magic[4];      // "MFF0"
    uint16_t version;       // 1
    uint16_t status;        // 0 = Bild, 1 = kein neueres Bild (Timeout), 2 = ungueltige Anfrage
    uint64_t seq;           // FrameMeta::sequence (bei status!=0: neueste bekannte Sequenz)
    int64_t  captureUs;     // FrameMeta::captureTime, steady_clock in Mikrosekunden
    int64_t  sentUs;        // steady_clock beim Senden
    uint32_t width;
    uint32_t height;
    uint32_t stride;        // Bytes pro Zeile
    uint32_t format;        // rbe::PixelFormat (0 = BGR24)
    uint32_t bytes;         // Anzahl folgender Pixel-Bytes (0 bei status!=0)
    uint32_t reserved[3];
};
#pragma pack(pop)
static_assert(sizeof(FeedHeader) == 64, "FeedHeader muss 64 Bytes haben (Python: '<4sHHQqqIIIII12x')");

class FrameFeedServer final : public rbe::IFrameObserver {
public:
    static constexpr const wchar_t* kPipeName = L"\\\\.\\pipe\\ScrcpyDartTrainerFrames";
    static constexpr DWORD kMaxTimeoutMs = 5000;

    // Capture-Thread. Nur Zeiger tauschen + wecken, nie blockieren.
    void onFrameAvailable(const rbe::Frame& frame) override {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            latest_ = frame;
            latestSeq_ = frame.meta().sequence;
        }
        cv_.notify_all();
    }

    // Startet den Pipe-Thread (detached, lebt bis Prozessende).
    void start() {
        std::thread(&FrameFeedServer::run, this).detach();
    }

private:
    static int64_t toMicros(std::chrono::steady_clock::time_point t) {
        return std::chrono::duration_cast<std::chrono::microseconds>(t.time_since_epoch()).count();
    }

    static bool writeAll(HANDLE pipe, const void* data, size_t size) {
        const auto* p = static_cast<const uint8_t*>(data);
        while (size > 0) {
            DWORD chunk = static_cast<DWORD>(std::min<size_t>(size, 1u << 20));
            DWORD written = 0;
            if (!WriteFile(pipe, p, chunk, &written, nullptr) || written == 0) {
                return false;
            }
            p += written;
            size -= written;
        }
        return true;
    }

    static FeedHeader emptyHeader(uint16_t status, uint64_t seq) {
        FeedHeader h{};
        std::memcpy(h.magic, "MFF0", 4);
        h.version = 1;
        h.status = status;
        h.seq = seq;
        h.sentUs = toMicros(std::chrono::steady_clock::now());
        return h;
    }

    // Beantwortet eine Anfragezeile. false = Client weg, Verbindung beenden.
    bool answer(HANDLE pipe, const std::string& line) {
        std::istringstream iss(line);
        std::string cmd;
        unsigned long long lastSeq = 0;
        unsigned long timeoutMs = 0;
        iss >> cmd >> lastSeq >> timeoutMs;
        if (cmd != "NEXT" || iss.fail()) {
            FeedHeader h = emptyHeader(2, 0);
            writeAll(pipe, &h, sizeof(h));
            return false;
        }
        timeoutMs = std::min<unsigned long>(timeoutMs, kMaxTimeoutMs);

        rbe::Frame frame;
        uint64_t seq = 0;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait_for(lock, std::chrono::milliseconds(timeoutMs),
                         [&] { return latestSeq_ > lastSeq; });
            seq = latestSeq_;
            if (seq > lastSeq) {
                frame = latest_; // shared_ptr-Kopie, Pixel bleiben gueltig, auch wenn der Ring weiterlaeuft
            }
        }

        if (!frame.valid()) {
            FeedHeader h = emptyHeader(1, seq);
            return writeAll(pipe, &h, sizeof(h));
        }

        const rbe::FrameMeta& m = frame.meta();
        const auto& pixels = frame.data();
        FeedHeader h = emptyHeader(0, m.sequence);
        h.captureUs = toMicros(m.captureTime);
        h.width = static_cast<uint32_t>(m.width);
        h.height = static_cast<uint32_t>(m.height);
        h.stride = static_cast<uint32_t>(m.stride ? m.stride : static_cast<size_t>(m.width) * 3);
        h.format = static_cast<uint32_t>(m.format);
        h.bytes = static_cast<uint32_t>(pixels.size());
        h.sentUs = toMicros(std::chrono::steady_clock::now());
        return writeAll(pipe, &h, sizeof(h)) && writeAll(pipe, pixels.data(), pixels.size());
    }

    void serveClient(HANDLE pipe) {
        std::string buffer;
        char chunk[256];
        while (true) {
            DWORD bytesRead = 0;
            if (!ReadFile(pipe, chunk, sizeof(chunk), &bytesRead, nullptr) || bytesRead == 0) {
                return; // Client hat geschlossen
            }
            buffer.append(chunk, bytesRead);
            if (buffer.size() > 1024) {
                return; // keine Zeile in Sicht - Unsinn, Verbindung beenden
            }
            size_t pos;
            while ((pos = buffer.find('\n')) != std::string::npos) {
                std::string line = buffer.substr(0, pos);
                buffer.erase(0, pos + 1);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (!answer(pipe, line)) {
                    return;
                }
            }
        }
    }

    void run() {
        while (true) {
            HANDLE pipe = CreateNamedPipeW(
                kPipeName,
                PIPE_ACCESS_DUPLEX,
                PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
                1,            // ein Konsument
                1 << 20,      // Ausgabepuffer (Hinweis an das System)
                4096,
                0,
                nullptr);
            if (pipe == INVALID_HANDLE_VALUE) {
                std::cerr << "[FrameFeed] CreateNamedPipeW fehlgeschlagen: " << GetLastError() << "\n";
                return;
            }
            BOOL connected = ConnectNamedPipe(pipe, nullptr)
                                 ? TRUE
                                 : (GetLastError() == ERROR_PIPE_CONNECTED);
            if (connected) {
                std::cout << "[FrameFeed] Konsument verbunden.\n";
                serveClient(pipe);
                std::cout << "[FrameFeed] Konsument getrennt.\n";
                DisconnectNamedPipe(pipe);
            }
            CloseHandle(pipe);
        }
    }

    std::mutex mutex_;
    std::condition_variable cv_;
    rbe::Frame latest_;
    uint64_t latestSeq_ = 0;
};

#endif // _WIN32
