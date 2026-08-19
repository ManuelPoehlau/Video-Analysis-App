#pragma once

#include <atomic>
#include <cstdint>
#include <optional>

#include "RingBufferEngine.hpp"

namespace rbe {

enum class PlaybackMode { Live, Paused };

// Verwaltet die LESE-Position unabhaengig vom Schreib-Kopf der Engine.
//
// Im Modus Live liefert currentFrame() immer den neuesten verfuegbaren
// Frame - die Wiedergabe "folgt" der Quelle automatisch. Sobald gespult
// wird (step()), wechselt der Controller in den Modus Paused und friert
// die Position ein, bis returnToLive() aufgerufen wird.
//
// Der Controller selbst haelt keinerlei Bilddaten - er verwaltet nur eine
// Sequenznummer und fragt bei Bedarf die Engine ab. Dadurch bleibt er sehr
// leichtgewichtig und beliebig oft instanziierbar (z.B. mehrere
// unabhaengige Ansichten auf denselben Puffer).
class PlaybackController {
public:
    explicit PlaybackController(RingBufferEngine& engine);

    PlaybackMode mode() const noexcept { return mode_.load(std::memory_order_acquire); }

    // Wechselt in den Paused/Scrub-Modus an der aktuellen Live-Position.
    void pause();

    // Springt zurueck zu Live und folgt ab sofort wieder automatisch neuen Frames.
    void returnToLive();

    // Legt fest, wie viele Frames die Live-Anzeige hinter dem neuesten
    // Frame liegen soll. Der Ringpuffer laeuft dabei unveraendert weiter.
    void setDelayFrames(uint64_t delayFrames) noexcept;
    uint64_t delayFrames() const noexcept {
        return delayFrames_.load(std::memory_order_acquire);
    }

    // Framegenaues Spulen relativ zur aktuellen Position.
    // Negative Werte spulen rueckwaerts. Versetzt automatisch in den
    // Paused-Modus und klemmt das Ergebnis auf den verfuegbaren Bereich.
    void step(int64_t deltaFrames);

    // Springt zu einer konkreten Sequenznummer (z.B. fuer einen Marker-Sprung
    // aus einer spaeteren Marker-Funktion heraus). Versetzt in Paused-Modus.
    void seekToSequence(uint64_t sequence);

    // Liefert den Frame zu einer beliebigen (auch vergangenen) Sequenznummer,
    // unabhaengig von der aktuellen Wiedergabeposition. Duenner Pass-Through
    // zur Engine - keine Analyse-/Zeichenlogik. Wird z.B. vom Analyse-Overlay
    // fuer die Zeitmessung zwischen zwei beliebigen markierten Frames benoetigt.
    std::optional<Frame> frameAt(uint64_t sequence) const;

    // Liefert den aktuell anzuzeigenden Frame gemaess Modus/Position.
    // std::nullopt, falls der Puffer (noch) leer ist.
    std::optional<Frame> currentFrame() const;

    uint64_t currentSequence() const noexcept { return currentSeq_.load(std::memory_order_acquire); }

    // Wie viele Frames liegen zwischen aktueller Position und Live (0 = an Live dran).
    uint64_t framesBehindLive() const noexcept;

private:
    uint64_t clampToAvailableRange(uint64_t sequence) const noexcept;
    uint64_t liveSequence() const noexcept;

    RingBufferEngine& engine_;
    std::atomic<PlaybackMode> mode_{PlaybackMode::Live};
    mutable std::atomic<uint64_t> currentSeq_{0};
    std::atomic<uint64_t> delayFrames_{0};
};

} // namespace rbe
