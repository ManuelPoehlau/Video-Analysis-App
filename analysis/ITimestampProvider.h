#pragma once
//
// ITimestampProvider.h
//
// Abstrakte Schnittstelle: "gib mir den Zeitstempel (in Sekunden) zu einer
// gegebenen Sequenznummer". Das Analyse-Modul kennt nur dieses Interface,
// nicht die RingBufferEngine oder den PlaybackController.
//
// Im echten System wird spaeter ein duenner Adapter diese Schnittstelle
// mit den tatsaechlichen Timestamps aus dem PlaybackController befuellen
// (framegenau, nicht ueber eine angenommene FPS-Zahl geschaetzt). Im
// isolierten Testbed uebernimmt das eine simple Fake-Implementierung.
//

#include "AnalysisTypes.h"

namespace analysis {

class ITimestampProvider {
public:
    virtual ~ITimestampProvider() = default;

    virtual double timestampSeconds(SequenceNumber sequence) const = 0;
};

} // namespace analysis
