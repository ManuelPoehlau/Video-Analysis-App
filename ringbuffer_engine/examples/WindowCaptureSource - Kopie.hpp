#pragma once

// Windows-spezifische Quelle: greift den Bildinhalt eines bestehenden
// Fensters (z.B. das scrcpy-Fenster) per Fenstertitel-Teilstring ab und
// speist ihn in die Ringpuffer-Engine ein.
//
// Kennt wie jede andere Quelle nur rbe::IFrameSink& - die Engine weiss
// nichts davon, dass die Bilder aus einem gespiegelten Fenster stammen.
//
// Spaeter, wenn scrcpy in ein eigenes Tool eingebettet wird (z.B. per --wid
// wie im Scrcpy Dart Trainer / AutoHotkey), aendert sich nur, WIE das HWND
// gefunden wird (z.B. direkt uebergeben statt per Titelsuche) - die
// eigentliche Capture-Logik (captureFrame) bleibt identisch.

#ifdef _WIN32

#include <windows.h>

#ifndef PW_RENDERFULLCONTENT
#define PW_RENDERFULLCONTENT 0x00000002  // Fallback, falls in alten MinGW-Headern nicht definiert
#endif

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "rbe/IFrameSink.hpp"

class WindowCaptureSource {
public:
    WindowCaptureSource(rbe::IFrameSink& sink, int fps, std::string windowTitleSubstring)
        : sink_(sink),
          frameIntervalUs_(fps > 0 ? 1'000'000 / fps : 0),
          titleSubstring_(std::move(windowTitleSubstring)) {}

    void start() {
        running_ = true;
        worker_ = std::thread([this] { run(); });
    }

    void stop() {
        running_ = false;
        if (worker_.joinable()) worker_.join();
    }

    bool isWindowFound() const noexcept {
        return hwnd_.load(std::memory_order_acquire) != nullptr;
    }

private:
    struct FindData {
        const std::string* needle;
        HWND result = nullptr;
    };

    static BOOL CALLBACK enumProc(HWND hwnd, LPARAM lparam) {
        auto* data = reinterpret_cast<FindData*>(lparam);
        if (!IsWindowVisible(hwnd)) return TRUE;
        char buf[256];
        int len = GetWindowTextA(hwnd, buf, sizeof(buf));
        if (len <= 0) return TRUE;
        std::string title(buf, static_cast<size_t>(len));
        if (title.find(*data->needle) != std::string::npos) {
            data->result = hwnd;
            return FALSE;  // Suche beenden
        }
        return TRUE;
    }

    HWND findWindow() {
        FindData data{&titleSubstring_, nullptr};
        EnumWindows(&WindowCaptureSource::enumProc, reinterpret_cast<LPARAM>(&data));
        return data.result;
    }

    void run() {
        const auto interval = std::chrono::microseconds(frameIntervalUs_);
        auto next = std::chrono::steady_clock::now();
        constexpr auto spinMargin = std::chrono::microseconds(1500);

        while (running_) {
            HWND hwnd = hwnd_.load(std::memory_order_acquire);
            if (!hwnd || !IsWindow(hwnd)) {
                hwnd = findWindow();
                hwnd_.store(hwnd, std::memory_order_release);
            }
            if (hwnd) {
                captureFrame(hwnd);
            }

            next += interval;
            const auto now = std::chrono::steady_clock::now();
            if (next <= now) {
                next = now;  // zurueckliegen -> nicht aufholen, kein Frame-Burst
                continue;
            }
            const auto remaining = next - now;
            if (remaining > spinMargin) {
                std::this_thread::sleep_for(remaining - spinMargin);
            }
            while (std::chrono::steady_clock::now() < next) {
                std::this_thread::yield();
            }
        }
    }

    void captureFrame(HWND hwnd) {
        RECT clientRect;
        if (!GetClientRect(hwnd, &clientRect)) return;

        // Client-Bereich in Bildschirmkoordinaten umrechnen - wir greifen
        // bewusst den tatsaechlich sichtbaren Bildschirmbereich ab statt das
        // Fenster direkt per PrintWindow zu "befragen". Grund: PrintWindow
        // liefert bei GPU-gerenderten Fenstern (scrcpy nutzt SDL2/OpenGL) oft
        // nur ein schwarzes Bild, weil der Grafiktreiber am Compositing (DWM)
        // vorbei direkt auf den Bildschirm schreibt. Ein Desktop-Screenshot
        // des Fensterbereichs zeigt dagegen immer das, was tatsaechlich zu
        // sehen ist - Voraussetzung: das Fenster ist sichtbar und wird nicht
        // von einem anderen Fenster verdeckt.
        POINT topLeft{clientRect.left, clientRect.top};
        ClientToScreen(hwnd, &topLeft);

        const int width = clientRect.right - clientRect.left;
        const int height = clientRect.bottom - clientRect.top;
        if (width <= 0 || height <= 0) return;

        HDC hdcWindow = GetDC(hwnd);
if (!hdcWindow) return;

HDC hdcMem = CreateCompatibleDC(hdcWindow);

HBITMAP hBitmap = CreateCompatibleBitmap(
    hdcWindow,
    width,
    height
);

HGDIOBJ old = SelectObject(hdcMem, hBitmap);

// Versuch: echten Fensterinhalt rendern
BOOL ok = PrintWindow(
    hwnd,
    hdcMem,
    PW_RENDERFULLCONTENT
);

if (!ok) {
    SelectObject(hdcMem, old);
    DeleteObject(hBitmap);
    DeleteDC(hdcMem);
    ReleaseDC(hwnd, hdcWindow);
    return;
}

        BITMAPINFOHEADER bi{};
        bi.biSize = sizeof(BITMAPINFOHEADER);
        bi.biWidth = width;
        bi.biHeight = -height;  // negativ = top-down, passt zu unserem Frame-Format
        bi.biPlanes = 1;
        bi.biBitCount = 24;
        bi.biCompression = BI_RGB;

        auto buffer = std::make_shared<std::vector<uint8_t>>(
            static_cast<size_t>(width) * static_cast<size_t>(height) * 3);
        GetDIBits(hdcMem, hBitmap, 0, static_cast<UINT>(height), buffer->data(),
                   reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS);

        SelectObject(hdcMem, old);
        DeleteObject(hBitmap);
        DeleteDC(hdcMem);
        ReleaseDC(hwnd, hdcWindow);;

        rbe::FrameMeta meta;
        meta.captureTime = std::chrono::steady_clock::now();
        meta.width = width;
        meta.height = height;
        meta.format = rbe::PixelFormat::BGR24;  // GetDIBits mit 24bpp liefert BGR-Reihenfolge
        sink_.pushFrame(rbe::Frame(meta, buffer));
    }

    rbe::IFrameSink& sink_;
    long frameIntervalUs_;
    std::string titleSubstring_;
    std::atomic<HWND> hwnd_{nullptr};
    std::atomic<bool> running_{false};
    std::thread worker_;
};

#endif  // _WIN32