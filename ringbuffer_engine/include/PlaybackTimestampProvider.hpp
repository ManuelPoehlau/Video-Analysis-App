#pragma once
//
// PlaybackTimestampProvider.hpp
//
// Duenner Adapter: implementiert analysis::ITimestampProvider auf Basis von
// PlaybackController::frameAt(). Lebt bewusst HIER (im rbe-Namespace, neben
// VideoViewer), nicht im /analysis-Modul selbst - das Analyse-Modul kennt
// weiterhin nur die abstrakte ITimestampProvider-Schnittstelle, nicht
// PlaybackController/RingBufferEngine/Frame.
//
// Zeitbasis: FrameMeta::captureTime ist ein std::chrono::steady_clock::
// time_point (monotone Uhr, kein Kalenderdatum). timestampSeconds() liefert
// daher keinen "echten" Sekunden-seit-1970-Wert, sondern Sekunden seit dem
// (beliebigen) Epoch von steady_clock. Das ist fuer die Zeitmessung egal,
// da AnalysisTimeMeasurement ohnehin nur die DIFFERENZ zweier Zeitstempel
// bildet - nur der Startpunkt ist willkuerlich, der Abstand ist korrekt.

#include "rbe/PlaybackController.hpp"
#include "analysis/ITimestampProvider.h"

namespace rbe {

class PlaybackTimestampProvider : public analysis::ITimestampProvider {
public:
    explicit PlaybackTimestampProvider(PlaybackController& playback)
        : playback_(playback) {}

    double timestampSeconds(analysis::SequenceNumber sequence) const override {
        auto frame = playback_.frameAt(static_cast<uint64_t>(sequence));
        if (!frame) {
            // Frame ist nicht (mehr) im Ringpuffer vorhanden (z.B. laenger
            // als die Pufferlaenge her). Bekannte Einschraenkung: liefert in
            // diesem Fall 0.0, wodurch die Zeitdifferenz falsch wuerde.
            // In der Praxis unkritisch, da Zeitmessungen laut Konzept waehrend
            // der eingefrorenen Analyse-Pause innerhalb des Puffers erfolgen.
            return 0.0;
        }

        return std::chrono::duration<double>(
                   frame->meta().captureTime.time_since_epoch())
            .count();
    }

private:
    PlaybackController& playback_;
};

} // namespace rbe
