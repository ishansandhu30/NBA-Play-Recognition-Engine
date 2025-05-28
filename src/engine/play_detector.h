#pragma once

#include <vector>
#include <functional>
#include <mutex>
#include "engine/event_types.h"

namespace nba {

/// Detects higher-level offensive play types from sequences of GameEvents.
/// Uses temporal pattern matching on event sequences within a possession
/// to identify pick-and-rolls, isolations, fast breaks, post-ups, etc.
class PlayDetector {
public:
    /// Callback for when a play is detected.
    using PlayCallback = std::function<void(const DetectedPlay&)>;

    PlayDetector();

    /// Analyze a completed possession for play patterns.
    std::vector<DetectedPlay> analyze_possession(const Possession& possession);

    /// Analyze a sliding window of recent events (for real-time detection).
    std::vector<DetectedPlay> analyze_events(const std::vector<GameEvent>& events,
                                              int offensive_team);

    /// Register a callback for detected plays.
    void on_play_detected(PlayCallback callback);

private:
    // ── Pattern detectors ───────────────────────────────────────────────

    /// SCREEN + DRIBBLE/DRIVE near screen location = pick-and-roll
    DetectedPlay detect_pick_and_roll(const std::vector<GameEvent>& events,
                                      int offensive_team) const;

    /// Extended dribble sequence by one player with no screens/passes = isolation
    DetectedPlay detect_isolation(const std::vector<GameEvent>& events,
                                  int offensive_team) const;

    /// TURNOVER/REBOUND -> rapid court advancement -> SHOT within ~6 seconds = fast break
    DetectedPlay detect_fast_break(const std::vector<GameEvent>& events,
                                   int offensive_team) const;

    /// POST_ENTRY -> dribble/shot in the paint = post-up
    DetectedPlay detect_post_up(const std::vector<GameEvent>& events,
                                int offensive_team) const;

    /// Catch-and-shoot with minimal dribbling = spot-up
    DetectedPlay detect_spot_up(const std::vector<GameEvent>& events,
                                int offensive_team) const;

    /// SCREEN away from the ball followed by a catch = off-screen
    DetectedPlay detect_off_screen(const std::vector<GameEvent>& events,
                                   int offensive_team) const;

    /// Quick ball movement after a defensive rebound/turnover but slower than
    /// a fast break = transition
    DetectedPlay detect_transition(const std::vector<GameEvent>& events,
                                   int offensive_team) const;

    /// HANDOFF -> immediate action = handoff play
    DetectedPlay detect_handoff(const std::vector<GameEvent>& events,
                                int offensive_team) const;

    /// CUT to the basket followed by a pass/shot = cut play
    DetectedPlay detect_cut(const std::vector<GameEvent>& events,
                            int offensive_team) const;

    // ── Helpers ─────────────────────────────────────────────────────────

    /// Check if a position is in the paint (within ~8 feet of the basket).
    static bool is_in_paint(const Position& pos);

    /// Check if a position is beyond the three-point arc.
    static bool is_beyond_three(const Position& pos);

    /// Approximate court advancement speed between two events.
    static double advancement_speed(const GameEvent& a, const GameEvent& b);

    PlayCallback callback_;
    std::mutex   mutex_;
};

} // namespace nba
