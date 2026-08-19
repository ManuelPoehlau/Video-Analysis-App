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
    // Position auf den aktuell juengsten Frame einfrieren, dann anhalten.
    // Schreiben stoppen, sonst ueberschreibt der Live-Stream den Puffer
    // und die Pause-Position wird nach ~Kapazitaet Frames ungueltig (schwarz).
    engine_.setAcceptingFrames(false);
    currentSeq_.store(liveSequence(), std::memory_order_release);
    mode_.store(PlaybackMode::Paused, std::memory_order_release);
}

void PlaybackController::returnToLive() {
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

} // namespace rbe
