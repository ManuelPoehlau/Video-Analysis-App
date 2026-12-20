#pragma once
//
// AnalysisSelection.h
//
// Reiner INTERAKTIONSZUSTAND (Hover + Mehrfachauswahl), bewusst getrennt
// vom persistenten Datenmodell in AnalysisTypes.h/AnalysisStore. Hover und
// Auswahl sind fluechtig (existieren nur waehrend der Bedienung) und werden
// daher NICHT im AnalysisStore gespeichert, sondern lebt als Member direkt
// im AnalysisTool - analog zu draggingPointId_/pendingLineStartId_, die es
// dort schon gibt.
//
// Zeitmessungen (AnalysisTimeMark) haben keine Bildposition und sind daher
// hier bewusst NICHT vertreten - sie koennen nicht gehovert/ausgewaehlt
// werden.
//

#include "AnalysisTypes.h"

#include <algorithm>
#include <vector>

namespace analysis {

enum class HoveredObjectType {
    None,
    Point,
    Line,
    Angle,
    HorizontalLine,
    VerticalLine,
};

struct HoveredObject {
    HoveredObjectType type = HoveredObjectType::None;
    ObjectId id = kInvalidObjectId;

    bool operator==(const HoveredObject& other) const {
        return type == other.type && id == other.id;
    }
};

struct AnalysisSelectionState {
    HoveredObject hovered;

    std::vector<ObjectId> selectedPointIds;
    std::vector<ObjectId> selectedLineIds;
    std::vector<ObjectId> selectedAngleIds;
    std::vector<ObjectId> selectedHorizontalLineIds;
    std::vector<ObjectId> selectedVerticalLineIds;

    bool isPointSelected(ObjectId id) const {
        return std::find(selectedPointIds.begin(), selectedPointIds.end(), id) !=
               selectedPointIds.end();
    }
    bool isLineSelected(ObjectId id) const {
        return std::find(selectedLineIds.begin(), selectedLineIds.end(), id) !=
               selectedLineIds.end();
    }
    bool isAngleSelected(ObjectId id) const {
        return std::find(selectedAngleIds.begin(), selectedAngleIds.end(), id) !=
               selectedAngleIds.end();
    }
    bool isHorizontalLineSelected(ObjectId id) const {
        return std::find(selectedHorizontalLineIds.begin(), selectedHorizontalLineIds.end(), id) !=
               selectedHorizontalLineIds.end();
    }
    bool isVerticalLineSelected(ObjectId id) const {
        return std::find(selectedVerticalLineIds.begin(), selectedVerticalLineIds.end(), id) !=
               selectedVerticalLineIds.end();
    }

    std::size_t selectionCount() const {
        return selectedPointIds.size() + selectedLineIds.size() + selectedAngleIds.size() +
               selectedHorizontalLineIds.size() + selectedVerticalLineIds.size();
    }

    void clear() {
        selectedPointIds.clear();
        selectedLineIds.clear();
        selectedAngleIds.clear();
        selectedHorizontalLineIds.clear();
        selectedVerticalLineIds.clear();
    }
};

// Fluechtiger Vorschauzustand waehrend des Klick+Drag-Platzierens einer
// Grid-/Referenzlinie (siehe AnalysisTool::onMouseDown/onMouseMove/onMouseUp
// fuer ToolMode::DrawingHorizontalGridline/DrawingVerticalGridline). Wird nur
// zum Rendern der Vorschau gebraucht - nichts davon landet im AnalysisStore,
// bis die Linie mit onMouseUp() tatsaechlich angelegt wird.
struct GridlinePreview {
    bool active = false;
    bool horizontal = true; // true: horizontale Linie (Koordinate = Y), false: vertikal (X)
    double coordinate = 0.0; // Frame-Pixelkoordinate
};

} // namespace analysis
