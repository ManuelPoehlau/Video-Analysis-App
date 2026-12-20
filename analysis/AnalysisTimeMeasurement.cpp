#include "AnalysisTimeMeasurement.h"

#include <cmath>

namespace analysis {

double computeTimeMarkDurationSeconds(const AnalysisTimeMark& mark,
                                       const ITimestampProvider& provider) {
    double timeA = provider.timestampSeconds(mark.sequenceA);
    double timeB = provider.timestampSeconds(mark.sequenceB);
    return std::fabs(timeB - timeA);
}

std::int64_t timeMarkFrameSpan(const AnalysisTimeMark& mark) {
    std::int64_t a = static_cast<std::int64_t>(mark.sequenceA);
    std::int64_t b = static_cast<std::int64_t>(mark.sequenceB);
    return std::abs(b - a);
}

} // namespace analysis
