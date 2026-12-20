#pragma once
//
// AnalysisRenderer.h
//
// Zeichnet den Inhalt eines AnalysisStore fuer eine gegebene Sequenznummer
// per GDI ueber ein bereits gezeichnetes Bild. Faengt NICHT an, das
// Video-Frame-Objekt selbst zu veraendern - bekommt nur ein Ziel-DC.
//
// Das ist die einzige Datei im /analysis-Modul, die <windows.h> braucht.
// AnalysisTypes/AnalysisStore/AnalysisTool/AnalysisViewport bleiben davon
// unberuehrt, damit sie sich spaeter z.B. auch isoliert unit-testen lassen.
//

#include "AnalysisSelection.h"
#include "AnalysisStore.h"
#include "AnalysisViewport.h"

#include <windows.h>

namespace analysis {

// Visuelles Feedback fuer Hover/Auswahl - Selected hat Vorrang vor Hovered,
// falls beides gleichzeitig zutrifft (siehe AnalysisRenderer.cpp).
enum class HighlightState {
    Normal,
    Hovered,
    Selected,
};

class AnalysisRenderer {
public:
    // targetDC: das Ziel-DC, in das bereits das Video-Frame gezeichnet wurde
    //           (beim echten VideoViewer: das Off-Screen-Double-Buffer-DC,
    //           VOR dem finalen BitBlt aufs Fenster).
    // sequence: die aktuell angezeigte Sequenznummer - nur Objekte, die auf
    //           dieser Sequenz sichtbar sind (siehe PersistenceMode:
    //           Frame/Persistent/BufferWide), werden gezeichnet. Gridlines
    //           sind davon ausgenommen (siehe AnalysisStore::
    //           allHorizontalLineIds()/allVerticalLineIds()) und immer
    //           sichtbar, unabhaengig von sequence.
    // selection: aktueller Hover-/Auswahlzustand fuer die Einfaerbung;
    //            Default (leerer Zustand) faerbt alles normal.
    // gridlinePreview: fluechtiger Vorschauzustand waehrend des Platzierens
    //                  einer Grid-/Referenzlinie pers Klick+Drag; Default
    //                  (inaktiv) zeichnet keine Vorschau.
    static void draw(HDC targetDC, const AnalysisStore& store, SequenceNumber sequence,
                      const FrameViewport& viewport,
                      const AnalysisSelectionState& selection = AnalysisSelectionState{},
                      const GridlinePreview& gridlinePreview = GridlinePreview{});

private:
    static void drawPoint(HDC targetDC, const AnalysisPoint& point, const FrameViewport& viewport,
                           HighlightState highlight);
    static void drawLine(HDC targetDC, const AnalysisStore& store, const AnalysisLine& line,
                          const FrameViewport& viewport, HighlightState highlight);
    static void drawAngle(HDC targetDC, const AnalysisStore& store, const AnalysisAngle& angle,
                           const FrameViewport& viewport, HighlightState highlight);

    // Gemeinsame Zeichenroutine fuer EIN Winkel-Geometrie-Set (Schenkel +
    // Bogen + optionales Gradzahl-Label), in Fenster-Koordinaten. Wird
    // sowohl fuer die aktuelle ("After"/live) als auch - gedimmt, siehe
    // drawAngle() - fuer die eingefrorene "Before"-Geometrie genutzt, damit
    // die eigentliche Bogen-/Winkel-Mathematik nicht dupliziert werden muss.
    static void drawAngleGeometry(HDC targetDC, double vx, double vy, double ax, double ay,
                                   double bx, double by, COLORREF legColor, COLORREF arcColor,
                                   int penWidth, bool showLabel);

    // Gridlines laufen ueber die gesamte verfuegbare Videoflaeche (das
    // Viewport-Rechteck, nicht das ganze Fenster - respektiert damit
    // automatisch Letterboxing). isPreview steuert Farbe/Strichart fuer die
    // fluechtige Drag-Vorschau (siehe GridlinePreview in AnalysisSelection.h).
    static void drawHorizontalLineAt(HDC targetDC, double frameY, const FrameViewport& viewport,
                                      HighlightState highlight, bool isPreview);
    static void drawVerticalLineAt(HDC targetDC, double frameX, const FrameViewport& viewport,
                                    HighlightState highlight, bool isPreview);
};

} // namespace analysis
