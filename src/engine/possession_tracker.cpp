#include "engine/possession_tracker.h"
#include <algorithm>
#include <iostream>

namespace nba {

PossessionTracker::PossessionTracker() {
    current_.possession_id = next_possession_id_++;
}

void PossessionTracker::process_event(const GameEvent& event) {
    std::lock_guard<std::mutex> lock(mutex_);

    // Learn team IDs from the first events we see
    if (home_team_ == 0 && event.team_id != 0) {
        home_team_ = event.team_id;
    } else if (away_team_ == 0 && event.team_id != 0 && event.team_id != home_team_) {
        away_team_ = event.team_id;
    }

    // Initialize offensive team on first real event
    if (current_.offensive_team == 0 && event.team_id != 0) {
        current_.offensive_team = event.team_id;
        current_.defensive_team = (event.team_id == home_team_) ? away_team_ : home_team_;
        current_.start_clock = event.game_clock;
        current_.period = event.period;
    }

    // Check for possession change
    if (is_possession_change(event)) {
        finalize_possession(event);
    }

    // Add event to current possession and sliding window
    current_.events.push_back(event);
    event_window_.push_back(event);
    while (event_window_.size() > window_size_) {
        event_window_.pop_front();
    }

    // Update shot clock from event data
    if (event.shot_clock > 0) {
        // shot_clock tracked via events
    }
}

void PossessionTracker::on_possession_complete(PossessionCallback callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    callback_ = std::move(callback);
}

Possession PossessionTracker::current_possession() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return current_;
}

int PossessionTracker::offensive_team() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return current_.offensive_team;
}

double PossessionTracker::shot_clock() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (current_.events.empty()) return 24.0;
    return current_.events.back().shot_clock;
}

std::vector<GameEvent> PossessionTracker::recent_events(size_t max_count) const {
    std::lock_guard<std::mutex> lock(mutex_);
    size_t count = std::min(max_count, event_window_.size());
    return std::vector<GameEvent>(event_window_.end() - count, event_window_.end());
}

void PossessionTracker::reset() {
    std::lock_guard<std::mutex> lock(mutex_);
    current_ = Possession{};
    current_.possession_id = next_possession_id_++;
    event_window_.clear();
}

uint64_t PossessionTracker::total_possessions() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return next_possession_id_ - 1;
}

bool PossessionTracker::is_possession_change(const GameEvent& event) const {
    switch (event.event_type) {
        case EventType::TURNOVER:
        case EventType::STEAL:
            return true;

        case EventType::REBOUND:
            // Defensive rebound changes possession
            if (event.team_id != 0 && event.team_id != current_.offensive_team) {
                return true;
            }
            return false;

        case EventType::MADE_SHOT:
            // After a made basket, the other team gets the ball
            return true;

        case EventType::PERIOD_START:
        case EventType::JUMP_BALL:
            // New period or jump ball can change possession
            return current_.events.size() > 0;

        default:
            return false;
    }
}

void PossessionTracker::finalize_possession(const GameEvent& triggering_event) {
    if (current_.events.empty()) return;

    current_.end_clock = triggering_event.game_clock;

    // Invoke callback with completed possession
    if (callback_) {
        callback_(current_);
    }

    // Start new possession
    int new_offense = determine_new_offense(triggering_event);
    Possession new_poss;
    new_poss.possession_id = next_possession_id_++;
    new_poss.offensive_team = new_offense;
    new_poss.defensive_team = (new_offense == home_team_) ? away_team_ : home_team_;
    new_poss.start_clock = triggering_event.game_clock;
    new_poss.period = triggering_event.period;

    current_ = std::move(new_poss);
}

int PossessionTracker::determine_new_offense(const GameEvent& event) const {
    switch (event.event_type) {
        case EventType::TURNOVER:
        case EventType::STEAL:
        case EventType::MADE_SHOT:
            // Possession goes to the other team
            if (current_.offensive_team == home_team_) return away_team_;
            return home_team_;

        case EventType::REBOUND:
            // Team that got the rebound gets possession
            return event.team_id;

        case EventType::JUMP_BALL:
        case EventType::PERIOD_START:
            return event.team_id != 0 ? event.team_id : current_.offensive_team;

        default:
            return current_.offensive_team;
    }
}

} // namespace nba
