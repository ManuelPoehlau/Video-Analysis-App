// Natives Test-Programm (kein Windows/GDI noetig) fuer die reine Logik in
// AnalysisStore/AnalysisTool. Deckt die Testfaelle A-F aus dem Auftrag ab.

#include "AnalysisStore.h"
#include "AnalysisTool.h"

#include <cstdio>
#include <cstdlib>

using namespace analysis;

namespace {

int g_failures = 0;

void expect(bool condition, const char* description) {
    if (!condition) {
        std::printf("FAIL: %s\n", description);
        ++g_failures;
    } else {
        std::printf("ok:   %s\n", description);
    }
}

bool contains(const std::vector<ObjectId>& ids, ObjectId id) {
    for (ObjectId candidate : ids) {
        if (candidate == id) return true;
    }
    return false;
}

} // namespace

int main() {
    // --- Test A: Snapshot (FRAME) auf Frame 100 ---------------------------
    {
        AnalysisStore store;
        ObjectId id = store.addPoint(100, 10.0, 20.0, PersistenceMode::Frame);

        expect(contains(store.pointsForSequence(100), id), "A: Frame-Punkt sichtbar auf Erstellungsframe 100");
        expect(!contains(store.pointsForSequence(99), id), "A: Frame-Punkt NICHT sichtbar auf Frame 99 (davor)");
        expect(!contains(store.pointsForSequence(101), id), "A: Frame-Punkt NICHT sichtbar auf Frame 101 (danach)");
    }

    // --- Test B: PERSISTENT auf Frame 100 ----------------------------------
    {
        AnalysisStore store;
        ObjectId id = store.addPoint(100, 10.0, 20.0, PersistenceMode::Persistent);

        expect(!contains(store.pointsForSequence(99), id), "B: Persistent-Punkt NICHT sichtbar VOR Erstellung (99)");
        expect(contains(store.pointsForSequence(100), id), "B: Persistent-Punkt sichtbar auf Erstellungsframe 100");
        expect(contains(store.pointsForSequence(150), id), "B: Persistent-Punkt sichtbar auf spaeterem Frame 150");
    }

    // --- Test C: BUFFER-WIDE auf Frame 500 ---------------------------------
    {
        AnalysisStore store;
        ObjectId id = store.addPoint(500, 10.0, 20.0, PersistenceMode::BufferWide);

        expect(contains(store.pointsForSequence(100), id), "C: BufferWide-Punkt sichtbar auf Frame 100 (VOR Erstellung)");
        expect(contains(store.pointsForSequence(500), id), "C: BufferWide-Punkt sichtbar auf Erstellungsframe 500");
        expect(contains(store.pointsForSequence(700), id), "C: BufferWide-Punkt sichtbar auf Frame 700 (danach)");
    }

    // --- Test D: Gridline immer sichtbar, unabhaengig von der Sequenz -----
    {
        AnalysisStore store;
        ObjectId hId = store.addHorizontalLine(500, 42.0);
        ObjectId vId = store.addVerticalLine(500, 99.0);

        expect(contains(store.allHorizontalLineIds(), hId), "D: Horizontale Gridline in allHorizontalLineIds()");
        expect(contains(store.allVerticalLineIds(), vId), "D: Vertikale Gridline in allVerticalLineIds()");
        // allHorizontalLineIds()/allVerticalLineIds() nehmen gar keinen
        // Sequenz-Parameter mehr entgegen - das ALLEIN beweist bereits die
        // Sequenz-Unabhaengigkeit strukturell (kein Weg, sie zu filtern).
        expect(store.horizontalLineCount() == 1 && store.verticalLineCount() == 1,
               "D: Gridlines unveraendert im Store vorhanden (kein Sequenzbezug moeglich)");
    }

    // --- Test E: Winkel editieren (Before/After) ---------------------------
    {
        AnalysisStore store;
        AnalysisTool tool(store);

        // Koordinaten bewusst weit auseinander gewaehlt, damit der Klick-
        // Punkt in der Mitte eines Schenkels deutlich ausserhalb der
        // Punkt-Hit-Toleranz (10 Fenster-Pixel) beider Endpunkte liegt -
        // sonst wuerde hitTestPoint (hoehere Prioritaet als hitTestAngle)
        // faelschlich den Punkt statt des Winkels treffen.
        ObjectId pA = store.addPoint(100, 0.0, 0.0, PersistenceMode::Persistent);
        ObjectId pVertex = store.addPoint(100, 100.0, 0.0, PersistenceMode::Persistent);
        ObjectId pB = store.addPoint(100, 100.0, 100.0, PersistenceMode::Persistent);
        ObjectId angleId = store.addAngle(100, pA, pVertex, pB, PersistenceMode::Persistent);

        FrameViewport vp;
        vp.windowLeft = 0; vp.windowTop = 0; vp.windowWidth = 300; vp.windowHeight = 300;
        vp.frameWidth = 300; vp.frameHeight = 300;

        tool.setMode(ToolMode::Selecting);
        tool.setCurrentSequence(100);
        tool.onMouseDown(50.0, 0.0, vp); // Mitte des Schenkels vertex->pA (50 Einheiten von beiden entfernt)

        expect(tool.selection().isAngleSelected(angleId), "E: Winkel per Klick in Selecting-Modus ausgewaehlt");

        bool editStarted = tool.beginEditSelectedAngle();
        expect(editStarted, "E: beginEditSelectedAngle() erfolgreich bei genau einem ausgewaehlten Winkel");
        expect(tool.mode() == ToolMode::PlacingPoint, "E: Modus wechselt automatisch zu PlacingPoint nach Edit-Start");

        const AnalysisAngle* angleBeforeMove = store.findAngle(angleId);
        expect(angleBeforeMove && angleBeforeMove->hasPreviousVersion,
               "E: hasPreviousVersion nach Edit-Start gesetzt");
        expect(angleBeforeMove && angleBeforeMove->previousVertexX == 100.0 &&
                   angleBeforeMove->previousVertexY == 0.0,
               "E: eingefrorene Before-Geometrie entspricht der urspruenglichen Position");

        // Jetzt "scrubben" zu Position B und den Scheitelpunkt verschieben
        // (simuliert das Editieren der After-Geometrie per Drag).
        tool.setCurrentSequence(150);
        tool.onMouseDown(100.0, 0.0, vp); // trifft exakt den Scheitelpunkt -> Drag startet
        tool.onMouseMove(150.0, 20.0, vp); // an neue Position ziehen
        tool.onMouseUp();

        const AnalysisPoint* liveVertex = store.findPoint(pVertex);
        expect(liveVertex && liveVertex->x == 150.0 && liveVertex->y == 20.0,
               "E: After-Geometrie (live Punkt) auf neue Position verschoben");

        const AnalysisAngle* angleAfterMove = store.findAngle(angleId);
        expect(angleAfterMove && angleAfterMove->hasPreviousVersion &&
                   angleAfterMove->previousVertexX == 100.0 && angleAfterMove->previousVertexY == 0.0,
               "E: Before-Geometrie bleibt trotz Verschieben der After-Geometrie unveraendert erhalten");
    }

    // --- Test F: Loeschen/Editieren funktionieren weiterhin korrekt -------
    {
        AnalysisStore store;
        AnalysisTool tool(store);

        // F1: Linie loeschen entfernt auch ihre (nicht anderweitig
        // genutzten) Endpunkte automatisch mit (Bugfix aus fruehrerer Runde).
        // Koordinaten bewusst weit auseinander (siehe Begruendung bei Test E).
        ObjectId p1 = store.addPoint(10, 0.0, 0.0);
        ObjectId p2 = store.addPoint(10, 100.0, 100.0);
        ObjectId lineId = store.addLine(10, p1, p2);

        FrameViewport vp;
        vp.windowLeft = 0; vp.windowTop = 0; vp.windowWidth = 300; vp.windowHeight = 300;
        vp.frameWidth = 300; vp.frameHeight = 300;

        tool.setMode(ToolMode::Selecting);
        tool.setCurrentSequence(10);
        tool.onMouseDown(50.0, 50.0, vp); // Linienmitte, ~70.7 Einheiten von beiden Punkten entfernt
        expect(tool.selection().isLineSelected(lineId), "F1: Linie per Klick ausgewaehlt");

        tool.deleteSelection();
        expect(store.findLine(lineId) == nullptr, "F1: Linie nach deleteSelection() entfernt");
        expect(store.findPoint(p1) == nullptr && store.findPoint(p2) == nullptr,
               "F1: verwaiste Endpunkte automatisch mitentfernt");

        // F2: gemeinsamer Punkt zweier Linien bleibt erhalten, wenn nur
        // eine der beiden Linien geloescht wird.
        ObjectId shared = store.addPoint(20, 0.0, 0.0);
        ObjectId other1 = store.addPoint(20, 100.0, 0.0);
        ObjectId other2 = store.addPoint(20, 0.0, 100.0);
        ObjectId lineA = store.addLine(20, shared, other1);
        ObjectId lineB = store.addLine(20, shared, other2);

        tool.setMode(ToolMode::Selecting);
        tool.setCurrentSequence(20);
        // Mittelpunkt von lineA (shared->other1): (50, 0) - 50 Einheiten von
        // shared UND other1 entfernt, ausserdem 50 Einheiten von lineB
        // (naechster Punkt auf lineB ist shared selbst) - eindeutig lineA.
        tool.onMouseDown(50.0, 0.0, vp);
        expect(tool.selection().isLineSelected(lineA), "F2: lineA per Klick ausgewaehlt");

        tool.deleteSelection();
        expect(store.findLine(lineA) == nullptr, "F2: lineA geloescht");
        expect(store.findLine(lineB) != nullptr, "F2: lineB bleibt unveraendert bestehen");
        expect(store.findPoint(shared) != nullptr,
               "F2: gemeinsamer Punkt bleibt erhalten (noch von lineB referenziert)");
        expect(store.findPoint(other1) == nullptr,
               "F2: nicht mehr referenzierter Endpunkt von lineA wurde entfernt");
        expect(store.findPoint(other2) != nullptr,
               "F2: Endpunkt von lineB (nicht geloescht) bleibt unveraendert");
    }

    std::printf("\n%s\n", g_failures == 0 ? "ALLE TESTS BESTANDEN" : "ES GAB FEHLSCHLAEGE");
    return g_failures == 0 ? 0 : 1;
}
