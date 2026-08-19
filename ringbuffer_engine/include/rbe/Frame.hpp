#pragma once

#include <cstdint>
#include <chrono>
#include <memory>
#include <vector>

namespace rbe {

// Pixelformate, die die Engine transportieren kann. Die Engine interpretiert
// die Bytes NICHT - das Format ist reine Metainformation fuer Konsumenten
// (Anzeige, spaetere Analyse, Export).
enum class PixelFormat {
    BGR24,
    RGB24,
    YUV420P,
    NV12,
    GRAY8,
    Unknown
};

struct FrameMeta {
    uint64_t sequence = 0;                              // fortlaufende, luecken lose Nummer (von der Engine vergeben)
    std::chrono::steady_clock::time_point captureTime{}; // Zeitpunkt der Aufnahme (monotone Uhr)
    int width  = 0;
    int height = 0;
    size_t stride = 0;                                   // Bytes pro Zeile, 0 = dicht gepackt (width * bpp)
    PixelFormat format = PixelFormat::Unknown;
};

// Ein einzelner Frame. Die Bilddaten liegen in einem shared_ptr auf einen
// konstanten Byte-Vektor, damit mehrere Leser (Playback, Analyse, Export)
// denselben Speicher ohne Kopie und ohne Race Conditions verwenden koennen.
class Frame {
public:
    Frame() = default;

    Frame(FrameMeta meta, std::shared_ptr<const std::vector<uint8_t>> data)
        : meta_(meta), data_(std::move(data)) {}

    const FrameMeta& meta() const noexcept { return meta_; }
    const std::vector<uint8_t>& data() const { return *data_; }
    const std::shared_ptr<const std::vector<uint8_t>>& dataPtr() const noexcept { return data_; }

    bool valid() const noexcept { return static_cast<bool>(data_); }

private:
    FrameMeta meta_{};
    std::shared_ptr<const std::vector<uint8_t>> data_;
};

} // namespace rbe
