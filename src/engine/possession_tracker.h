#pragma once

#include <vector>
#include <deque>
#include <functional>
#include <mutex>
#include "engine/event_types.h"

namespace nba {

/// Tracks ball possession, detects possession changes, and maintains
/// a sliding window of recent events for the current possession.
class PossessionTracker {
public:
    /// Callback invoked when a complete possession is finalized.
    using PossessionCallback = std::function<void(const Possession&)>;

    PossessionTracker();

    /// Process a new game event. Updates possession state and triggers
    /// the callback when a possession change is detected.
    void process_event(const GameEvent& event);

    /// Register a callback for completed possessions.
    void on_possession_complete(PossessionCallback callback);

    /// Get the current (in-progress) possession.
    Possession current_possession() const;

    /// Get the team currently on offense.
    int offensive_team() const;

    /// Get the current shot clock value.
    double shot_clock() const;

    /// Get a read-only view of the recent event window.
    std::vector<GameEvent> recent_events(size_t max_count = 20) const;

    /// Reset tracker state (e.g., between periods).
    void reset();

    /// Total possessions tracked so far.
    uint64_t total_possessions() const;

private:
    /// Determine if this event signals a possession change.
    bool is_possession_change(const GameEvent& event) const;

    /// Finalize the current possession and start a new one.
    void finalize_possession(const GameEvent& triggering_event);

    /// Determine the new offensive team after a possession change.
    int determine_new_offense(const GameEvent& event) const;

    mutable std::mutex        mutex_;
    Possession                current_;
    std::deque<GameEvent>     event_window_;
    size_t                    window_size_ = 50;
    uint64_t                  next_possession_id_ = 1;
    int                       home_team_   = 0;
    int                       away_team_   = 0;
    PossessionCallback        callback_;
};

} // namespace nba
