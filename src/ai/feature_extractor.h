#pragma once

#include <vector>
#include "engine/event_types.h"

namespace nba {

/// Extracts numerical feature vectors from event sequences for use
/// with the ML classification pipeline. Features include event counts,
/// temporal metrics, spatial statistics, and game context.
class FeatureExtractor {
public:
    FeatureExtractor() = default;

    /// Extract features from a complete possession.
    PlayFeatures extract(const Possession& possession) const;

    /// Extract features from a raw event sequence.
    PlayFeatures extract_from_events(const std::vector<GameEvent>& events,
                                      int offensive_team) const;

    /// Batch extract features from multiple possessions.
    std::vector<PlayFeatures> extract_batch(
        const std::vector<Possession>& possessions) const;

    /// Export features as a CSV-formatted string (for Python interop).
    std::string to_csv(const std::vector<PlayFeatures>& features) const;

private:
    /// Count events of a specific type.
    static int count_type(const std::vector<GameEvent>& events, EventType type);

    /// Compute average position across all events.
    static Position average_position(const std::vector<GameEvent>& events);

    /// Compute total distance traveled (sum of consecutive event distances).
    static double total_distance(const std::vector<GameEvent>& events);

    /// Compute maximum speed between consecutive events.
    static double max_speed(const std::vector<GameEvent>& events);

    /// Fraction of events in the paint.
    static double paint_ratio(const std::vector<GameEvent>& events);

    /// Fraction of events beyond the three-point line.
    static double three_point_ratio(const std::vector<GameEvent>& events);
};

} // namespace nba
