#pragma once

// Wiederverwendbare Test-/Demo-Quelle. Kennt nur rbe::IFrameSink&, genau wie
// eine echte Quelle (scrcpy, DroidCam, ...) das auch tun würde.

#include <atomic>
#include <chrono>
#include <cstring>
#include <memory>
#include <thread>
#include <vector>

#include "rbe/IFrameSink.hpp"

class FakeCameraSource {
public:
    FakeCameraSource(rbe::IFrameSink& sink, int fps, int width = 64, int height = 36)
        : sink_(sink),
          frameIntervalUs_(fps > 0 ? 1'000'000 / fps : 0),
          width_(width),
          height_(height) {}

    // Läuft in Echtzeit - simuliert eine reale Quelle.
    // Nutzt Sleep-bis-kurz-vor-dem-Ziel + kurzes aktives Warten fuer den Rest,
    // weil sleep_for() unter Windows nur mit ~15,6ms Granularitaet aufwacht
    // (Standard-Systemtimer) und damit hohe simulierte Frameraten (z.B. 120fps
    // = 8,3ms Intervall) massiv verfaelschen wuerde. Eine echte Videoquelle
    // (scrcpy, Webcam, Capture-Karte) hat dieses Problem nicht, da sie durch
    // tatsaechliche Hardware-/Decoder-Ereignisse getaktet wird, nicht durch
    // Schlafen. Diese Praezisions-Logik ist also nur fuer die Simulation hier
    // relevant, nicht fuer die Ringpuffer-Engine selbst.
    void start() {
        running_ = true;
        worker_ = std::thread([this] { runRealtime(); });
    }

    void stop() {
        running_ = false;
        if (worker_.joinable()) worker_.join();
    }

    // Erzeugt sofort N Frames ohne Wartezeit (z.B. für Überlauf-Tests).
    void pushBurst(uint64_t count) {
        for (uint64_t i = 0; i < count; ++i) {
            sink_.pushFrame(makeFrame());
        }
    }

    uint64_t framesProduced() const noexcept { return produced_.load(std::memory_order_relaxed); }

private:
    rbe::Frame makeFrame() {
        auto buffer = std::make_shared<std::vector<uint8_t>>(
            static_cast<size_t>(width_) * height_ * 3, 0);
        uint64_t counter = produced_.fetch_add(1, std::memory_order_relaxed);
        std::memcpy(buffer->data(), &counter, sizeof(counter) < buffer->size() ? sizeof(counter) : buffer->size());

        rbe::FrameMeta meta;
        meta.captureTime = std::chrono::steady_clock::now();
        meta.width = width_;
        meta.height = height_;
        meta.format = rbe::PixelFormat::BGR24;
        return rbe::Frame(meta, buffer);
    }

    void runRealtime() {
        const auto interval = std::chrono::microseconds(frameIntervalUs_);
        auto next = std::chrono::steady_clock::now();
        constexpr auto spinMargin = std::chrono::microseconds(1500);

        while (running_) {
            sink_.pushFrame(makeFrame());
            next += interval;

            const auto now = std::chrono::steady_clock::now();
            if (next <= now) {
                // Wir liegen zurueck (z.B. durch Systemlast) - nicht aufholen,
                // sondern ab jetzt neu takten, um keinen Frame-Burst zu erzeugen.
                next = now;
                continue;
            }

            const auto remaining = next - now;
            if (remaining > spinMargin) {
                std::this_thread::sleep_for(remaining - spinMargin);
            }
            // Letzte ~1,5ms aktiv warten statt sleep_for, um die grobe
            // Windows-Timer-Granularitaet (~15,6ms) zu umgehen.
            while (std::chrono::steady_clock::now() < next) {
                std::this_thread::yield();
            }
        }
    }

    rbe::IFrameSink& sink_;
    long frameIntervalUs_;
    int width_;
    int height_;
    std::atomic<bool> running_{false};
    std::atomic<uint64_t> produced_{0};
    std::thread worker_;
};
