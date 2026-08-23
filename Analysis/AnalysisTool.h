#pragma once
//
// AnalysisTool.h
//
// Kleine Zustandsmaschine, die Mausereignisse (bereits in Fenster-
// Client-Koordinaten) entgegennimmt und daraus Aenderungen am
// AnalysisStore macht. Kennt kein GDI, kein Windows-Fensterhandle -
// der Viewer/Testbed reicht nur Koordinaten + FrameViewport durch.
//
// Phase 1 unterstuetzt genau zwei Aktionen:
//   - Klick auf freie Flaeche im Modus PlacingPoint => neuer Punkt
//   - Klick auf/nahe einem vorhandenen Punkt => Drag (Verschieben)
//
// Linie/Winkel/Zeitmessung (Phase 2-4) kommen als weitere ToolMode-Werte
// dazu, ohne dass sich an diesem Grundgeruest etwas aendern muss.
//

#include "AnalysisSelection.h"
#include "AnalysisStore.h"
#include "AnalysisViewport.h"

#include <optional>

namespace analysis {

enum class ToolMode {
    None,
    PlacingPoint,
    DrawingLine,
    MeasuringAngle,
    Selecting,
    DrawingHorizontalGridline,
    DrawingVerticalGridline,
};

class AnalysisTool {
public:
    explicit AnalysisTool(AnalysisStore& store) : store_(store) {}

    void setMode(ToolMode mode) {
        mode_ = mode;
        pendingLineStartId_ = kInvalidObjectId;
        pendingAngleStage_ = 0;
        pendingAnglePointAId_ = kInvalidObjectId;
        pendingAngleVertexId_ = kInvalidObjectId;
        // Modus-Wechsel setzt Hover/Auswahl zurueck - Auswahl ist nur
        // innerhalb von ToolMode::Selecting sinnvoll interpretierbar.
        selection_.clear();
        selection_.hovered = HoveredObject{};
        // Ein evtl. laufender Gridline-Drag wird beim Moduswechsel bewusst
        // verworfen statt automatisch fertigzustellen - konsistent damit,
        // dass ein Moduswechsel auch pendingLineStartId_/pendingAngleStage_
        // oben verwirft.
        gridlineDragActive_ = false;
    }
    ToolMode mode() const { return mode_; }

    void setCurrentSequence(SequenceNumber sequence) { currentSequence_ = sequence; }
    SequenceNumber currentSequence() const { return currentSequence_; }

    // Persistenz-Modus fuer NEU erstellte Objekte (Punkt/Linie/Winkel/
    // Zeitmessung; Gridlines nehmen NICHT teil - siehe AnalysisTypes.h,
    // sie sind strukturell immer zeitunabhaengig). Aendert NICHT die
    // Persistenz bereits vorhandener Objekte - die behalten den Modus, der
    // bei ihrer Erstellung aktiv war.
    void setPersistenceMode(PersistenceMode mode) { persistenceMode_ = mode; }
    PersistenceMode persistenceMode() const { return persistenceMode_; }

    // windowX/windowY: Client-Koordinaten des Mausklicks.
    // shiftHeld: nur fuer ToolMode::Selecting relevant (Mehrfachauswahl),
    // andere Modi ignorieren den Parameter.
    // ctrlHeld: Strg(+Shift)+Klick wechselt UNABHAENGIG vom aktuellen
    // mode_ temporaer in die Auswahl-Interaktion (siehe onMouseDown() in
    // der .cpp) - der eigentliche Werkzeug-Modus bleibt fuer den naechsten
    // normalen Klick unveraendert.
    void onMouseDown(double windowX, double windowY, const FrameViewport& viewport,
                      bool shiftHeld = false, bool ctrlHeld = false);
    // ctrlHeld: aktiviert Hover-Tracking auch AUSSERHALB von
    // ToolMode::Selecting (siehe onMouseDown/ctrlHeld oben) - so laesst
    // sich vor einem Strg+Klick schon sehen, welches Objekt getroffen wird.
    // Rueckgabe: true, wenn sich optisch etwas geaendert hat (Drag-Position,
    // Gridline-Vorschau oder Hover) - Aufrufer sollten dann neu zeichnen,
    // ansonsten kann das InvalidateRect entfallen.
    bool onMouseMove(double windowX, double windowY, const FrameViewport& viewport,
                      bool ctrlHeld = false);
    void onMouseUp();

    bool isDragging() const { return draggingPointId_ != kInvalidObjectId; }

    // Waehrend DrawingLine: Id des ersten bereits gewaehlten Punkts, oder
    // kInvalidObjectId, falls noch kein erster Punkt gewaehlt wurde.
    // Nuetzlich fuer den Renderer, um z.B. den gewaehlten Startpunkt
    // optisch hervorzuheben (aktuell nicht genutzt, aber vorbereitet).
    ObjectId pendingLineStartId() const { return pendingLineStartId_; }

    // Waehrend MeasuringAngle: wie viele der drei Klicks (pointA, vertex,
    // pointB) schon erfolgt sind (0-2). Fuer Status-Anzeigen im UI.
    int pendingAngleStage() const { return pendingAngleStage_; }

    // --- Zeitmessung ----------------------------------------------------
    //
    // Unabhaengig vom aktuellen ToolMode nutzbar (kein Maus-Tool, sondern
    // an "aktuelle Sequenz" gekoppelt - im echten System z.B. ueber zwei
    // Buttons "Start markieren"/"Ende markieren" waehrend der Wiedergabe).

    // Markiert die aktuelle Sequenz als Start eines neuen Zeitintervalls.
    void markTimeStart();

    // Markiert die aktuelle Sequenz als Ende und legt bei vorhandenem
    // Start einen AnalysisTimeMark im Store an. Liefert dessen Id, oder
    // kInvalidObjectId, falls kein Start markiert war.
    ObjectId markTimeEnd();

    bool hasPendingTimeStart() const { return pendingTimeStartSequence_.has_value(); }

    // --- Auswahl/Loeschen (Punkt/Linie/Winkel) ---------------------------
    //
    // Nur in ToolMode::Selecting aktiv bedienbar (Klicks/Hover), aber der
    // aktuelle Zustand bleibt auch beim Verlassen des Modus lesbar (wird
    // aber von setMode() geleert - siehe oben). Zeitmessungen sind hier
    // bewusst nicht vertreten (keine Bildposition, siehe AnalysisSelection.h).

    const AnalysisSelectionState& selection() const { return selection_; }

    // Loescht alle aktuell ausgewaehlten Objekte aus dem Store und leert
    // die Auswahl anschliessend. Beim Loeschen einer Linie/eines Winkels
    // werden deren referenzierte Punkte danach automatisch mit entfernt,
    // sofern sie nicht noch von einer anderen VERBLIEBENEN Linie/einem
    // anderen Winkel referenziert werden (siehe AnalysisStore::
    // isPointReferenced()). Umgekehrt gilt weiterhin: das direkte Loeschen
    // eines Punktes (ohne zugehoerige Linie/Winkel in der Auswahl)
    // kaskadiert NICHT auf Linien/Winkel, die ihn referenzieren - die
    // AnalysisStore-Regel dafuer bleibt unveraendert.
    void deleteSelection();

    // --- Grid-/Referenzlinien --------------------------------------------
    //
    // Platzierung per Klick+Drag in ToolMode::DrawingHorizontalGridline/
    // DrawingVerticalGridline: onMouseDown() startet den Drag, onMouseMove()
    // aktualisiert die Vorschau-Koordinate, onMouseUp() legt die fertige
    // Linie im Store an. Ein Klick ohne Bewegung platziert die Linie an der
    // Klickposition (Drag ist optionale Verfeinerung, kein Muss).

    bool isDraggingGridline() const { return gridlineDragActive_; }

    // Aktueller Vorschauzustand fuer den Renderer - inaktiv, wenn gerade
    // kein Gridline-Drag laeuft.
    GridlinePreview gridlinePreview() const {
        GridlinePreview preview;
        preview.active = gridlineDragActive_;
        preview.horizontal = (mode_ == ToolMode::DrawingHorizontalGridline);
        preview.coordinate = previewCoordinate_;
        return preview;
    }

    // --- Winkel editieren (Before/After) ---------------------------------
    //
    // Voraussetzung: genau EIN Winkel ist aktuell ausgewaehlt (siehe
    // selection().selectedAngleIds), sonst No-Op mit Rueckgabe false. Friert
    // die aktuelle Geometrie (Positionen von pointAId/vertexId/pointBId) als
    // "Before" im Winkel-Objekt selbst ein (siehe AnalysisAngle in
    // AnalysisTypes.h - bewusst keine zweite Winkelverwaltung) und wechselt
    // in ToolMode::PlacingPoint, damit die vorhandene Punkt-Drag-Logik ganz
    // normal zum Bearbeiten der (jetzt "After"-)Geometrie genutzt werden
    // kann. Erneutes Aufrufen (z.B. ein zweites Mal editieren) ueberschreibt
    // die eingefrorene Before-Geometrie mit dem zuletzt aktuellen Stand -
    // es wird bewusst nur EINE Vergleichsebene gehalten, keine Historie.
    bool beginEditSelectedAngle();

private:
    AnalysisStore& store_;
    ToolMode mode_ = ToolMode::None;
    SequenceNumber currentSequence_ = 0;
    PersistenceMode persistenceMode_ = PersistenceMode::Frame;

    ObjectId draggingPointId_ = kInvalidObjectId;
    ObjectId pendingLineStartId_ = kInvalidObjectId;

    // Reihenfolge der Klicks in MeasuringAngle: pointA -> vertex -> pointB
    // (entspricht z.B. Schulter -> Ellbogen -> Hand aus der Darts-Analyse).
    int pendingAngleStage_ = 0;
    ObjectId pendingAnglePointAId_ = kInvalidObjectId;
    ObjectId pendingAngleVertexId_ = kInvalidObjectId;

    std::optional<SequenceNumber> pendingTimeStartSequence_;

    AnalysisSelectionState selection_;

    // Gridline-Drag-Zustand (siehe Kommentare oben bei den oeffentlichen
    // Gridline-Methoden). previewCoordinate_ ist je nach mode_ eine Y- oder
    // X-Frame-Koordinate.
    bool gridlineDragActive_ = false;
    double previewCoordinate_ = 0.0;

    void onMouseDownPlacingPoint(double frameX, double frameY, const FrameViewport& viewport);
    void onMouseDownDrawingLine(double frameX, double frameY, const FrameViewport& viewport);
    void onMouseDownMeasuringAngle(double frameX, double frameY, const FrameViewport& viewport);
    void onMouseDownSelecting(double frameX, double frameY, const FrameViewport& viewport,
                               bool shiftHeld);
    void onMouseDownHorizontalGridline(double frameX, double frameY);
    void onMouseDownVerticalGridline(double frameX, double frameY);

    // Klick-Toleranz in Fenster-Pixeln fuer den Hit-Test auf vorhandene
    // Punkte/Linien/Winkel-Schenkel.
    static constexpr double kHitTestWindowTolerance = 10.0;

    // Sucht den naechstgelegenen Punkt der aktuellen Sequenz innerhalb der
    // Toleranz. Liefert kInvalidObjectId, falls keiner nahe genug ist.
    ObjectId hitTestPoint(double frameX, double frameY, const FrameViewport& viewport) const;

    // Analog zu hitTestPoint, aber gegen die Strecke zwischen den beiden
    // referenzierten Punkten einer Linie bzw. gegen beide Schenkel eines
    // Winkels getestet (Punkt-zu-Strecke-Distanz).
    ObjectId hitTestLine(double frameX, double frameY, const FrameViewport& viewport) const;
    ObjectId hitTestAngle(double frameX, double frameY, const FrameViewport& viewport) const;

    // Gridlines: Distanz nur entlang der jeweils relevanten Achse (Y bzw.
    // X), da die Linie die gesamte Breite/Hoehe durchquert.
    ObjectId hitTestHorizontalLine(double frameY, const FrameViewport& viewport) const;
    ObjectId hitTestVerticalLine(double frameX, const FrameViewport& viewport) const;

    // Kombinierter Hit-Test in Prioritaetsreihenfolge Punkt > Linie > Winkel
    // > horizontale Gridline > vertikale Gridline (kleinere/praezisere
    // Ziele haben Vorrang - Gridlines durchqueren die gesamte Flaeche und
    // wuerden sonst alles andere verdecken). Fuer Hover (onMouseMove) und
    // Klick-Auswahl (onMouseDownSelecting) gleichermassen genutzt.
    HoveredObject hitTestAny(double frameX, double frameY, const FrameViewport& viewport) const;

    void addToSelection(const HoveredObject& obj);
    void removeFromSelection(const HoveredObject& obj);
    bool isSelected(const HoveredObject& obj) const;
};

} // namespace analysis
