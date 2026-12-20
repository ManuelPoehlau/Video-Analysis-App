#pragma once
//
// AnalysisTimeMeasurement.h
//
// Analyse-LOGIK fuer Zeitmessung, bewusst getrennt vom Datenmodell
// (AnalysisTimeMark speichert nur zwei rohe Sequenznummern) und vom
// Rendering. Nutzt ausschliesslich ITimestampProvider, um die eigentliche
// Zeitdifferenz zu berechnen - keine angenommene FPS-Zahl an dieser Stelle.
//

#include "AnalysisTypes.h"
#include "ITimestampProvider.h"

#include <cstdint>

namespace analysis {

// Liefert die Zeitdifferenz in Sekunden zwischen den beiden Sequenzen
// eines AnalysisTimeMark, auf Basis echter Zeitstempel des uebergebenen
// Providers (nicht auf Basis einer angenommenen FPS-Zahl).
double computeTimeMarkDurationSeconds(const AnalysisTimeMark& mark,
                                       const ITimestampProvider& provider);

// Zusaetzlich die reine Frame-Differenz (nur zur Anzeige/Debugging nuetzlich,
// nicht fuer die Zeitberechnung selbst verwendet).
std::int64_t timeMarkFrameSpan(const AnalysisTimeMark& mark);

} // namespace analysis
