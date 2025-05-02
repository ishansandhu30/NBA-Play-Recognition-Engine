#pragma once

#include <string>
#include <vector>
#include <chrono>
#include <cstdint>

namespace nba {

// ── Event types from play-by-play feed ──────────────────────────────────────

enum class EventType : uint8_t {
    PASS            = 0,
    DRIBBLE         = 1,
    SCREEN          = 2,
    SHOT            = 3,
    MADE_SHOT       = 4,
    MISSED_SHOT     = 5,
    TURNOVER        = 6,
    REBOUND         = 7,
    STEAL           = 8,
    BLOCK           = 9,
    FOUL            = 10,
    FREE_THROW      = 11,
    SUBSTITUTION    = 12,
    TIMEOUT         = 13,
    JUMP_BALL       = 14,
    VIOLATION       = 15,
    PERIOD_START    = 16,
    PERIOD_END      = 17,
    INBOUND         = 18,
    HANDOFF         = 19,
    CUT             = 20,
    POST_ENTRY      = 21,
    DRIVE           = 22,
    UNKNOWN_EVENT   = 255
};

// ── Detected play types ─────────────────────────────────────────────────────

enum class PlayType : uint8_t {
    PICK_AND_ROLL   = 0,
    ISOLATION       = 1,
    FAST_BREAK      = 2,
    POST_UP         = 3,
    SPOT_UP         = 4,
    OFF_SCREEN      = 5,
    TRANSITION      = 6,
    HANDOFF_PLAY    = 7,
    CUT_PLAY        = 8,
    UNKNOWN         = 255
};

// ── Court position ──────────────────────────────────────────────────────────

struct Position {
    double x = 0.0;   // 0..94 feet (court length)
    double y = 0.0;   // 0..50 feet (court width)

    double distance_to(const Position& other) const {
        double dx = x - other.x;
        double dy = y - other.y;
        return std::sqrt(dx * dx + dy * dy);
    }
};

// ── Single game event ───────────────────────────────────────────────────────

struct GameEvent {
    uint64_t    event_id      = 0;
    double      game_clock    = 720.0;   // seconds remaining in period
    int         period        = 1;       // 1-4, OT = 5+
    double      shot_clock    = 24.0;    // seconds remaining
    EventType   event_type    = EventType::UNKNOWN_EVENT;
    int         player_id     = 0;
    int         team_id       = 0;
    Position    position;
    std::string description;
    double      timestamp_ms  = 0.0;     // monotonic ms since game start

    using Clock = std::chrono::steady_clock;
    Clock::time_point ingestion_time;    // wall-clock time of ingestion
};

// ── Possession ──────────────────────────────────────────────────────────────

struct Possession {
    uint64_t              possession_id  = 0;
    int                   offensive_team = 0;
    int                   defensive_team = 0;
    double                start_clock    = 0.0;
    double                end_clock      = 0.0;
    int                   period         = 1;
    std::vector<GameEvent> events;

    double duration_seconds() const {
        return start_clock - end_clock;  // clock counts down
    }
};

// ── Detected play ───────────────────────────────────────────────────────────

struct DetectedPlay {
    PlayType    play_type    = PlayType::UNKNOWN;
    double      confidence   = 0.0;    // 0.0 .. 1.0
    uint64_t    possession_id = 0;
    int         primary_player = 0;    // ball handler / main actor
    int         secondary_player = 0;  // screener, cutter, etc.
    int         team_id      = 0;
    double      start_clock  = 0.0;
    double      end_clock    = 0.0;
    int         period       = 1;
    std::string description;
    std::vector<GameEvent> contributing_events;
};

// ── Feature vector for ML ───────────────────────────────────────────────────

struct PlayFeatures {
    // Event counts
    int    num_passes       = 0;
    int    num_dribbles     = 0;
    int    num_screens      = 0;
    int    num_shots        = 0;
    int    num_drives       = 0;
    int    num_cuts         = 0;
    int    num_handoffs     = 0;
    int    num_post_entries = 0;
    int    total_events     = 0;

    // Temporal
    double possession_duration = 0.0;
    double avg_time_between_events = 0.0;
    double shot_clock_at_start = 24.0;
    double shot_clock_at_end   = 0.0;

    // Spatial
    double avg_ball_x      = 0.0;
    double avg_ball_y      = 0.0;
    double max_ball_speed   = 0.0;    // approx from position deltas
    double total_distance   = 0.0;
    double paint_time_ratio = 0.0;    // fraction of events near the basket
    double three_pt_ratio   = 0.0;    // fraction of events beyond the arc

    // Context
    int    offensive_team   = 0;
    int    period           = 1;
    bool   is_second_chance = false;

    // Label (for training)
    PlayType label = PlayType::UNKNOWN;

    std::vector<double> to_vector() const {
        return {
            static_cast<double>(num_passes),
            static_cast<double>(num_dribbles),
            static_cast<double>(num_screens),
            static_cast<double>(num_shots),
            static_cast<double>(num_drives),
            static_cast<double>(num_cuts),
            static_cast<double>(num_handoffs),
            static_cast<double>(num_post_entries),
            static_cast<double>(total_events),
            possession_duration,
            avg_time_between_events,
            shot_clock_at_start,
            shot_clock_at_end,
            avg_ball_x,
            avg_ball_y,
            max_ball_speed,
            total_distance,
            paint_time_ratio,
            three_pt_ratio,
            static_cast<double>(period),
            static_cast<double>(is_second_chance ? 1 : 0)
        };
    }

    static std::vector<std::string> feature_names() {
        return {
            "num_passes", "num_dribbles", "num_screens", "num_shots",
            "num_drives", "num_cuts", "num_handoffs", "num_post_entries",
            "total_events", "possession_duration", "avg_time_between_events",
            "shot_clock_at_start", "shot_clock_at_end",
            "avg_ball_x", "avg_ball_y", "max_ball_speed", "total_distance",
            "paint_time_ratio", "three_pt_ratio", "period", "is_second_chance"
        };
    }
};

// ── Utility: names ──────────────────────────────────────────────────────────

inline const char* event_type_name(EventType t) {
    switch (t) {
        case EventType::PASS:           return "PASS";
        case EventType::DRIBBLE:        return "DRIBBLE";
        case EventType::SCREEN:         return "SCREEN";
        case EventType::SHOT:           return "SHOT";
        case EventType::MADE_SHOT:      return "MADE_SHOT";
        case EventType::MISSED_SHOT:    return "MISSED_SHOT";
        case EventType::TURNOVER:       return "TURNOVER";
        case EventType::REBOUND:        return "REBOUND";
        case EventType::STEAL:          return "STEAL";
        case EventType::BLOCK:          return "BLOCK";
        case EventType::FOUL:           return "FOUL";
        case EventType::FREE_THROW:     return "FREE_THROW";
        case EventType::SUBSTITUTION:   return "SUBSTITUTION";
        case EventType::TIMEOUT:        return "TIMEOUT";
        case EventType::JUMP_BALL:      return "JUMP_BALL";
        case EventType::VIOLATION:      return "VIOLATION";
        case EventType::PERIOD_START:   return "PERIOD_START";
        case EventType::PERIOD_END:     return "PERIOD_END";
        case EventType::INBOUND:        return "INBOUND";
        case EventType::HANDOFF:        return "HANDOFF";
        case EventType::CUT:            return "CUT";
        case EventType::POST_ENTRY:     return "POST_ENTRY";
        case EventType::DRIVE:          return "DRIVE";
        default:                        return "UNKNOWN";
    }
}

inline const char* play_type_name(PlayType t) {
    switch (t) {
        case PlayType::PICK_AND_ROLL:   return "PICK_AND_ROLL";
        case PlayType::ISOLATION:       return "ISOLATION";
        case PlayType::FAST_BREAK:      return "FAST_BREAK";
        case PlayType::POST_UP:         return "POST_UP";
        case PlayType::SPOT_UP:         return "SPOT_UP";
        case PlayType::OFF_SCREEN:      return "OFF_SCREEN";
        case PlayType::TRANSITION:      return "TRANSITION";
        case PlayType::HANDOFF_PLAY:    return "HANDOFF_PLAY";
        case PlayType::CUT_PLAY:        return "CUT_PLAY";
        default:                        return "UNKNOWN";
    }
}

inline EventType event_type_from_string(const std::string& s) {
    if (s == "PASS")            return EventType::PASS;
    if (s == "DRIBBLE")         return EventType::DRIBBLE;
    if (s == "SCREEN")          return EventType::SCREEN;
    if (s == "SHOT")            return EventType::SHOT;
    if (s == "MADE_SHOT")       return EventType::MADE_SHOT;
    if (s == "MISSED_SHOT")     return EventType::MISSED_SHOT;
    if (s == "TURNOVER")        return EventType::TURNOVER;
    if (s == "REBOUND")         return EventType::REBOUND;
    if (s == "STEAL")           return EventType::STEAL;
    if (s == "BLOCK")           return EventType::BLOCK;
    if (s == "FOUL")            return EventType::FOUL;
    if (s == "FREE_THROW")      return EventType::FREE_THROW;
    if (s == "SUBSTITUTION")    return EventType::SUBSTITUTION;
    if (s == "TIMEOUT")         return EventType::TIMEOUT;
    if (s == "JUMP_BALL")       return EventType::JUMP_BALL;
    if (s == "VIOLATION")       return EventType::VIOLATION;
    if (s == "PERIOD_START")    return EventType::PERIOD_START;
    if (s == "PERIOD_END")      return EventType::PERIOD_END;
    if (s == "INBOUND")         return EventType::INBOUND;
    if (s == "HANDOFF")         return EventType::HANDOFF;
    if (s == "CUT")             return EventType::CUT;
    if (s == "POST_ENTRY")      return EventType::POST_ENTRY;
    if (s == "DRIVE")           return EventType::DRIVE;
    return EventType::UNKNOWN_EVENT;
}

} // namespace nba
