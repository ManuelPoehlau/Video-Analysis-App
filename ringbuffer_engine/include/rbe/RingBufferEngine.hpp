#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <vector>

#include "Frame.hpp"
#include "IFrameObserver.hpp"
#include "IFrameSink.hpp"

namespace rbe {

struct RingBufferConfig {
    double durationSeconds = 15.0;  // gewuenschte Pufferlaenge (z.B. 5-30s)
    int    maxExpectedFps  = 120;   // Auslegungs-Framerate, bestimmt die Slot-Anzahl
    size_t hardFrameCap    = 0;     // zusaetzliche harte Obergrenze, 0 = keine
};

// Thread-sichere Ringpuffer-Engine fuer Video-Frames.
//
// Kennt keinerlei Videoquelle - sie implementiert ausschliesslich IFrameSink
// und erhaelt Frames per pushFrame(). Intern liegt ein vorab allokiertes
// Array aus Slots, jeder Slot haelt hoechstens einen shared_ptr<Frame>.
// Ein neu ankommender Frame ueberschreibt den aeltesten Slot (klassischer
// Ringpuffer), sobald die Kapazitaet erreicht ist - dadurch ist der
// RAM-Verbrauch nach oben begrenzt und vorhersagbar.
//
    // Schreiber: genau ein Thread ruft pushFrame() auf (die Quelle).
    // Leser: beliebig viele Threads koennen gleichzeitig frameAt() aufrufen
    // (z.B. Playback-Thread und ein spaeterer Analyse-Thread).
    //
    // setAcceptingFrames(false) friert den Puffer ein (z.B. im Pause-Modus):
    // pushFrame() wird dann zum No-Op, vorhandene Frames bleiben scrubbar.
    class RingBufferEngine final : public IFrameSink {
public:
    explicit RingBufferEngine(RingBufferConfig config);

    // --- Schreiberseite ---
    void pushFrame(Frame frame) override;

    void setAcceptingFrames(bool accepting) noexcept {
        acceptingFrames_.store(accepting, std::memory_order_release);
    }
    bool acceptingFrames() const noexcept {
        return acceptingFrames_.load(std::memory_order_acquire);
    }

    void addObserver(IFrameObserver* observer);
    void removeObserver(IFrameObserver* observer);

    // --- Leserseite ---
    // Liefert den Frame zu einer logischen Sequenznummer, sofern er noch
    // im Puffer vorhanden ist (weder zu alt/ueberschrieben noch aus der Zukunft).
    std::optional<Frame> frameAt(uint64_t sequence) const;

    uint64_t latestSequence() const noexcept { return writeSeq_.load(std::memory_order_acquire); }
    uint64_t oldestAvailableSequence() const noexcept;
    bool     isSequenceValid(uint64_t sequence) const noexcept;

    size_t capacity() const noexcept { return slots_.size(); }
    size_t availableFrames() const noexcept;

    // Aendert die Konfiguration zur Laufzeit. Schwergewichtiger Vorgang:
    // verwirft den kompletten aktuellen Pufferinhalt. Fuer Einstellungs-
    // Dialoge gedacht, nicht fuer den Hot Path.
    void reconfigure(RingBufferConfig config);

    const RingBufferConfig& config() const noexcept { return config_; }

private:
    struct Slot {
        uint64_t sequence = 0;  // 0 = leer/ungueltig, gueltige Sequenzen beginnen bei 1
        std::shared_ptr<const Frame> frame;
    };

    static size_t computeCapacity(const RingBufferConfig& cfg);
    void notifyObservers(const Frame& frame);

    mutable std::shared_mutex mutex_;   // schuetzt slots_ und config_
    std::vector<Slot> slots_;
    RingBufferConfig config_;
    std::atomic<uint64_t> writeSeq_{0};
    std::atomic<bool> acceptingFrames_{true};

    std::mutex observerMutex_;
    std::vector<IFrameObserver*> observers_;
};

} // namespace rbe
