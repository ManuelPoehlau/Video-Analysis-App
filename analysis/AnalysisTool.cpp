#include "AnalysisTool.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace analysis {

namespace {

// Punkt-zu-Strecke-Distanz (quadriert), fuer Hit-Tests gegen Linien und
// Winkel-Schenkel. Klemmt den naechsten Punkt auf der Strecke auf [A, B].
double distanceToSegmentSquared(double px, double py, double ax, double ay, double bx,
                                 double by) {
    double abx = bx - ax;
    double aby = by - ay;
    double apx = px - ax;
    double apy = py - ay;

    double abLenSq = abx * abx + aby * aby;
    double t = abLenSq > 0.0 ? (apx * abx + apy * aby) / abLenSq : 0.0;
    t = std::max(0.0, std::min(1.0, t));

    double closestX = ax + t * abx;
    double closestY = ay + t * aby;
    double dx = px - closestX;
    double dy = py - closestY;
    return dx * dx + dy * dy;
}

} // namespace

ObjectId AnalysisTool::hitTestPoint(double frameX, double frameY,
                                     const FrameViewport& viewport) const {
    double toleranceFrame = windowToleranceToFrame(viewport, kHitTestWindowTolerance);
    double toleranceSq = toleranceFrame * toleranceFrame;

    ObjectId best = kInvalidObjectId;
    double bestDistSq = std::numeric_limits<double>::max();

    for (ObjectId id : store_.pointsForSequence(currentSequence_)) {
        const AnalysisPoint* point = store_.findPoint(id);
        if (!point) {
            continue;
        }
        double dx = point->x - frameX;
        double dy = point->y - frameY;
        double distSq = dx * dx + dy * dy;

        if (distSq <= toleranceSq && distSq < bestDistSq) {
            bestDistSq = distSq;
            best = id;
        }
    }

    return best;
}

ObjectId AnalysisTool::hitTestLine(double frameX, double frameY,
                                    const FrameViewport& viewport) const {
    double toleranceFrame = windowToleranceToFrame(viewport, kHitTestWindowTolerance);
    double toleranceSq = toleranceFrame * toleranceFrame;

    ObjectId best = kInvalidObjectId;
    double bestDistSq = std::numeric_limits<double>::max();

    for (ObjectId id : store_.linesForSequence(currentSequence_)) {
        const AnalysisLine* line = store_.findLine(id);
        if (!line) {
            continue;
        }
        const AnalysisPoint* a = store_.findPoint(line->pointAId);
        const AnalysisPoint* b = store_.findPoint(line->pointBId);
        if (!a || !b) {
            continue; // Referenzierter Punkt entfernt - wie beim Rendering ueberspringen.
        }

        double distSq = distanceToSegmentSquared(frameX, frameY, a->x, a->y, b->x, b->y);
        if (distSq <= toleranceSq && distSq < bestDistSq) {
            bestDistSq = distSq;
            best = id;
        }
    }

    return best;
}

ObjectId AnalysisTool::hitTestAngle(double frameX, double frameY,
                                     const FrameViewport& viewport) const {
    double toleranceFrame = windowToleranceToFrame(viewport, kHitTestWindowTolerance);
    double toleranceSq = toleranceFrame * toleranceFrame;

    ObjectId best = kInvalidObjectId;
    double bestDistSq = std::numeric_limits<double>::max();

    for (ObjectId id : store_.anglesForSequence(currentSequence_)) {
        const AnalysisAngle* angle = store_.findAngle(id);
        if (!angle) {
            continue;
        }
        const AnalysisPoint* a = store_.findPoint(angle->pointAId);
        const AnalysisPoint* vertex = store_.findPoint(angle->vertexId);
        const AnalysisPoint* b = store_.findPoint(angle->pointBId);
        if (!a || !vertex || !b) {
            continue;
        }

        // Gegen beide Schenkel testen (vertex->A und vertex->B), den
        // naeheren nehmen.
        double distToLegA = distanceToSegmentSquared(frameX, frameY, vertex->x, vertex->y, a->x, a->y);
        double distToLegB = distanceToSegmentSquared(frameX, frameY, vertex->x, vertex->y, b->x, b->y);
        double distSq = std::min(distToLegA, distToLegB);

        if (distSq <= toleranceSq && distSq < bestDistSq) {
            bestDistSq = distSq;
            best = id;
        }
    }

    return best;
}

ObjectId AnalysisTool::hitTestHorizontalLine(double frameY, const FrameViewport& viewport) const {
    double toleranceFrame = windowToleranceToFrame(viewport, kHitTestWindowTolerance);

    ObjectId best = kInvalidObjectId;
    double bestDist = std::numeric_limits<double>::max();

    for (ObjectId id : store_.allHorizontalLineIds()) {
        const AnalysisHorizontalLine* line = store_.findHorizontalLine(id);
        if (!line) {
            continue;
        }
        double dist = std::fabs(line->y - frameY);
        if (dist <= toleranceFrame && dist < bestDist) {
            bestDist = dist;
            best = id;
        }
    }

    return best;
}

ObjectId AnalysisTool::hitTestVerticalLine(double frameX, const FrameViewport& viewport) const {
    double toleranceFrame = windowToleranceToFrame(viewport, kHitTestWindowTolerance);

    ObjectId best = kInvalidObjectId;
    double bestDist = std::numeric_limits<double>::max();

    for (ObjectId id : store_.allVerticalLineIds()) {
        const AnalysisVerticalLine* line = store_.findVerticalLine(id);
        if (!line) {
            continue;
        }
        double dist = std::fabs(line->x - frameX);
        if (dist <= toleranceFrame && dist < bestDist) {
            bestDist = dist;
            best = id;
        }
    }

    return best;
}

HoveredObject AnalysisTool::hitTestAny(double frameX, double frameY,
                                        const FrameViewport& viewport) const {
    // Prioritaet Punkt > Linie > Winkel > horizontale Gridline > vertikale
    // Gridline - kleinere/praezisere Ziele zuerst, Gridlines zuletzt (sie
    // durchqueren die gesamte Flaeche und wuerden sonst alles verdecken).
    ObjectId point = hitTestPoint(frameX, frameY, viewport);
    if (point != kInvalidObjectId) {
        return HoveredObject{HoveredObjectType::Point, point};
    }

    ObjectId line = hitTestLine(frameX, frameY, viewport);
    if (line != kInvalidObjectId) {
        return HoveredObject{HoveredObjectType::Line, line};
    }

    ObjectId angle = hitTestAngle(frameX, frameY, viewport);
    if (angle != kInvalidObjectId) {
        return HoveredObject{HoveredObjectType::Angle, angle};
    }

    ObjectId horizontalLine = hitTestHorizontalLine(frameY, viewport);
    if (horizontalLine != kInvalidObjectId) {
        return HoveredObject{HoveredObjectType::HorizontalLine, horizontalLine};
    }

    ObjectId verticalLine = hitTestVerticalLine(frameX, viewport);
    if (verticalLine != kInvalidObjectId) {
        return HoveredObject{HoveredObjectType::VerticalLine, verticalLine};
    }

    return HoveredObject{};
}

void AnalysisTool::addToSelection(const HoveredObject& obj) {
    switch (obj.type) {
        case HoveredObjectType::Point:
            if (!selection_.isPointSelected(obj.id)) {
                selection_.selectedPointIds.push_back(obj.id);
            }
            break;
        case HoveredObjectType::Line:
            if (!selection_.isLineSelected(obj.id)) {
                selection_.selectedLineIds.push_back(obj.id);
            }
            break;
        case HoveredObjectType::Angle:
            if (!selection_.isAngleSelected(obj.id)) {
                selection_.selectedAngleIds.push_back(obj.id);
            }
            break;
        case HoveredObjectType::HorizontalLine:
            if (!selection_.isHorizontalLineSelected(obj.id)) {
                selection_.selectedHorizontalLineIds.push_back(obj.id);
            }
            break;
        case HoveredObjectType::VerticalLine:
            if (!selection_.isVerticalLineSelected(obj.id)) {
                selection_.selectedVerticalLineIds.push_back(obj.id);
            }
            break;
        default:
            break;
    }
}

void AnalysisTool::removeFromSelection(const HoveredObject& obj) {
    auto eraseFrom = [&](std::vector<ObjectId>& ids) {
        ids.erase(std::remove(ids.begin(), ids.end(), obj.id), ids.end());
    };

    switch (obj.type) {
        case HoveredObjectType::Point:
            eraseFrom(selection_.selectedPointIds);
            break;
        case HoveredObjectType::Line:
            eraseFrom(selection_.selectedLineIds);
            break;
        case HoveredObjectType::Angle:
            eraseFrom(selection_.selectedAngleIds);
            break;
        case HoveredObjectType::HorizontalLine:
            eraseFrom(selection_.selectedHorizontalLineIds);
            break;
        case HoveredObjectType::VerticalLine:
            eraseFrom(selection_.selectedVerticalLineIds);
            break;
        default:
            break;
    }
}

bool AnalysisTool::isSelected(const HoveredObject& obj) const {
    switch (obj.type) {
        case HoveredObjectType::Point:
            return selection_.isPointSelected(obj.id);
        case HoveredObjectType::Line:
            return selection_.isLineSelected(obj.id);
        case HoveredObjectType::Angle:
            return selection_.isAngleSelected(obj.id);
        case HoveredObjectType::HorizontalLine:
            return selection_.isHorizontalLineSelected(obj.id);
        case HoveredObjectType::VerticalLine:
            return selection_.isVerticalLineSelected(obj.id);
        default:
            return false;
    }
}

void AnalysisTool::onMouseDown(double windowX, double windowY, const FrameViewport& viewport,
                                bool shiftHeld, bool ctrlHeld) {
    double frameX, frameY;
    windowToFrame(viewport, windowX, windowY, frameX, frameY);

    if (ctrlHeld) {
        // Strg(+Shift)+Klick: temporaerer Auswahlmodus, unabhaengig vom
        // aktuellen mode_. Der eigentliche Werkzeug-Modus bleibt fuer den
        // naechsten normalen Klick (ohne Strg) unveraendert.
        onMouseDownSelecting(frameX, frameY, viewport, shiftHeld);
        return;
    }

    if (mode_ == ToolMode::None) {
        // Navigationsmodus (siehe docs/viewer/VIEWER_ROADMAP.md): ein
        // normaler Linksklick hat hier keine Analysefunktion. Vorher fiel
        // None faelschlich in onMouseDownPlacingPoint() durch.
        return;
    }

    if (mode_ == ToolMode::DrawingLine) {
        onMouseDownDrawingLine(frameX, frameY, viewport);
        return;
    }

    if (mode_ == ToolMode::MeasuringAngle) {
        onMouseDownMeasuringAngle(frameX, frameY, viewport);
        return;
    }

    if (mode_ == ToolMode::Selecting) {
        onMouseDownSelecting(frameX, frameY, viewport, shiftHeld);
        return;
    }

    if (mode_ == ToolMode::DrawingHorizontalGridline) {
        onMouseDownHorizontalGridline(frameX, frameY);
        return;
    }

    if (mode_ == ToolMode::DrawingVerticalGridline) {
        onMouseDownVerticalGridline(frameX, frameY);
        return;
    }

    onMouseDownPlacingPoint(frameX, frameY, viewport);
}

void AnalysisTool::onMouseDownPlacingPoint(double frameX, double frameY,
                                            const FrameViewport& viewport) {
    // Existierenden Punkt treffen? Dann immer Drag starten, unabhaengig
    // vom aktuellen Modus - Verschieben soll jederzeit moeglich sein.
    ObjectId hit = hitTestPoint(frameX, frameY, viewport);
    if (hit != kInvalidObjectId) {
        draggingPointId_ = hit;
        return;
    }

    if (mode_ == ToolMode::PlacingPoint) {
        store_.addPoint(currentSequence_, frameX, frameY, persistenceMode_);
    }
}

void AnalysisTool::onMouseDownDrawingLine(double frameX, double frameY,
                                           const FrameViewport& viewport) {
    // Trifft der Klick einen vorhandenen Punkt, wird dieser als Linien-
    // Endpunkt verwendet (kein neuer Punkt angelegt). Sonst wird an der
    // Klickposition ein neuer Punkt erzeugt und direkt als Endpunkt genutzt.
    // Bewusste Vereinfachung fuer Phase 2: waehrend DrawingLine wird nicht
    // gedraggt, nur Punkte ausgewaehlt/neu angelegt.
    ObjectId clickedId = hitTestPoint(frameX, frameY, viewport);
    if (clickedId == kInvalidObjectId) {
        clickedId = store_.addPoint(currentSequence_, frameX, frameY, persistenceMode_);
    }

    if (pendingLineStartId_ == kInvalidObjectId) {
        pendingLineStartId_ = clickedId;
        return;
    }

    if (pendingLineStartId_ != clickedId) {
        store_.addLine(currentSequence_, pendingLineStartId_, clickedId, persistenceMode_);
    }
    pendingLineStartId_ = kInvalidObjectId;
}

void AnalysisTool::onMouseDownMeasuringAngle(double frameX, double frameY,
                                              const FrameViewport& viewport) {
    // Gleiches Prinzip wie bei DrawingLine: vorhandenen Punkt treffen und
    // wiederverwenden, sonst neuen Punkt an der Klickposition anlegen.
    // Reihenfolge der drei Klicks: pointA -> vertex -> pointB.
    ObjectId clickedId = hitTestPoint(frameX, frameY, viewport);
    if (clickedId == kInvalidObjectId) {
        clickedId = store_.addPoint(currentSequence_, frameX, frameY, persistenceMode_);
    }

    if (pendingAngleStage_ == 0) {
        pendingAnglePointAId_ = clickedId;
        pendingAngleStage_ = 1;
        return;
    }

    if (pendingAngleStage_ == 1) {
        pendingAngleVertexId_ = clickedId;
        pendingAngleStage_ = 2;
        return;
    }

    // pendingAngleStage_ == 2: dritter Klick liefert pointB, Winkel fertig.
    store_.addAngle(currentSequence_, pendingAnglePointAId_, pendingAngleVertexId_, clickedId,
                     persistenceMode_);
    pendingAngleStage_ = 0;
    pendingAnglePointAId_ = kInvalidObjectId;
    pendingAngleVertexId_ = kInvalidObjectId;
}

void AnalysisTool::onMouseDownSelecting(double frameX, double frameY,
                                         const FrameViewport& viewport, bool shiftHeld) {
    HoveredObject hit = hitTestAny(frameX, frameY, viewport);

    if (hit.type == HoveredObjectType::None) {
        // Klick auf leere Flaeche: ohne Shift wird deselektiert, mit Shift
        // bleibt die bestehende Auswahl unveraendert.
        if (!shiftHeld) {
            selection_.clear();
        }
        return;
    }

    if (!shiftHeld) {
        // Einzelauswahl ersetzt die bisherige Auswahl komplett.
        selection_.clear();
        addToSelection(hit);
        return;
    }

    // Shift+Klick: Mehrfachauswahl per Toggle - bereits ausgewaehltes
    // Objekt wird wieder entfernt, sonst hinzugefuegt.
    if (isSelected(hit)) {
        removeFromSelection(hit);
    } else {
        addToSelection(hit);
    }
}

void AnalysisTool::onMouseDownHorizontalGridline(double frameX, double frameY) {
    (void)frameX; // nur die Y-Koordinate bestimmt eine horizontale Linie
    gridlineDragActive_ = true;
    previewCoordinate_ = frameY;
}

void AnalysisTool::onMouseDownVerticalGridline(double frameX, double frameY) {
    (void)frameY; // nur die X-Koordinate bestimmt eine vertikale Linie
    gridlineDragActive_ = true;
    previewCoordinate_ = frameX;
}

bool AnalysisTool::onMouseMove(double windowX, double windowY, const FrameViewport& viewport,
                                bool ctrlHeld) {
    if (isDragging()) {
        AnalysisPoint* point = store_.findPoint(draggingPointId_);
        if (!point) {
            draggingPointId_ = kInvalidObjectId;
            return false;
        }

        double frameX, frameY;
        windowToFrame(viewport, windowX, windowY, frameX, frameY);
        point->x = frameX;
        point->y = frameY;
        return true;
    }

    if (gridlineDragActive_) {
        double frameX, frameY;
        windowToFrame(viewport, windowX, windowY, frameX, frameY);
        previewCoordinate_ = (mode_ == ToolMode::DrawingHorizontalGridline) ? frameY : frameX;
        return true;
    }

    // Hover ist ausserhalb von Selecting/Strg schlicht "nichts" - wird
    // hier bei Bedarf zurueckgesetzt, damit kein Hover-Rest von einem
    // kurz zuvor losgelassenen Strg stehen bleibt (naechste Mausbewegung
    // raeumt das automatisch auf, siehe Rueckgabewert unten).
    HoveredObject previousHover = selection_.hovered;

    if (mode_ == ToolMode::Selecting || ctrlHeld) {
        double frameX, frameY;
        windowToFrame(viewport, windowX, windowY, frameX, frameY);
        selection_.hovered = hitTestAny(frameX, frameY, viewport);
    } else {
        selection_.hovered = HoveredObject{};
    }

    return !(selection_.hovered == previousHover);
}

void AnalysisTool::onMouseUp() {
    draggingPointId_ = kInvalidObjectId;

    if (gridlineDragActive_) {
        // Kein persistenceMode_ hier - Gridlines sind strukturell
        // zeitunabhaengig (siehe AnalysisTypes.h), der Persistenz-Modus im
        // Tool betrifft sie gar nicht.
        if (mode_ == ToolMode::DrawingHorizontalGridline) {
            store_.addHorizontalLine(currentSequence_, previewCoordinate_);
        } else if (mode_ == ToolMode::DrawingVerticalGridline) {
            store_.addVerticalLine(currentSequence_, previewCoordinate_);
        }
        gridlineDragActive_ = false;
    }
}

void AnalysisTool::markTimeStart() {
    pendingTimeStartSequence_ = currentSequence_;
}

ObjectId AnalysisTool::markTimeEnd() {
    if (!pendingTimeStartSequence_.has_value()) {
        return kInvalidObjectId;
    }

    ObjectId id = store_.addTimeMark(*pendingTimeStartSequence_, currentSequence_, "",
                                      persistenceMode_);
    pendingTimeStartSequence_.reset();
    return id;
}

void AnalysisTool::deleteSelection() {
    // Referenzierte Punkte von zu loeschenden Linien/Winkeln VORHER merken,
    // um sie danach gezielt aufzuraeumen. Die AnalysisStore-Regel selbst
    // bleibt unveraendert non-kaskadierend (removePoint/removeLine/
    // removeAngle) - das Aufraeumen passiert hier auf Tool-Ebene.
    std::vector<ObjectId> candidatePointIds;

    for (ObjectId id : selection_.selectedLineIds) {
        if (const AnalysisLine* line = store_.findLine(id)) {
            candidatePointIds.push_back(line->pointAId);
            candidatePointIds.push_back(line->pointBId);
        }
    }
    for (ObjectId id : selection_.selectedAngleIds) {
        if (const AnalysisAngle* angle = store_.findAngle(id)) {
            candidatePointIds.push_back(angle->pointAId);
            candidatePointIds.push_back(angle->vertexId);
            candidatePointIds.push_back(angle->pointBId);
        }
    }

    for (ObjectId id : selection_.selectedPointIds) {
        store_.removePoint(id);
    }
    for (ObjectId id : selection_.selectedLineIds) {
        store_.removeLine(id);
    }
    for (ObjectId id : selection_.selectedAngleIds) {
        store_.removeAngle(id);
    }
    for (ObjectId id : selection_.selectedHorizontalLineIds) {
        store_.removeHorizontalLine(id);
    }
    for (ObjectId id : selection_.selectedVerticalLineIds) {
        store_.removeVerticalLine(id);
    }

    // Verwaiste Endpunkte der geloeschten Linien/Winkel automatisch mit
    // entfernen - aber nur, wenn sie nicht noch von einer VERBLIEBENEN
    // Linie/einem Winkel referenziert werden (z.B. ein gemeinsamer
    // Eckpunkt zweier Linien, von denen nur eine geloescht wurde, bleibt
    // erhalten). store_.findPoint() liefert nullptr fuer Punkte, die
    // bereits oben direkt geloescht wurden - die werden hier uebersprungen.
    for (ObjectId pointId : candidatePointIds) {
        if (store_.findPoint(pointId) && !store_.isPointReferenced(pointId)) {
            store_.removePoint(pointId);
        }
    }

    selection_.clear();
    selection_.hovered = HoveredObject{};
}

bool AnalysisTool::beginEditSelectedAngle() {
    if (selection_.selectedAngleIds.size() != 1) {
        return false;
    }

    AnalysisAngle* angle = store_.findAngle(selection_.selectedAngleIds.front());
    if (!angle) {
        return false;
    }

    const AnalysisPoint* pointA = store_.findPoint(angle->pointAId);
    const AnalysisPoint* vertex = store_.findPoint(angle->vertexId);
    const AnalysisPoint* pointB = store_.findPoint(angle->pointBId);
    if (!pointA || !vertex || !pointB) {
        return false; // Referenzierter Punkt fehlt - Edit nicht sinnvoll moeglich.
    }

    // Aktuelle Geometrie als "Before" einfrieren (eingefrorene Koordinaten,
    // kein Punkt-Bezug - siehe AnalysisAngle in AnalysisTypes.h). Ein
    // evtl. vorher schon eingefrorener Stand wird bewusst ueberschrieben,
    // es gibt nur eine Vergleichsebene, keine Historie.
    angle->hasPreviousVersion = true;
    angle->previousPointAX = pointA->x;
    angle->previousPointAY = pointA->y;
    angle->previousVertexX = vertex->x;
    angle->previousVertexY = vertex->y;
    angle->previousPointBX = pointB->x;
    angle->previousPointBY = pointB->y;

    // In den Punkt-Modus wechseln, damit die vorhandene Drag-Logik direkt
    // zum Verschieben von pointAId/vertexId/pointBId (jetzt "After")
    // genutzt werden kann - keine neue Editier-Mechanik noetig. setMode()
    // leert dabei auch die Auswahl, wie bei jedem Moduswechsel ueblich.
    setMode(ToolMode::PlacingPoint);

    return true;
}

} // namespace analysis
