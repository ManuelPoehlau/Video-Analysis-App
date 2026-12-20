#pragma once
//
// AnalysisStore.h
//
// Haelt alle Analyseobjekte und beantwortet die zentrale Frage:
// "Welche Objekte sind auf Sequenznummer N sichtbar?"
//
// Sichtbarkeits-/Persistenzlogik (siehe PersistenceMode in AnalysisTypes.h):
//   Frame:      sequence == boundSequence (exakter Match)
//   Persistent: boundSequence <= sequence (ab Erstellung sichtbar)
//   BufferWide: immer sichtbar, unabhaengig von sequence/boundSequence
//
// Grid-/Referenzlinien (AnalysisHorizontalLine/AnalysisVerticalLine) nehmen
// an dieser Persistenz-Logik gar nicht erst teil - sie sind strukturell
// zeitunabhaengig (kein PersistenceMode-Feld) und werden ueber
// allHorizontalLineIds()/allVerticalLineIds() abgefragt, nicht ueber ein
// *ForSequence()-Pendant.
//
// Die *ForSequence()-Lookups sind bewusst ein einfacher linearer Scan statt
// einer vorberechneten Sequenz->Ids-Index-Struktur: bei den hier erwarteten
// Groessenordnungen (zehn bis vielleicht hundert Punkte, deutlich weniger
// Linien/Winkel/Zeitmessungen pro Analyse-Session) ist das performanzmaessig
// irrelevant, macht die Persistenz-Logik dafuer an einer einzigen klaren
// Stelle sichtbar statt verteilt auf Add/Remove-Bucket-Pflege.
//

#include "AnalysisTypes.h"

#include <optional>
#include <unordered_map>
#include <vector>

namespace analysis {

class AnalysisStore {
public:
    // --- Points ---------------------------------------------------------

    // Legt einen neuen Punkt an der gegebenen Sequenz an und liefert seine Id.
    ObjectId addPoint(SequenceNumber sequence, double x, double y,
                       PersistenceMode persistence = PersistenceMode::Frame);

    // Liefert einen Zeiger auf den Punkt oder nullptr, falls unbekannt.
    // Der Zeiger bleibt gueltig, bis der Store veraendert wird (kein Erase
    // waehrend Iteration ueber diesen Zeiger).
    AnalysisPoint* findPoint(ObjectId id);
    const AnalysisPoint* findPoint(ObjectId id) const;

    // Entfernt einen Punkt. Bewusst UNVERAENDERTES Verhalten gegenueber vor
    // der Persistenz-Aenderung: Linien/Winkel, die diesen Punkt referenzieren,
    // werden hier NICHT mitgeloescht oder angepasst - sie bleiben im Store
    // bestehen und der Renderer ueberspringt sie beim Zeichnen still, wenn
    // ein referenzierter Punkt fehlt (siehe AnalysisRenderer::drawLine()/
    // drawAngle()). Kein kaskadierendes Loeschen, wie schon vor Phase 5.
    void removePoint(ObjectId id);

    // Alle Punkte, die auf dieser Sequenznummer sichtbar sind (siehe
    // Sichtbarkeitsregeln oben).
    std::vector<ObjectId> pointsForSequence(SequenceNumber sequence) const;

    // --- Lines ------------------------------------------------------------

    // Legt eine neue Linie zwischen zwei vorhandenen Punkten an. Die
    // Sequenz wird von pointAId uebernommen (beide Punkte muessen ohnehin
    // an derselben Sequenz haengen, da sie im selben Tool-Vorgang entstehen).
    ObjectId addLine(SequenceNumber sequence, ObjectId pointAId, ObjectId pointBId,
                      PersistenceMode persistence = PersistenceMode::Frame);

    AnalysisLine* findLine(ObjectId id);
    const AnalysisLine* findLine(ObjectId id) const;

    // Entfernt nur die Linie selbst, referenzierte Punkte bleiben unberuehrt
    // (gleiches Prinzip wie removePoint() oben).
    void removeLine(ObjectId id);

    std::vector<ObjectId> linesForSequence(SequenceNumber sequence) const;

    // --- Angles -------------------------------------------------------

    // Winkel am mittleren Punkt (vertex), aufgespannt durch die Schenkel
    // vertex->pointA und vertex->pointB. Referenziert drei vorhandene Punkte,
    // genau wie AnalysisLine zwei referenziert.
    ObjectId addAngle(SequenceNumber sequence, ObjectId pointAId, ObjectId vertexId,
                       ObjectId pointBId, PersistenceMode persistence = PersistenceMode::Frame);

    AnalysisAngle* findAngle(ObjectId id);
    const AnalysisAngle* findAngle(ObjectId id) const;

    // Entfernt nur den Winkel selbst, referenzierte Punkte bleiben unberuehrt
    // (gleiches Prinzip wie removePoint() oben).
    void removeAngle(ObjectId id);

    std::vector<ObjectId> anglesForSequence(SequenceNumber sequence) const;

    // Prueft, ob ein Punkt noch von mindestens einer Linie oder einem
    // Winkel referenziert wird. Der Store selbst kaskadiert beim Loeschen
    // weiterhin NICHT (siehe removePoint() oben) - diese Methode ist ein
    // reines Hilfsmittel fuer Aufrufer (z.B. AnalysisTool::deleteSelection()),
    // die verwaiste Punkte nach dem Loeschen einer Linie/eines Winkels
    // gezielt selbst aufraeumen wollen, ohne dabei noch anderweitig
    // genutzte Punkte mitzureissen.
    bool isPointReferenced(ObjectId pointId) const;

    // --- Zeitmessungen ------------------------------------------------
    //
    // Sichtbarkeitsreferenz ist sequenceB (Abschluss der Messung, siehe
    // AnalysisTypes.h), nicht sequenceA (nur der Messstart).

    ObjectId addTimeMark(SequenceNumber sequenceA, SequenceNumber sequenceB,
                         const std::string& label = "",
                         PersistenceMode persistence = PersistenceMode::Frame);

    AnalysisTimeMark* findTimeMark(ObjectId id);
    const AnalysisTimeMark* findTimeMark(ObjectId id) const;

    void removeTimeMark(ObjectId id);

    std::vector<ObjectId> allTimeMarkIds() const;

    // Alle Zeitmessungen, die auf dieser Sequenznummer sichtbar sind
    // (Sichtbarkeitsregeln wie oben, anhand von sequenceB).
    std::vector<ObjectId> timeMarksForSequence(SequenceNumber sequence) const;

    // --- Grid-/Referenzlinien -------------------------------------------
    //
    // Laufen ueber die gesamte verfuegbare Videoflaeche (siehe
    // AnalysisRenderer), brauchen daher nur eine einzelne Koordinate statt
    // zweier Punkte. Bewusst KEIN PersistenceMode-Parameter (siehe
    // AnalysisTypes.h) - Gridlines sind strukturell zeitunabhaengig, daher
    // liefern die Lookups unten immer ALLE vorhandenen Gridlines, ganz ohne
    // Sequenzbezug.

    ObjectId addHorizontalLine(SequenceNumber sequence, double y);
    AnalysisHorizontalLine* findHorizontalLine(ObjectId id);
    const AnalysisHorizontalLine* findHorizontalLine(ObjectId id) const;
    void removeHorizontalLine(ObjectId id);
    std::vector<ObjectId> allHorizontalLineIds() const;

    ObjectId addVerticalLine(SequenceNumber sequence, double x);
    AnalysisVerticalLine* findVerticalLine(ObjectId id);
    const AnalysisVerticalLine* findVerticalLine(ObjectId id) const;
    void removeVerticalLine(ObjectId id);
    std::vector<ObjectId> allVerticalLineIds() const;

    // --- generisch --------------------------------------------------------

    std::size_t pointCount() const { return points_.size(); }
    std::size_t lineCount() const { return lines_.size(); }
    std::size_t angleCount() const { return angles_.size(); }
    std::size_t timeMarkCount() const { return timeMarks_.size(); }
    std::size_t horizontalLineCount() const { return horizontalLines_.size(); }
    std::size_t verticalLineCount() const { return verticalLines_.size(); }

private:
    ObjectId nextId_ = 1;

    std::unordered_map<ObjectId, AnalysisPoint> points_;
    std::unordered_map<ObjectId, AnalysisLine> lines_;
    std::unordered_map<ObjectId, AnalysisAngle> angles_;
    std::unordered_map<ObjectId, AnalysisTimeMark> timeMarks_;
    std::unordered_map<ObjectId, AnalysisHorizontalLine> horizontalLines_;
    std::unordered_map<ObjectId, AnalysisVerticalLine> verticalLines_;
};

} // namespace analysis
