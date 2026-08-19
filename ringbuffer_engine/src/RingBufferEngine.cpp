#include "rbe/RingBufferEngine.hpp"

#include <algorithm>

namespace rbe {

size_t RingBufferEngine::computeCapacity(const RingBufferConfig& cfg) {
    double raw = cfg.durationSeconds * static_cast<double>(cfg.maxExpectedFps);
    size_t capacity = raw > 1.0 ? static_cast<size_t>(raw + 0.5) : 1;
    if (cfg.hardFrameCap > 0) {
        capacity = std::min(capacity, cfg.hardFrameCap);
    }
    return std::max<size_t>(capacity, 1);
}

RingBufferEngine::RingBufferEngine(RingBufferConfig config)
    : slots_(computeCapacity(config)), config_(config) {}

void RingBufferEngine::pushFrame(Frame frame) {
    if (!acceptingFrames_.load(std::memory_order_acquire)) {
        return; // Puffer eingefroren (typisch: Pause/Scrub)
    }

    // Sequenznummer atomar vergeben - dadurch bleibt die Reihenfolge auch
    // dann eindeutig, wenn spaeter mehrere Producer-Pfade zusammengefuehrt
    // wuerden (z.B. Vor-Puffer + Live-Puffer).
    const uint64_t seq = writeSeq_.fetch_add(1, std::memory_order_acq_rel) + 1;

    // frame.meta() ist const; wir schreiben die Sequenz in eine Kopie der Meta-
    // Daten, damit Leser sie spaeter dem Frame ansehen koennen.
    FrameMeta meta = frame.meta();
    meta.sequence = seq;
    auto sharedFrame = std::make_shared<const Frame>(meta, frame.dataPtr());

    {
        std::unique_lock lock(mutex_);
        const size_t idx = static_cast<size_t>((seq - 1) % slots_.size());
        slots_[idx].sequence = seq;
        slots_[idx].frame = sharedFrame;
    }

    notifyObservers(*sharedFrame);
}

void RingBufferEngine::notifyObservers(const Frame& frame) {
    std::lock_guard lock(observerMutex_);
    for (auto* obs : observers_) {
        obs->onFrameAvailable(frame);
    }
}

void RingBufferEngine::addObserver(IFrameObserver* observer) {
    std::lock_guard lock(observerMutex_);
    observers_.push_back(observer);
}

void RingBufferEngine::removeObserver(IFrameObserver* observer) {
    std::lock_guard lock(observerMutex_);
    observers_.erase(std::remove(observers_.begin(), observers_.end(), observer), observers_.end());
}

std::optional<Frame> RingBufferEngine::frameAt(uint64_t sequence) const {
    if (sequence == 0) return std::nullopt;

    std::shared_lock lock(mutex_);
    if (slots_.empty()) return std::nullopt;

    const size_t idx = static_cast<size_t>((sequence - 1) % slots_.size());
    const Slot& slot = slots_[idx];
    if (slot.sequence != sequence || !slot.frame) {
        return std::nullopt;  // ueberschrieben, noch nicht geschrieben, oder ungueltig
    }
    return *slot.frame;
}

uint64_t RingBufferEngine::oldestAvailableSequence() const noexcept {
    const uint64_t latest = latestSequence();
    if (latest == 0) return 0;
    std::shared_lock lock(mutex_);
    const uint64_t cap = static_cast<uint64_t>(slots_.size());
    return latest > cap ? (latest - cap + 1) : 1;
}

bool RingBufferEngine::isSequenceValid(uint64_t sequence) const noexcept {
    if (sequence == 0) return false;
    const uint64_t latest = latestSequence();
    if (sequence > latest) return false;
    return sequence >= oldestAvailableSequence();
}

size_t RingBufferEngine::availableFrames() const noexcept {
    const uint64_t latest = latestSequence();
    if (latest == 0) return 0;
    return static_cast<size_t>(latest - oldestAvailableSequence() + 1);
}

void RingBufferEngine::reconfigure(RingBufferConfig config) {
    std::unique_lock lock(mutex_);
    config_ = config;
    slots_.assign(computeCapacity(config), Slot{});
    // writeSeq_ bewusst NICHT zuruecksetzen: Sequenznummern bleiben ueber
    // die gesamte Programmlaufzeit eindeutig und monoton steigend.
}

} // namespace rbe
