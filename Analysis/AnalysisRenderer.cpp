#include "AnalysisRenderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>

namespace analysis {

namespace {
constexpr int kPointRadiusWindowPixels = 5;
constexpr double kPi = 3.14159265358979323846;

// Bogenradius fuer die Winkeldarstellung, in Fenster-Pixeln - wird bei
// kurzen Schenkeln automatisch verkleinert (siehe drawAngle).
constexpr double kMaxAngleArcRadius = 32.0;
constexpr double kMinAngleArcRadius = 12.0;

// Normalfarben je Objekttyp (unveraendert gegenueber vor Hover/Auswahl).
constexpr COLORREF kPointFillNormal = RGB(255, 220, 0);
constexpr COLORREF kLineColorNormal = RGB(0, 220, 255);
constexpr COLORREF kAngleLegColorNormal = RGB(255, 90, 220);
constexpr COLORREF kAngleArcColorNormal = RGB(255, 220, 0);

// Before/After-Vergleich (siehe AnalysisAngle::hasPreviousVersion): die
// eingefrorene "Before"-Geometrie wird immer in diesem gedimmten Grauton
// gezeichnet, unabhaengig von Hover/Auswahl - sie ist selbst nicht
// interaktiv, nur ein visueller Vergleichspunkt.
constexpr COLORREF kAngleBeforeColor = RGB(140, 140, 140);

// Highlight-Farben, fuer alle Objekttypen einheitlich: Hover = weiss,
// Selected = gruen. Selected hat Vorrang vor Hover (siehe highlightColor()).
constexpr COLORREF kHoverColor = RGB(255, 255, 255);
constexpr COLORREF kSelectedColor = RGB(60, 220, 60);

// Grid-/Referenzlinien: orange, gestrichelt, um sie optisch klar von der
// durchgezogenen Mess-Linie (kLineColorNormal) abzugrenzen. Die Drag-
// Vorschau nutzt einen helleren Ton + gepunktete statt gestrichelte Linie,
// um "noch nicht committet" zu signalisieren.
constexpr COLORREF kGridlineColorNormal = RGB(255, 140, 0);
constexpr COLORREF kGridlinePreviewColor = RGB(255, 200, 140);

COLORREF highlightColor(HighlightState highlight, COLORREF normalColor) {
    switch (highlight) {
        case HighlightState::Selected:
            return kSelectedColor;
        case HighlightState::Hovered:
            return kHoverColor;
        default:
            return normalColor;
    }
}

int highlightPenWidth(HighlightState highlight, int normalWidth) {
    return highlight == HighlightState::Normal ? normalWidth : normalWidth + 1;
}

// Aufloesung des Hover-/Auswahlzustands fuer EIN konkretes Objekt (Punkt,
// Linie, Winkel oder Gridline). Ausgewaehlt hat Vorrang vor Hover, falls das
// Objekt zufaellig beides zugleich ist.
HighlightState resolveHighlight(HoveredObjectType type, ObjectId id,
                                 const AnalysisSelectionState& selection) {
    bool selected = false;
    switch (type) {
        case HoveredObjectType::Point:
            selected = selection.isPointSelected(id);
            break;
        case HoveredObjectType::Line:
            selected = selection.isLineSelected(id);
            break;
        case HoveredObjectType::Angle:
            selected = selection.isAngleSelected(id);
            break;
        case HoveredObjectType::HorizontalLine:
            selected = selection.isHorizontalLineSelected(id);
            break;
        case HoveredObjectType::VerticalLine:
            selected = selection.isVerticalLineSelected(id);
            break;
        default:
            break;
    }
    if (selected) {
        return HighlightState::Selected;
    }
    if (selection.hovered.type == type && selection.hovered.id == id) {
        return HighlightState::Hovered;
    }
    return HighlightState::Normal;
}

} // namespace

void AnalysisRenderer::draw(HDC targetDC, const AnalysisStore& store, SequenceNumber sequence,
                             const FrameViewport& viewport, const AnalysisSelectionState& selection,
                             const GridlinePreview& gridlinePreview) {
    // Reihenfolge: Gridlines ganz unten (durchqueren die gesamte Flaeche
    // und sollen nicht Winkel/Linien/Punkte optisch dominieren), dann
    // Winkel-Schenkel/Bogen und Linien, dann Punkte obenauf.
    for (ObjectId id : store.allHorizontalLineIds()) {
        const AnalysisHorizontalLine* line = store.findHorizontalLine(id);
        if (line) {
            drawHorizontalLineAt(targetDC, line->y, viewport,
                                  resolveHighlight(HoveredObjectType::HorizontalLine, id, selection),
                                  false);
        }
    }

    for (ObjectId id : store.allVerticalLineIds()) {
        const AnalysisVerticalLine* line = store.findVerticalLine(id);
        if (line) {
            drawVerticalLineAt(targetDC, line->x, viewport,
                                resolveHighlight(HoveredObjectType::VerticalLine, id, selection),
                                false);
        }
    }

    for (ObjectId id : store.anglesForSequence(sequence)) {
        const AnalysisAngle* angle = store.findAngle(id);
        if (angle) {
            drawAngle(targetDC, store, *angle, viewport,
                      resolveHighlight(HoveredObjectType::Angle, id, selection));
        }
    }

    for (ObjectId id : store.linesForSequence(sequence)) {
        const AnalysisLine* line = store.findLine(id);
        if (line) {
            drawLine(targetDC, store, *line, viewport,
                     resolveHighlight(HoveredObjectType::Line, id, selection));
        }
    }

    for (ObjectId id : store.pointsForSequence(sequence)) {
        const AnalysisPoint* point = store.findPoint(id);
        if (point) {
            drawPoint(targetDC, *point, viewport,
                      resolveHighlight(HoveredObjectType::Point, id, selection));
        }
    }

    // Gridline-Drag-Vorschau zuletzt (obenauf), unabhaengig von jeder
    // Sequenz - sie ist reiner Interaktionszustand, kein Store-Objekt.
    if (gridlinePreview.active) {
        if (gridlinePreview.horizontal) {
            drawHorizontalLineAt(targetDC, gridlinePreview.coordinate, viewport,
                                  HighlightState::Normal, true);
        } else {
            drawVerticalLineAt(targetDC, gridlinePreview.coordinate, viewport,
                                HighlightState::Normal, true);
        }
    }
}

void AnalysisRenderer::drawLine(HDC targetDC, const AnalysisStore& store, const AnalysisLine& line,
                                 const FrameViewport& viewport, HighlightState highlight) {
    const AnalysisPoint* pointA = store.findPoint(line.pointAId);
    const AnalysisPoint* pointB = store.findPoint(line.pointBId);
    if (!pointA || !pointB) {
        return; // Referenzierter Punkt wurde entfernt - Linie einfach ueberspringen.
    }

    double windowAx, windowAy, windowBx, windowBy;
    frameToWindow(viewport, pointA->x, pointA->y, windowAx, windowAy);
    frameToWindow(viewport, pointB->x, pointB->y, windowBx, windowBy);

    HPEN pen = CreatePen(PS_SOLID, highlightPenWidth(highlight, 2),
                          highlightColor(highlight, kLineColorNormal));
    HPEN oldPen = static_cast<HPEN>(SelectObject(targetDC, pen));

    MoveToEx(targetDC, static_cast<int>(windowAx), static_cast<int>(windowAy), nullptr);
    LineTo(targetDC, static_cast<int>(windowBx), static_cast<int>(windowBy));

    SelectObject(targetDC, oldPen);
    DeleteObject(pen);
}

void AnalysisRenderer::drawAngle(HDC targetDC, const AnalysisStore& store,
                                  const AnalysisAngle& angle, const FrameViewport& viewport,
                                  HighlightState highlight) {
    const AnalysisPoint* pointA = store.findPoint(angle.pointAId);
    const AnalysisPoint* vertex = store.findPoint(angle.vertexId);
    const AnalysisPoint* pointB = store.findPoint(angle.pointBId);
    if (!pointA || !vertex || !pointB) {
        return; // Referenzierter Punkt wurde entfernt.
    }

    // BEFORE: eingefrorene Vor-Edit-Geometrie (siehe AnalysisTool::
    // beginEditSelectedAngle()), gedimmt und ohne Highlight-Logik (nicht
    // selbst hoverbar/auswaehlbar - Hit-Tests arbeiten weiterhin nur gegen
    // die aktuelle/live Geometrie unten) und ohne Label, um die Ansicht
    // nicht zu ueberladen.
    if (angle.hasPreviousVersion) {
        double bvx, bvy, bax, bay, bbx, bby;
        frameToWindow(viewport, angle.previousVertexX, angle.previousVertexY, bvx, bvy);
        frameToWindow(viewport, angle.previousPointAX, angle.previousPointAY, bax, bay);
        frameToWindow(viewport, angle.previousPointBX, angle.previousPointBY, bbx, bby);

        drawAngleGeometry(targetDC, bvx, bvy, bax, bay, bbx, bby, kAngleBeforeColor,
                           kAngleBeforeColor, 1, false);
    }

    // AFTER: aktuelle/live Geometrie - unveraendertes Verhalten inkl.
    // Highlight-Faerbung, exakt wie vor dem Before/After-Feature.
    double vx, vy, ax, ay, bx, by;
    frameToWindow(viewport, vertex->x, vertex->y, vx, vy);
    frameToWindow(viewport, pointA->x, pointA->y, ax, ay);
    frameToWindow(viewport, pointB->x, pointB->y, bx, by);

    COLORREF legColor = highlightColor(highlight, kAngleLegColorNormal);
    COLORREF arcColor = highlightColor(highlight, kAngleArcColorNormal);
    int penWidth = highlightPenWidth(highlight, 2);

    drawAngleGeometry(targetDC, vx, vy, ax, ay, bx, by, legColor, arcColor, penWidth, true);
}

void AnalysisRenderer::drawAngleGeometry(HDC targetDC, double vx, double vy, double ax, double ay,
                                          double bx, double by, COLORREF legColor,
                                          COLORREF arcColor, int penWidth, bool showLabel) {
    // Schenkel vom Scheitelpunkt (vertex) zu den beiden Aussenpunkten.
    HPEN legPen = CreatePen(PS_SOLID, penWidth, legColor);
    HPEN oldPen = static_cast<HPEN>(SelectObject(targetDC, legPen));

    MoveToEx(targetDC, static_cast<int>(vx), static_cast<int>(vy), nullptr);
    LineTo(targetDC, static_cast<int>(ax), static_cast<int>(ay));
    MoveToEx(targetDC, static_cast<int>(vx), static_cast<int>(vy), nullptr);
    LineTo(targetDC, static_cast<int>(bx), static_cast<int>(by));

    // Winkel zwischen den beiden Schenkeln in Fenster-Pixelkoordinaten
    // bestimmen (Bildschirmkoordinaten reichen hier aus, da beide Winkel
    // im selben Koordinatensystem liegen - die y-Achsen-Spiegelung von GDI
    // kuerzt sich bei der Differenz zweier Winkel im selben System heraus).
    double angleToA = std::atan2(ay - vy, ax - vx);
    double angleToB = std::atan2(by - vy, bx - vx);

    double delta = angleToB - angleToA;
    while (delta <= -kPi) delta += 2.0 * kPi;
    while (delta > kPi) delta -= 2.0 * kPi;

    double lengthA = std::sqrt((ax - vx) * (ax - vx) + (ay - vy) * (ay - vy));
    double lengthB = std::sqrt((bx - vx) * (bx - vx) + (by - vy) * (by - vy));
    double radius = std::min(kMaxAngleArcRadius, 0.5 * std::min(lengthA, lengthB));
    radius = std::max(radius, kMinAngleArcRadius);

    // Kleinen Bogen ueber Interpolation zwischen den beiden Schenkel-
    // Richtungen als Polyline zeichnen (robuster als GDI Arc(), das je
    // nach Klickreihenfolge sonst den Reflexwinkel zeichnen wuerde).
    constexpr int kArcSegments = 24;
    POINT arcPoints[kArcSegments + 1];
    for (int i = 0; i <= kArcSegments; ++i) {
        double t = static_cast<double>(i) / static_cast<double>(kArcSegments);
        double theta = angleToA + delta * t;
        arcPoints[i].x = static_cast<LONG>(vx + radius * std::cos(theta));
        arcPoints[i].y = static_cast<LONG>(vy + radius * std::sin(theta));
    }

    HPEN arcPen = CreatePen(PS_SOLID, penWidth, arcColor);
    SelectObject(targetDC, arcPen);
    Polyline(targetDC, arcPoints, kArcSegments + 1);

    SelectObject(targetDC, oldPen);
    DeleteObject(legPen);
    DeleteObject(arcPen);

    if (!showLabel) {
        return;
    }

    // Gradzahl mittig ausserhalb des Bogens beschriften.
    double midTheta = angleToA + delta * 0.5;
    double labelX = vx + (radius + 16.0) * std::cos(midTheta);
    double labelY = vy + (radius + 16.0) * std::sin(midTheta);

    double degrees = std::fabs(delta) * 180.0 / kPi;
    wchar_t labelText[16];
    swprintf(labelText, 16, L"%.0f\u00B0", degrees);

    SetBkMode(targetDC, TRANSPARENT);
    SetTextColor(targetDC, arcColor);
    TextOutW(targetDC, static_cast<int>(labelX), static_cast<int>(labelY), labelText,
              static_cast<int>(wcslen(labelText)));
}

void AnalysisRenderer::drawPoint(HDC targetDC, const AnalysisPoint& point,
                                  const FrameViewport& viewport, HighlightState highlight) {
    double windowX, windowY;
    frameToWindow(viewport, point.x, point.y, windowX, windowY);

    int cx = static_cast<int>(windowX);
    int cy = static_cast<int>(windowY);
    int r = kPointRadiusWindowPixels + (highlight == HighlightState::Normal ? 0 : 1);

    // Normal: kraeftig gelber Punkt mit duennem schwarzen Rand, damit er
    // auf hellem wie dunklem Videountergrund gut erkennbar bleibt.
    // Hover/Selected: Fuellung wechselt auf die Highlight-Farbe, Rand
    // bleibt schwarz und etwas dicker fuer zusaetzlichen Kontrast.
    HPEN pen = CreatePen(PS_SOLID, highlight == HighlightState::Normal ? 1 : 2, RGB(0, 0, 0));
    HBRUSH brush = CreateSolidBrush(highlightColor(highlight, kPointFillNormal));

    HPEN oldPen = static_cast<HPEN>(SelectObject(targetDC, pen));
    HBRUSH oldBrush = static_cast<HBRUSH>(SelectObject(targetDC, brush));

    Ellipse(targetDC, cx - r, cy - r, cx + r, cy + r);

    SelectObject(targetDC, oldPen);
    SelectObject(targetDC, oldBrush);
    DeleteObject(pen);
    DeleteObject(brush);
}

void AnalysisRenderer::drawHorizontalLineAt(HDC targetDC, double frameY,
                                             const FrameViewport& viewport,
                                             HighlightState highlight, bool isPreview) {
    // Nur die Y-Komponente von frameToWindow wird gebraucht; die X-
    // Komponente (hier 0.0) ist fuer eine horizontale Linie irrelevant.
    double dummyX, windowY;
    frameToWindow(viewport, 0.0, frameY, dummyX, windowY);

    // GDI unterstuetzt gestrichelte/gepunktete Stifte zuverlaessig nur mit
    // Breite 1 (PS_DASH/PS_DOT werden bei groesserer Breite von GDI als
    // durchgezogene Linie gezeichnet) - Highlight wird bei Gridlines daher
    // bewusst nur ueber die Farbe signalisiert, nicht ueber die Breite.
    COLORREF color = isPreview ? kGridlinePreviewColor : highlightColor(highlight, kGridlineColorNormal);
    int penStyle = isPreview ? PS_DOT : PS_DASH;

    HPEN pen = CreatePen(penStyle, 1, color);
    HPEN oldPen = static_cast<HPEN>(SelectObject(targetDC, pen));

    int y = static_cast<int>(windowY);
    MoveToEx(targetDC, viewport.windowLeft, y, nullptr);
    LineTo(targetDC, viewport.windowLeft + viewport.windowWidth, y);

    SelectObject(targetDC, oldPen);
    DeleteObject(pen);
}

void AnalysisRenderer::drawVerticalLineAt(HDC targetDC, double frameX,
                                           const FrameViewport& viewport, HighlightState highlight,
                                           bool isPreview) {
    double windowX, dummyY;
    frameToWindow(viewport, frameX, 0.0, windowX, dummyY);

    COLORREF color = isPreview ? kGridlinePreviewColor : highlightColor(highlight, kGridlineColorNormal);
    int penStyle = isPreview ? PS_DOT : PS_DASH;

    HPEN pen = CreatePen(penStyle, 1, color);
    HPEN oldPen = static_cast<HPEN>(SelectObject(targetDC, pen));

    int x = static_cast<int>(windowX);
    MoveToEx(targetDC, x, viewport.windowTop, nullptr);
    LineTo(targetDC, x, viewport.windowTop + viewport.windowHeight);

    SelectObject(targetDC, oldPen);
    DeleteObject(pen);
}

} // namespace analysis
