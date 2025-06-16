#include "ai/feature_extractor.h"
#include <sstream>
#include <cmath>
#include <algorithm>
#include <numeric>

namespace nba {

PlayFeatures FeatureExtractor::extract(const Possession& possession) const {
    PlayFeatures f = extract_from_events(possession.events, possession.offensive_team);
    f.offensive_team = possession.offensive_team;
    f.period = possession.period;

    // Possession-level duration
    f.possession_duration = possession.duration_seconds();
    if (f.possession_duration < 0) f.possession_duration = 0;

    // Check for second-chance (offensive rebound in the possession)
    for (const auto& e : possession.events) {
        if (e.event_type == EventType::REBOUND &&
            e.team_id == possession.offensive_team) {
            f.is_second_chance = true;
            break;
        }
    }

    return f;
}

PlayFeatures FeatureExtractor::extract_from_events(
    const std::vector<GameEvent>& events, int offensive_team) const
{
    PlayFeatures f;
    if (events.empty()) return f;

    // Event counts
    f.num_passes       = count_type(events, EventType::PASS);
    f.num_dribbles     = count_type(events, EventType::DRIBBLE);
    f.num_screens      = count_type(events, EventType::SCREEN);
    f.num_shots        = count_type(events, EventType::SHOT) +
                         count_type(events, EventType::MADE_SHOT) +
                         count_type(events, EventType::MISSED_SHOT);
    f.num_drives       = count_type(events, EventType::DRIVE);
    f.num_cuts         = count_type(events, EventType::CUT);
    f.num_handoffs     = count_type(events, EventType::HANDOFF);
    f.num_post_entries = count_type(events, EventType::POST_ENTRY);
    f.total_events     = static_cast<int>(events.size());

    // Temporal features
    f.shot_clock_at_start = events.front().shot_clock;
    f.shot_clock_at_end   = events.back().shot_clock;

    if (events.size() >= 2) {
        double total_time = std::abs(events.front().game_clock - events.back().game_clock);
        f.possession_duration = total_time;
        f.avg_time_between_events = total_time / (events.size() - 1);
    }

    // Spatial features
    Position avg = average_position(events);
    f.avg_ball_x = avg.x;
    f.avg_ball_y = avg.y;
    f.total_distance = total_distance(events);
    f.max_ball_speed = max_speed(events);
    f.paint_time_ratio = paint_ratio(events);
    f.three_pt_ratio = three_point_ratio(events);

    // Context
    f.offensive_team = offensive_team;
    if (!events.empty()) {
        f.period = events.front().period;
    }

    return f;
}

std::vector<PlayFeatures> FeatureExtractor::extract_batch(
    const std::vector<Possession>& possessions) const
{
    std::vector<PlayFeatures> result;
    result.reserve(possessions.size());
    for (const auto& poss : possessions) {
        result.push_back(extract(poss));
    }
    return result;
}

std::string FeatureExtractor::to_csv(const std::vector<PlayFeatures>& features) const {
    std::ostringstream oss;

    // Header
    auto names = PlayFeatures::feature_names();
    for (size_t i = 0; i < names.size(); ++i) {
        if (i > 0) oss << ",";
        oss << names[i];
    }
    oss << ",label\n";

    // Rows
    for (const auto& f : features) {
        auto vec = f.to_vector();
        for (size_t i = 0; i < vec.size(); ++i) {
            if (i > 0) oss << ",";
            oss << vec[i];
        }
        oss << "," << static_cast<int>(f.label) << "\n";
    }

    return oss.str();
}

// ═══════════════════════════════════════════════════════════════════════════
// Static helpers
// ═══════════════════════════════════════════════════════════════════════════

int FeatureExtractor::count_type(const std::vector<GameEvent>& events, EventType type) {
    return static_cast<int>(
        std::count_if(events.begin(), events.end(),
                      [type](const GameEvent& e) { return e.event_type == type; })
    );
}

Position FeatureExtractor::average_position(const std::vector<GameEvent>& events) {
    if (events.empty()) return {0.0, 0.0};
    double sx = 0, sy = 0;
    for (const auto& e : events) {
        sx += e.position.x;
        sy += e.position.y;
    }
    return {sx / events.size(), sy / events.size()};
}

double FeatureExtractor::total_distance(const std::vector<GameEvent>& events) {
    double dist = 0.0;
    for (size_t i = 1; i < events.size(); ++i) {
        dist += events[i - 1].position.distance_to(events[i].position);
    }
    return dist;
}

double FeatureExtractor::max_speed(const std::vector<GameEvent>& events) {
    double best = 0.0;
    for (size_t i = 1; i < events.size(); ++i) {
        double dist = events[i - 1].position.distance_to(events[i].position);
        double dt = std::abs(events[i - 1].game_clock - events[i].game_clock);
        if (dt > 0.01) {
            best = std::max(best, dist / dt);
        }
    }
    return best;
}

double FeatureExtractor::paint_ratio(const std::vector<GameEvent>& events) {
    if (events.empty()) return 0.0;
    int count = 0;
    for (const auto& e : events) {
        double dx1 = std::abs(e.position.x - 5.25);
        double dy1 = std::abs(e.position.y - 25.0);
        double dx2 = std::abs(e.position.x - 88.75);
        double dy2 = std::abs(e.position.y - 25.0);
        if ((dx1 < 8.0 && dy1 < 8.0) || (dx2 < 8.0 && dy2 < 8.0)) {
            ++count;
        }
    }
    return static_cast<double>(count) / events.size();
}

double FeatureExtractor::three_point_ratio(const std::vector<GameEvent>& events) {
    if (events.empty()) return 0.0;
    int count = 0;
    for (const auto& e : events) {
        double d1 = std::sqrt(std::pow(e.position.x - 5.25, 2) +
                               std::pow(e.position.y - 25.0, 2));
        double d2 = std::sqrt(std::pow(e.position.x - 88.75, 2) +
                               std::pow(e.position.y - 25.0, 2));
        if (std::min(d1, d2) > 23.75) {
            ++count;
        }
    }
    return static_cast<double>(count) / events.size();
}

} // namespace nba
