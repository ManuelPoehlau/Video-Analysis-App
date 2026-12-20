#pragma once
//
// AnalysisTypes.h
//
// Reines Datenmodell fuer das Analyse-Overlay.
// Bewusst OHNE jede Abhaengigkeit zu RingBufferEngine, PlaybackController,
// VideoCaptureSource oder GDI. Nur einfache Datenstrukturen + IDs.
//
// Wichtig: Koordinaten werden immer in FRAME-Pixelkoordinaten gespeichert,
// nicht in Fenster-/Client-Koordinaten. Die Umrechnung Frame <-> Fenster
// passiert ausschliesslich an der Renderer-/Eingabe-Grenze (siehe
// AnalysisRenderer / AnalysisTool), niemals im Datenmodell selbst.
//

#include <cstdint>
#include <string>

namespace analysis {

// Sequenznummer eines Frames, wie sie auch der PlaybackController verwendet.
// Die Analyse kennt nur diesen rohen Zahlenwert, keine Frame-/Bildinhalte.
using SequenceNumber = std::uint64_t;

using ObjectId = std::uint32_t;
constexpr ObjectId kInvalidObjectId = 0;

enum class AnalysisObjectType {
    Point,
    Line,
    Angle,
    TimeMark,
    HorizontalLine,
    VerticalLine,
};

// Sichtbarkeits-/Persistenzverhalten eines Analyseobjekts, unabhaengig vom
// Objekttyp. Wird beim Erstellen einmalig festgelegt und aendert sich
// danach nicht mehr von selbst (auch nicht, wenn der Nutzer spaeter den
// Persistenz-Modus im Tool umschaltet - das betrifft nur NEU erstellte
// Objekte).
//
//   Frame:      nur auf genau boundSequence sichtbar (bzw. bei
//               AnalysisTimeMark: sequenceB).
//   Persistent: sichtbar ab boundSequence (bzw. sequenceB) und auf allen
//               spaeteren Sequenzen, bis das Objekt geloescht wird.
//   BufferWide: sichtbar auf JEDER aktuell abspielbaren Sequenz, auch auf
//               Sequenzen VOR boundSequence (z.B. eine Ellbogenhoehen-Linie
//               bei Wurf 2 gezeichnet, aber auch bei Wurf 1 sichtbar, wenn
//               dorthin zurueckgescrubbt wird). Braucht dafuer keine
//               Kenntnis der tatsaechlichen Ringbuffer-Grenzen: eine
//               Sequenz, fuer die ueberhaupt ein Frame angezeigt wird, ist
//               per Definition bereits eine gueltige, aktuell verfuegbare
//               Sequenz - "immer sichtbar" ist daher fuer diesen Modus
//               gleichbedeutend mit "ueber den gesamten aktuell
//               verfuegbaren Ringbuffer sichtbar", ganz ohne Kopplung an
//               PlaybackController/RingBufferEngine.
//
// Bewusst (noch) keine zeitbasierte Dauer und kein Tracking - nur diese
// drei framebasierten Modi.
enum class PersistenceMode {
    Frame,
    Persistent,
    BufferWide,
};

// Ein einzelner, frei setzbarer/verschiebbarer Messpunkt.
struct AnalysisPoint {
    ObjectId id = kInvalidObjectId;
    SequenceNumber boundSequence = 0;
    PersistenceMode persistence = PersistenceMode::Frame;
    double x = 0.0; // Frame-Pixelkoordinaten
    double y = 0.0;
    std::string label; // optional, spaeter nutzbar (z.B. "Ellbogen")
};

// Eine Linie referenziert zwei vorhandene Punkte statt eigene Koordinaten
// zu duplizieren. So bleibt ein gemeinsamer Endpunkt (z.B. bei einem Winkel)
// automatisch konsistent, wenn er verschoben wird.
//
// Die Persistenz der Linie ist bewusst UNABHAENGIG von der Persistenz ihrer
// referenzierten Punkte - eine dauerhafte Linie kann z.B. zwei Punkte
// referenzieren, die selbst nur framegebunden sind (die Punkte werden vom
// Renderer ohnehin per Id direkt nachgeschlagen, nicht ueber eine
// sequenzgefilterte Liste - siehe AnalysisRenderer::drawLine()).
struct AnalysisLine {
    ObjectId id = kInvalidObjectId;
    SequenceNumber boundSequence = 0;
    PersistenceMode persistence = PersistenceMode::Frame;
    ObjectId pointAId = kInvalidObjectId;
    ObjectId pointBId = kInvalidObjectId;
};

// Winkel am mittleren Punkt (vertex), aufgespannt durch die beiden
// Schenkel vertex->pointA und vertex->pointB. Persistenz ebenso unabhaengig
// von den referenzierten Punkten (siehe AnalysisLine oben).
//
// Before/After-Vergleich beim Editieren (siehe AnalysisTool::
// beginEditSelectedAngle()): bewusst OHNE zweite Winkelverwaltung geloest -
// die "vorherige" Geometrie wird direkt hier als eingefrorene Koordinaten
// gespeichert (kein Bezug auf lebende Punkte, damit sich die BEFORE-Ansicht
// nicht mitbewegt, wenn die aktuellen Punkte pointAId/vertexId/pointBId
// danach weiter verschoben werden). hasPreviousVersion = false bedeutet:
// normaler, noch nie editierter Winkel, kein Vergleich vorhanden.
struct AnalysisAngle {
    ObjectId id = kInvalidObjectId;
    SequenceNumber boundSequence = 0;
    PersistenceMode persistence = PersistenceMode::Frame;
    ObjectId pointAId = kInvalidObjectId;
    ObjectId vertexId = kInvalidObjectId;
    ObjectId pointBId = kInvalidObjectId;

    bool hasPreviousVersion = false;
    double previousPointAX = 0.0;
    double previousPointAY = 0.0;
    double previousVertexX = 0.0;
    double previousVertexY = 0.0;
    double previousPointBX = 0.0;
    double previousPointBY = 0.0;
};

// Zeitmessung zwischen zwei Sequenznummern. Braucht keine Punkte.
//
// Sichtbarkeits-/Persistenzreferenz ist sequenceB (der Abschlusszeitpunkt
// der Messung, also der Frame, an dem O gedrueckt wurde) - sequenceA ist
// nur der Startpunkt der MESSUNG, nicht der Erstellungszeitpunkt des
// fertigen Objekts. Kein zusaetzliches Feld noetig.
struct AnalysisTimeMark {
    ObjectId id = kInvalidObjectId;
    PersistenceMode persistence = PersistenceMode::Frame;
    std::string label;
    SequenceNumber sequenceA = 0;
    SequenceNumber sequenceB = 0;
};

// Horizontale bzw. vertikale Referenz-/Gridlinie, die ueber die gesamte
// verfuegbare Videoflaeche laeuft (nicht nur ein begrenztes Segment wie
// AnalysisLine). Braucht daher nur eine einzelne Koordinate statt zweier
// Punkte - x/y in Frame-Pixelkoordinaten, wie ueberall sonst im Datenmodell.
//
// Gridlines sind bewusst GRUNDSAETZLICH zeitunabhaengig (kein
// PersistenceMode-Feld) - einmal gesetzt, sind sie auf jeder Playback-
// Position sichtbar, solange sie nicht geloescht werden. boundSequence
// bleibt als reine Erstellungs-Information erhalten (z.B. fuer eine
// spaetere Anzeige "erstellt bei Sequenz X"), hat aber keinen Einfluss auf
// die Sichtbarkeit - siehe AnalysisStore::allHorizontalLineIds()/
// allVerticalLineIds().
struct AnalysisHorizontalLine {
    ObjectId id = kInvalidObjectId;
    SequenceNumber boundSequence = 0;
    double y = 0.0; // Frame-Pixelkoordinate
};

struct AnalysisVerticalLine {
    ObjectId id = kInvalidObjectId;
    SequenceNumber boundSequence = 0;
    double x = 0.0; // Frame-Pixelkoordinate
};

} // namespace analysis
