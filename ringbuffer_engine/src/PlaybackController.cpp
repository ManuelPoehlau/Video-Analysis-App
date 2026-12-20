#include "rbe/PlaybackController.hpp"

#include <algorithm>
#include <iostream>

namespace rbe {

PlaybackController::PlaybackController(RingBufferEngine& engine) : engine_(engine) {}

std::optional<Frame> PlaybackController::frameAt(uint64_t sequence) const {
    return engine_.frameAt(sequence);
}

uint64_t PlaybackController::clampToAvailableRange(uint64_t sequence) const noexcept {
    const uint64_t latest = engine_.latestSequence();
    if (latest == 0) return 0;
    const uint64_t oldest = engine_.oldestAvailableSequence();
    return std::min(std::max(sequence, oldest), latest);
}

uint64_t PlaybackController::liveSequence() const noexcept {
    const uint64_t latest = engine_.latestSequence();
    if (latest == 0) return 0;

    const uint64_t delay = delayFrames_.load(std::memory_order_acquire);
    const uint64_t target = latest > delay ? latest - delay : 1;
    return clampToAvailableRange(target);
}

void PlaybackController::pause() {
    // Laufende Echtzeit-Wiedergabe (Pfeiltasten hoch/runter) beenden -
    // sonst wuerde advancePlayback() die hier eingefrorene Position
    // beim naechsten Timer-Tick sofort wieder verschieben.
    stopPlayback();

    // Position auf den aktuell juengsten Frame einfrieren, dann anhalten.
    // Schreiben stoppen, sonst ueberschreibt der Live-Stream den Puffer
    // und die Pause-Position wird nach ~Kapazitaet Frames ungueltig (schwarz).
    engine_.setAcceptingFrames(false);
    currentSeq_.store(liveSequence(), std::memory_order_release);
    mode_.store(PlaybackMode::Paused, std::memory_order_release);
}

void PlaybackController::returnToLive() {
    stopPlayback();
    engine_.setAcceptingFrames(true);
    mode_.store(PlaybackMode::Live, std::memory_order_release);
    currentSeq_.store(liveSequence(), std::memory_order_release);
}

void PlaybackController::setDelayFrames(uint64_t delayFrames) noexcept {
    delayFrames_.store(delayFrames, std::memory_order_release);
    std::cout << "PlaybackController::setDelayFrames: "
              << delayFrames_.load(std::memory_order_acquire) << "\n";
}

void PlaybackController::step(int64_t deltaFrames) {
    // Manuelles Einzelbild-Stepping beendet eine laufende Echtzeit-
    // Wiedergabe - sonst wuerde advancePlayback() die manuell gesetzte
    // Position beim naechsten Timer-Tick sofort ueberschreiben.
    stopPlayback();

    if (mode_.load(std::memory_order_acquire) == PlaybackMode::Live) {
        // Step impliziert Pause inkl. Freeze des Ringpuffers.
        pause();
    }

    uint64_t base = currentSeq_.load(std::memory_order_acquire);

    int64_t target = static_cast<int64_t>(base) + deltaFrames;
    if (target < 1) target = 1;

    const uint64_t clamped = clampToAvailableRange(static_cast<uint64_t>(target));
    currentSeq_.store(clamped, std::memory_order_release);
    mode_.store(PlaybackMode::Paused, std::memory_order_release);
}

void PlaybackController::seekToSequence(uint64_t sequence) {
    // Scrubben (Timeline-Klick/Drag, Ctrl+Shift+Pfeiltasten) beendet eine
    // laufende Echtzeit-Wiedergabe aus demselben Grund wie in step().
    stopPlayback();

    if (mode_.load(std::memory_order_acquire) == PlaybackMode::Live) {
        pause();
    }
    currentSeq_.store(clampToAvailableRange(sequence), std::memory_order_release);
    mode_.store(PlaybackMode::Paused, std::memory_order_release);
}

std::optional<Frame> PlaybackController::currentFrame() const {
    if (mode_.load(std::memory_order_acquire) == PlaybackMode::Live) {
        static unsigned int diagnosticFrameCount = 0;
        const uint64_t latest = engine_.latestSequence();
        const uint64_t delay = delayFrames_.load(std::memory_order_acquire);
        const uint64_t target = latest > delay ? latest - delay : (latest == 0 ? 0 : 1);
        const uint64_t sequence = liveSequence();
        if (++diagnosticFrameCount % 60 == 0) {
            std::cout << "PlaybackController::currentFrame LIVE: latest="
                      << latest << " delay=" << delay
                      << " target=" << target
                      << " selected=" << sequence << "\n";
        }
        currentSeq_.store(sequence, std::memory_order_release);
        return engine_.frameAt(sequence);
    }

    uint64_t seq = currentSeq_.load(std::memory_order_acquire);
    if (auto frame = engine_.frameAt(seq)) {
        return frame;
    }
    // Defensive: falls die Position trotzdem weg ist, aeltesten noch
    // vorhandenen Frame zeigen statt Schwarzbild.
    const uint64_t oldest = engine_.oldestAvailableSequence();
    if (oldest == 0) return std::nullopt;
    currentSeq_.store(oldest, std::memory_order_release);
    return engine_.frameAt(oldest);
}

uint64_t PlaybackController::framesBehindLive() const noexcept {
    const uint64_t latest = engine_.latestSequence();
    if (mode_.load(std::memory_order_acquire) == PlaybackMode::Live) {
        const uint64_t sequence = liveSequence();
        return latest > sequence ? (latest - sequence) : 0;
    }
    const uint64_t cur = currentSeq_.load(std::memory_order_acquire);
    return latest > cur ? (latest - cur) : 0;
}

// =================================================================
// Timeline-Anbindung
// =================================================================

uint64_t PlaybackController::oldestAvailableSequence() const noexcept {
    return engine_.oldestAvailableSequence();
}

uint64_t PlaybackController::latestAvailableSequence() const noexcept {
    return engine_.latestSequence();
}

double PlaybackController::positionFraction() const noexcept {
    const uint64_t latest = engine_.latestSequence();
    if (latest == 0) return 0.0;

    const uint64_t oldest = engine_.oldestAvailableSequence();
    if (latest <= oldest) return 1.0;

    const uint64_t seq =
        mode_.load(std::memory_order_acquire) == PlaybackMode::Live
            ? liveSequence()
            : clampToAvailableRange(currentSeq_.load(std::memory_order_acquire));

    return static_cast<double>(seq - oldest) /
           static_cast<double>(latest - oldest);
}

void PlaybackController::seekToFraction(double fraction) {
    const uint64_t latest = engine_.latestSequence();
    if (latest == 0) return;

    const uint64_t oldest = engine_.oldestAvailableSequence();

    if (fraction < 0.0) fraction = 0.0;
    if (fraction > 1.0) fraction = 1.0;

    if (latest <= oldest) {
        seekToSequence(oldest);
        return;
    }

    const double span = static_cast<double>(latest - oldest);
    const uint64_t target =
        oldest + static_cast<uint64_t>(fraction * span + 0.5);

    seekToSequence(target);
}

// =================================================================
// Echtzeit-Wiedergabe
// =================================================================

void PlaybackController::startPlayback(PlayDirection direction, double framesPerSecond) {
    if (direction == PlayDirection::None) {
        stopPlayback();
        return;
    }

    if (mode_.load(std::memory_order_acquire) == PlaybackMode::Live) {
        // pause() ruft bereits stopPlayback() auf - Reihenfolge daher
        // bewusst: erst pausieren, danach den neuen Wiedergabe-Zustand
        // setzen, sonst wuerde pause() ihn sofort wieder loeschen.
        pause();
    }

    playFps_.store(
        framesPerSecond > 0.0 ? framesPerSecond : 30.0,
        std::memory_order_release
    );
    frameAccumulator_ = 0.0;
    lastAdvanceTime_ = std::chrono::steady_clock::now();
    playDirection_.store(direction, std::memory_order_release);
}

void PlaybackController::stopPlayback() noexcept {
    playDirection_.store(PlayDirection::None, std::memory_order_release);
}

void PlaybackController::advancePlayback() {
    const PlayDirection direction = playDirection_.load(std::memory_order_acquire);
    if (direction == PlayDirection::None) return;

    const auto now = std::chrono::steady_clock::now();
    const double elapsedSeconds =
        std::chrono::duration<double>(now - lastAdvanceTime_).count();
    lastAdvanceTime_ = now;

    const double fps = playFps_.load(std::memory_order_acquire);
    frameAccumulator_ += elapsedSeconds * fps;

    const int64_t framesToAdvance = static_cast<int64_t>(frameAccumulator_);
    if (framesToAdvance <= 0) return;
    frameAccumulator_ -= static_cast<double>(framesToAdvance);

    const uint64_t oldest = engine_.oldestAvailableSequence();
    const uint64_t latest = engine_.latestSequence();
    if (latest == 0) {
        stopPlayback();
        return;
    }

    const uint64_t base = currentSeq_.load(std::memory_order_acquire);
    const int64_t signedDelta =
        direction == PlayDirection::Forward ? framesToAdvance : -framesToAdvance;
    int64_t target = static_cast<int64_t>(base) + signedDelta;

    bool hitEnd = false;
    if (target >= static_cast<int64_t>(latest)) {
        target = static_cast<int64_t>(latest);
        hitEnd = true;
    }
    if (target <= static_cast<int64_t>(oldest)) {
        target = static_cast<int64_t>(oldest);
        hitEnd = true;
    }

    currentSeq_.store(
        clampToAvailableRange(static_cast<uint64_t>(target)),
        std::memory_order_release
    );
    mode_.store(PlaybackMode::Paused, std::memory_order_release);

    // Am Pufferende automatisch stoppen - NICHT zu Live zurueckkehren,
    // damit derselbe Wurf per erneutem Druck auf hoch/runter wieder
    // abgespielt werden kann (siehe Auftrag).
    if (hitEnd) {
        stopPlayback();
    }
}

} // namespace rbe
