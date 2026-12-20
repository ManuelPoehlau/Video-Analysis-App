#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <optional>

#include "RingBufferEngine.hpp"

namespace rbe {

enum class PlaybackMode { Live, Paused };

// Richtung der Echtzeit-Wiedergabe (Pfeiltasten hoch/runter im Viewer).
// Bewusst getrennt vom PlaybackMode: waehrend PlayingForward/Backward
// bleibt mode() == Paused (kein Live-Ruecksprung), nur die Position
// laeuft automatisch weiter.
enum class PlayDirection { None, Forward, Backward };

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

    // -----------------------------------------------------------
    // Timeline-Anbindung (scrubbare Timeline im RingBuffer-Viewer)
    // -----------------------------------------------------------

    // Grenzen des aktuell verfuegbaren Bereichs - fuer die Timeline-Anzeige.
    // Duenner Pass-Through zur Engine.
    uint64_t oldestAvailableSequence() const noexcept;
    uint64_t latestAvailableSequence() const noexcept;

    // Aktuelle Position als Bruchteil des verfuegbaren Bereichs
    // (0.0 = aeltester verfuegbarer Frame, 1.0 = neuester). Im Live-Modus
    // folgt das automatisch dem Schreib-Kopf. Rein lesend, keine
    // Seiteneffekte - fuer die Timeline-UI gedacht.
    double positionFraction() const noexcept;

    // Springt zu einem Bruchteil (0.0..1.0) des aktuell verfuegbaren
    // Bereichs. Rechnet auf eine Sequence um und ruft seekToSequence()
    // auf (inkl. automatischem Pause + Clamping). Fuer Timeline-Scrubbing
    // per Maus gedacht.
    void seekToFraction(double fraction);

    // -----------------------------------------------------------
    // Echtzeit-Wiedergabe (Pfeiltasten hoch/runter)
    // -----------------------------------------------------------

    // Startet Echtzeit-Wiedergabe ab der aktuellen Position in die
    // angegebene Richtung. Pausiert den Puffer falls noch Live (wie
    // step()/seekToSequence()). framesPerSecond ist die Rate, mit der die
    // Sequence-Position gegen die reale Zeit vorrueckt - sollte in etwa
    // der tatsaechlichen Aufnahme-FPS der Quelle entsprechen.
    void startPlayback(PlayDirection direction, double framesPerSecond);

    // Stoppt die Echtzeit-Wiedergabe, laesst die Position stehen wo sie ist.
    void stopPlayback() noexcept;

    PlayDirection playDirection() const noexcept {
        return playDirection_.load(std::memory_order_acquire);
    }

    // Von der UI in regelmaessigen Abstaenden aufzurufen (z.B. WM_TIMER).
    // Rueckt die Position entsprechend der seit dem letzten Aufruf
    // vergangenen Realzeit vor. Kein Effekt, falls playDirection() ==
    // None. Stoppt automatisch und klemmt auf den Rand, sobald das
    // jeweilige Pufferende erreicht ist - kehrt NICHT zu Live zurueck.
    void advancePlayback();

private:
    uint64_t clampToAvailableRange(uint64_t sequence) const noexcept;
    uint64_t liveSequence() const noexcept;

    RingBufferEngine& engine_;
    std::atomic<PlaybackMode> mode_{PlaybackMode::Live};
    mutable std::atomic<uint64_t> currentSeq_{0};
    std::atomic<uint64_t> delayFrames_{0};

    // Echtzeit-Wiedergabe-Zustand. frameAccumulator_/lastAdvanceTime_
    // werden ausschliesslich von advancePlayback() angefasst, das laut
    // Vertrag immer vom selben (UI-)Thread aufgerufen wird - daher kein
    // Atomic noetig fuer diese beiden.
    std::atomic<PlayDirection> playDirection_{PlayDirection::None};
    std::atomic<double> playFps_{30.0};
    double frameAccumulator_ = 0.0;
    std::chrono::steady_clock::time_point lastAdvanceTime_{};
};

} // namespace rbe
