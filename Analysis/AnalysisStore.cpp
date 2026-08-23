#include "AnalysisStore.h"

namespace analysis {

namespace {

// Gemeinsame Sichtbarkeitsregel fuer Frame/Persistent/BufferWide (siehe
// PersistenceMode in AnalysisTypes.h): eine einzige Stelle, an der diese
// Logik entschieden wird, damit Point/Line/Angle/TimeMark garantiert
// konsistent bleiben.
bool isVisibleAtSequence(SequenceNumber boundSequence, PersistenceMode persistence,
                          SequenceNumber sequence) {
    switch (persistence) {
        case PersistenceMode::BufferWide:
            // Immer sichtbar - siehe ausfuehrliche Begruendung bei
            // PersistenceMode::BufferWide in AnalysisTypes.h (keine
            // Kopplung an die tatsaechlichen Ringbuffer-Grenzen noetig).
            return true;
        case PersistenceMode::Persistent:
            return boundSequence <= sequence;
        case PersistenceMode::Frame:
        default:
            return boundSequence == sequence;
    }
}

} // namespace

// --- Points ---------------------------------------------------------

ObjectId AnalysisStore::addPoint(SequenceNumber sequence, double x, double y,
                                  PersistenceMode persistence) {
    ObjectId id = nextId_++;

    AnalysisPoint point;
    point.id = id;
    point.boundSequence = sequence;
    point.persistence = persistence;
    point.x = x;
    point.y = y;

    points_.emplace(id, point);

    return id;
}

AnalysisPoint* AnalysisStore::findPoint(ObjectId id) {
    auto it = points_.find(id);
    return it != points_.end() ? &it->second : nullptr;
}

const AnalysisPoint* AnalysisStore::findPoint(ObjectId id) const {
    auto it = points_.find(id);
    return it != points_.end() ? &it->second : nullptr;
}

void AnalysisStore::removePoint(ObjectId id) {
    // Bewusst NUR den Punkt selbst entfernen. Linien/Winkel, die diesen
    // Punkt referenzieren, bleiben unveraendert im Store (gleiches
    // Verhalten wie vor der Persistenz-Aenderung) - der Renderer
    // ueberspringt sie beim Zeichnen still, wenn ein referenzierter Punkt
    // fehlt.
    points_.erase(id);
}

std::vector<ObjectId> AnalysisStore::pointsForSequence(SequenceNumber sequence) const {
    std::vector<ObjectId> result;
    for (const auto& entry : points_) {
        const AnalysisPoint& point = entry.second;
        if (isVisibleAtSequence(point.boundSequence, point.persistence, sequence)) {
            result.push_back(entry.first);
        }
    }
    return result;
}

// --- Lines ------------------------------------------------------------

ObjectId AnalysisStore::addLine(SequenceNumber sequence, ObjectId pointAId, ObjectId pointBId,
                                 PersistenceMode persistence) {
    ObjectId id = nextId_++;

    AnalysisLine line;
    line.id = id;
    line.boundSequence = sequence;
    line.persistence = persistence;
    line.pointAId = pointAId;
    line.pointBId = pointBId;

    lines_.emplace(id, line);

    return id;
}

AnalysisLine* AnalysisStore::findLine(ObjectId id) {
    auto it = lines_.find(id);
    return it != lines_.end() ? &it->second : nullptr;
}

const AnalysisLine* AnalysisStore::findLine(ObjectId id) const {
    auto it = lines_.find(id);
    return it != lines_.end() ? &it->second : nullptr;
}

void AnalysisStore::removeLine(ObjectId id) {
    // Nur die Linie selbst entfernen, referenzierte Punkte bleiben
    // unberuehrt (gleiches Prinzip wie removePoint() oben).
    lines_.erase(id);
}

std::vector<ObjectId> AnalysisStore::linesForSequence(SequenceNumber sequence) const {
    std::vector<ObjectId> result;
    for (const auto& entry : lines_) {
        const AnalysisLine& line = entry.second;
        if (isVisibleAtSequence(line.boundSequence, line.persistence, sequence)) {
            result.push_back(entry.first);
        }
    }
    return result;
}

// --- Angles -------------------------------------------------------

ObjectId AnalysisStore::addAngle(SequenceNumber sequence, ObjectId pointAId, ObjectId vertexId,
                                  ObjectId pointBId, PersistenceMode persistence) {
    ObjectId id = nextId_++;

    AnalysisAngle angle;
    angle.id = id;
    angle.boundSequence = sequence;
    angle.persistence = persistence;
    angle.pointAId = pointAId;
    angle.vertexId = vertexId;
    angle.pointBId = pointBId;

    angles_.emplace(id, angle);

    return id;
}

AnalysisAngle* AnalysisStore::findAngle(ObjectId id) {
    auto it = angles_.find(id);
    return it != angles_.end() ? &it->second : nullptr;
}

const AnalysisAngle* AnalysisStore::findAngle(ObjectId id) const {
    auto it = angles_.find(id);
    return it != angles_.end() ? &it->second : nullptr;
}

void AnalysisStore::removeAngle(ObjectId id) {
    // Nur den Winkel selbst entfernen, referenzierte Punkte bleiben
    // unberuehrt (gleiches Prinzip wie removePoint() oben).
    angles_.erase(id);
}

std::vector<ObjectId> AnalysisStore::anglesForSequence(SequenceNumber sequence) const {
    std::vector<ObjectId> result;
    for (const auto& entry : angles_) {
        const AnalysisAngle& angle = entry.second;
        if (isVisibleAtSequence(angle.boundSequence, angle.persistence, sequence)) {
            result.push_back(entry.first);
        }
    }
    return result;
}

bool AnalysisStore::isPointReferenced(ObjectId pointId) const {
    for (const auto& entry : lines_) {
        const AnalysisLine& line = entry.second;
        if (line.pointAId == pointId || line.pointBId == pointId) {
            return true;
        }
    }
    for (const auto& entry : angles_) {
        const AnalysisAngle& angle = entry.second;
        if (angle.pointAId == pointId || angle.vertexId == pointId || angle.pointBId == pointId) {
            return true;
        }
    }
    return false;
}

// --- Zeitmessungen ------------------------------------------------

ObjectId AnalysisStore::addTimeMark(SequenceNumber sequenceA, SequenceNumber sequenceB,
                                     const std::string& label, PersistenceMode persistence) {
    ObjectId id = nextId_++;

    AnalysisTimeMark mark;
    mark.id = id;
    mark.persistence = persistence;
    mark.label = label;
    mark.sequenceA = sequenceA;
    mark.sequenceB = sequenceB;

    timeMarks_.emplace(id, mark);
    return id;
}

AnalysisTimeMark* AnalysisStore::findTimeMark(ObjectId id) {
    auto it = timeMarks_.find(id);
    return it != timeMarks_.end() ? &it->second : nullptr;
}

const AnalysisTimeMark* AnalysisStore::findTimeMark(ObjectId id) const {
    auto it = timeMarks_.find(id);
    return it != timeMarks_.end() ? &it->second : nullptr;
}

void AnalysisStore::removeTimeMark(ObjectId id) {
    timeMarks_.erase(id);
}

std::vector<ObjectId> AnalysisStore::allTimeMarkIds() const {
    std::vector<ObjectId> ids;
    ids.reserve(timeMarks_.size());
    for (const auto& entry : timeMarks_) {
        ids.push_back(entry.first);
    }
    return ids;
}

std::vector<ObjectId> AnalysisStore::timeMarksForSequence(SequenceNumber sequence) const {
    // Sichtbarkeitsreferenz ist sequenceB (Abschluss der Messung), siehe
    // AnalysisTypes.h.
    std::vector<ObjectId> result;
    for (const auto& entry : timeMarks_) {
        const AnalysisTimeMark& mark = entry.second;
        if (isVisibleAtSequence(mark.sequenceB, mark.persistence, sequence)) {
            result.push_back(entry.first);
        }
    }
    return result;
}

// --- Grid-/Referenzlinien -------------------------------------------

ObjectId AnalysisStore::addHorizontalLine(SequenceNumber sequence, double y) {
    ObjectId id = nextId_++;

    AnalysisHorizontalLine line;
    line.id = id;
    line.boundSequence = sequence; // nur Info, siehe AnalysisTypes.h
    line.y = y;

    horizontalLines_.emplace(id, line);
    return id;
}

AnalysisHorizontalLine* AnalysisStore::findHorizontalLine(ObjectId id) {
    auto it = horizontalLines_.find(id);
    return it != horizontalLines_.end() ? &it->second : nullptr;
}

const AnalysisHorizontalLine* AnalysisStore::findHorizontalLine(ObjectId id) const {
    auto it = horizontalLines_.find(id);
    return it != horizontalLines_.end() ? &it->second : nullptr;
}

void AnalysisStore::removeHorizontalLine(ObjectId id) {
    horizontalLines_.erase(id);
}

std::vector<ObjectId> AnalysisStore::allHorizontalLineIds() const {
    // Gridlines sind strukturell zeitunabhaengig (kein PersistenceMode-Feld,
    // siehe AnalysisTypes.h) - hier daher bewusst KEIN isVisibleAtSequence()-
    // Filter, sondern immer die vollstaendige Liste.
    std::vector<ObjectId> ids;
    ids.reserve(horizontalLines_.size());
    for (const auto& entry : horizontalLines_) {
        ids.push_back(entry.first);
    }
    return ids;
}

ObjectId AnalysisStore::addVerticalLine(SequenceNumber sequence, double x) {
    ObjectId id = nextId_++;

    AnalysisVerticalLine line;
    line.id = id;
    line.boundSequence = sequence; // nur Info, siehe AnalysisTypes.h
    line.x = x;

    verticalLines_.emplace(id, line);
    return id;
}

AnalysisVerticalLine* AnalysisStore::findVerticalLine(ObjectId id) {
    auto it = verticalLines_.find(id);
    return it != verticalLines_.end() ? &it->second : nullptr;
}

const AnalysisVerticalLine* AnalysisStore::findVerticalLine(ObjectId id) const {
    auto it = verticalLines_.find(id);
    return it != verticalLines_.end() ? &it->second : nullptr;
}

void AnalysisStore::removeVerticalLine(ObjectId id) {
    verticalLines_.erase(id);
}

std::vector<ObjectId> AnalysisStore::allVerticalLineIds() const {
    std::vector<ObjectId> ids;
    ids.reserve(verticalLines_.size());
    for (const auto& entry : verticalLines_) {
        ids.push_back(entry.first);
    }
    return ids;
}

} // namespace analysis
