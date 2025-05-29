#include "engine/play_detector.h"
#include <algorithm>
#include <cmath>
#include <iostream>

namespace nba {

// NBA court constants (feet)
static constexpr double COURT_LENGTH  = 94.0;
static constexpr double COURT_WIDTH   = 50.0;
static constexpr double BASKET_X      = 5.25;   // offensive basket near x=5.25
static constexpr double BASKET_Y      = 25.0;   // center of court width
static constexpr double PAINT_RADIUS  = 8.0;
static constexpr double THREE_PT_DIST = 23.75;  // approximate

PlayDetector::PlayDetector() = default;

std::vector<DetectedPlay> PlayDetector::analyze_possession(const Possession& possession) {
    auto plays = analyze_events(possession.events, possession.offensive_team);
    for (auto& play : plays) {
        play.possession_id = possession.possession_id;
    }
    return plays;
}

std::vector<DetectedPlay> PlayDetector::analyze_events(
    const std::vector<GameEvent>& events, int offensive_team)
{
    if (events.size() < 2) return {};

    std::vector<DetectedPlay> detected;

    // Run each pattern detector
    auto pnr = detect_pick_and_roll(events, offensive_team);
    if (pnr.confidence > 0.3) detected.push_back(std::move(pnr));

    auto iso = detect_isolation(events, offensive_team);
    if (iso.confidence > 0.3) detected.push_back(std::move(iso));

    auto fb = detect_fast_break(events, offensive_team);
    if (fb.confidence > 0.3) detected.push_back(std::move(fb));

    auto post = detect_post_up(events, offensive_team);
    if (post.confidence > 0.3) detected.push_back(std::move(post));

    auto spot = detect_spot_up(events, offensive_team);
    if (spot.confidence > 0.3) detected.push_back(std::move(spot));

    auto off_scr = detect_off_screen(events, offensive_team);
    if (off_scr.confidence > 0.3) detected.push_back(std::move(off_scr));

    auto trans = detect_transition(events, offensive_team);
    if (trans.confidence > 0.3) detected.push_back(std::move(trans));

    auto ho = detect_handoff(events, offensive_team);
    if (ho.confidence > 0.3) detected.push_back(std::move(ho));

    auto cut = detect_cut(events, offensive_team);
    if (cut.confidence > 0.3) detected.push_back(std::move(cut));

    // Sort by confidence descending
    std::sort(detected.begin(), detected.end(),
              [](const DetectedPlay& a, const DetectedPlay& b) {
                  return a.confidence > b.confidence;
              });

    // Notify via callback
    std::lock_guard<std::mutex> lock(mutex_);
    if (callback_) {
        for (const auto& play : detected) {
            callback_(play);
        }
    }

    return detected;
}

void PlayDetector::on_play_detected(PlayCallback callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    callback_ = std::move(callback);
}

// ═══════════════════════════════════════════════════════════════════════════
// Pattern Detectors
// ═══════════════════════════════════════════════════════════════════════════

DetectedPlay PlayDetector::detect_pick_and_roll(
    const std::vector<GameEvent>& events, int offensive_team) const
{
    DetectedPlay play;
    play.play_type = PlayType::PICK_AND_ROLL;
    play.team_id = offensive_team;

    // Look for SCREEN followed by DRIBBLE or DRIVE within a short time window
    for (size_t i = 0; i < events.size(); ++i) {
        if (events[i].event_type != EventType::SCREEN) continue;
        if (events[i].team_id != offensive_team) continue;

        int screener = events[i].player_id;
        Position screen_pos = events[i].position;

        // Look for handler action within the next 3 events
        for (size_t j = i + 1; j < std::min(i + 4, events.size()); ++j) {
            if (events[j].team_id != offensive_team) continue;

            bool is_drive_or_dribble =
                events[j].event_type == EventType::DRIBBLE ||
                events[j].event_type == EventType::DRIVE;

            if (!is_drive_or_dribble) continue;

            // Check proximity to screen location
            double dist = events[j].position.distance_to(screen_pos);
            if (dist < 15.0) {  // within 15 feet of screen
                double time_gap = events[i].game_clock - events[j].game_clock;
                if (time_gap >= 0 && time_gap < 4.0) {
                    play.confidence = 0.75;
                    play.primary_player = events[j].player_id;
                    play.secondary_player = screener;
                    play.start_clock = events[i].game_clock;
                    play.end_clock = events[j].game_clock;
                    play.description = "Pick-and-roll: screen + drive/dribble off screen";

                    // Boost confidence if followed by a shot or pass
                    for (size_t k = j + 1; k < std::min(j + 3, events.size()); ++k) {
                        if (events[k].event_type == EventType::SHOT ||
                            events[k].event_type == EventType::MADE_SHOT ||
                            events[k].event_type == EventType::PASS) {
                            play.confidence = 0.90;
                            play.end_clock = events[k].game_clock;
                            break;
                        }
                    }
                    return play;
                }
            }
        }
    }

    play.confidence = 0.0;
    return play;
}

DetectedPlay PlayDetector::detect_isolation(
    const std::vector<GameEvent>& events, int offensive_team) const
{
    DetectedPlay play;
    play.play_type = PlayType::ISOLATION;
    play.team_id = offensive_team;

    // Look for a sequence of 3+ dribble/drive events by the same player
    // without intervening screens, passes, or handoffs
    for (size_t i = 0; i < events.size(); ++i) {
        if (events[i].team_id != offensive_team) continue;
        if (events[i].event_type != EventType::DRIBBLE &&
            events[i].event_type != EventType::DRIVE) continue;

        int handler = events[i].player_id;
        int consecutive = 1;
        size_t end_idx = i;

        for (size_t j = i + 1; j < events.size(); ++j) {
            if (events[j].team_id != offensive_team) continue;

            if (events[j].event_type == EventType::SCREEN ||
                events[j].event_type == EventType::PASS ||
                events[j].event_type == EventType::HANDOFF) {
                break;  // not an isolation anymore
            }

            if ((events[j].event_type == EventType::DRIBBLE ||
                 events[j].event_type == EventType::DRIVE) &&
                events[j].player_id == handler) {
                ++consecutive;
                end_idx = j;
            }

            if (events[j].event_type == EventType::SHOT ||
                events[j].event_type == EventType::MADE_SHOT ||
                events[j].event_type == EventType::MISSED_SHOT) {
                if (events[j].player_id == handler) {
                    end_idx = j;
                }
                break;
            }
        }

        if (consecutive >= 3) {
            play.confidence = std::min(0.6 + (consecutive - 3) * 0.1, 0.95);
            play.primary_player = handler;
            play.start_clock = events[i].game_clock;
            play.end_clock = events[end_idx].game_clock;
            play.description = "Isolation: extended dribble sequence by single player";
            return play;
        }
    }

    play.confidence = 0.0;
    return play;
}

DetectedPlay PlayDetector::detect_fast_break(
    const std::vector<GameEvent>& events, int offensive_team) const
{
    DetectedPlay play;
    play.play_type = PlayType::FAST_BREAK;
    play.team_id = offensive_team;

    // Look for a transition trigger (turnover, steal, defensive rebound)
    // followed by rapid advancement and a quick shot
    for (size_t i = 0; i < events.size(); ++i) {
        bool is_trigger =
            events[i].event_type == EventType::STEAL ||
            events[i].event_type == EventType::REBOUND ||
            events[i].event_type == EventType::TURNOVER;

        if (!is_trigger) continue;

        // Check for rapid court advancement in subsequent events
        double trigger_time = events[i].game_clock;
        bool found_advancement = false;
        double max_speed = 0.0;

        for (size_t j = i + 1; j < std::min(i + 6, events.size()); ++j) {
            double elapsed = trigger_time - events[j].game_clock;
            if (elapsed > 7.0) break;  // fast break window is ~6 seconds

            double speed = advancement_speed(events[i], events[j]);
            max_speed = std::max(max_speed, speed);

            if (speed > 8.0) {  // fast movement
                found_advancement = true;
            }

            // Shot attempt within the window
            if (found_advancement &&
                (events[j].event_type == EventType::SHOT ||
                 events[j].event_type == EventType::MADE_SHOT ||
                 events[j].event_type == EventType::MISSED_SHOT)) {

                play.confidence = std::min(0.65 + max_speed * 0.02, 0.95);
                play.primary_player = events[j].player_id;
                play.start_clock = events[i].game_clock;
                play.end_clock = events[j].game_clock;
                play.description = "Fast break: rapid transition to shot attempt";

                // Boost if shot was at the rim
                if (is_in_paint(events[j].position)) {
                    play.confidence = std::min(play.confidence + 0.1, 0.98);
                }
                return play;
            }
        }
    }

    play.confidence = 0.0;
    return play;
}

DetectedPlay PlayDetector::detect_post_up(
    const std::vector<GameEvent>& events, int offensive_team) const
{
    DetectedPlay play;
    play.play_type = PlayType::POST_UP;
    play.team_id = offensive_team;

    for (size_t i = 0; i < events.size(); ++i) {
        if (events[i].event_type != EventType::POST_ENTRY) continue;
        if (events[i].team_id != offensive_team) continue;

        int post_player = events[i].player_id;

        // Look for subsequent action in the paint
        for (size_t j = i + 1; j < std::min(i + 5, events.size()); ++j) {
            if (events[j].player_id != post_player) continue;

            bool in_paint = is_in_paint(events[j].position);
            bool is_action = events[j].event_type == EventType::DRIBBLE ||
                             events[j].event_type == EventType::SHOT ||
                             events[j].event_type == EventType::MADE_SHOT ||
                             events[j].event_type == EventType::MISSED_SHOT;

            if (in_paint && is_action) {
                play.confidence = 0.80;
                play.primary_player = post_player;
                play.start_clock = events[i].game_clock;
                play.end_clock = events[j].game_clock;
                play.description = "Post-up: entry pass to paint action";
                return play;
            }
        }
    }

    play.confidence = 0.0;
    return play;
}

DetectedPlay PlayDetector::detect_spot_up(
    const std::vector<GameEvent>& events, int offensive_team) const
{
    DetectedPlay play;
    play.play_type = PlayType::SPOT_UP;
    play.team_id = offensive_team;

    // PASS -> SHOT with minimal dribbling, shooter beyond the arc
    for (size_t i = 0; i < events.size(); ++i) {
        if (events[i].event_type != EventType::PASS) continue;
        if (events[i].team_id != offensive_team) continue;

        for (size_t j = i + 1; j < std::min(i + 3, events.size()); ++j) {
            bool is_shot = events[j].event_type == EventType::SHOT ||
                           events[j].event_type == EventType::MADE_SHOT ||
                           events[j].event_type == EventType::MISSED_SHOT;

            if (is_shot && events[j].team_id == offensive_team) {
                // Check for no dribbles between pass and shot
                bool no_dribble = true;
                for (size_t k = i + 1; k < j; ++k) {
                    if (events[k].event_type == EventType::DRIBBLE) {
                        no_dribble = false;
                        break;
                    }
                }

                if (no_dribble && is_beyond_three(events[j].position)) {
                    play.confidence = 0.80;
                    play.primary_player = events[j].player_id;
                    play.start_clock = events[i].game_clock;
                    play.end_clock = events[j].game_clock;
                    play.description = "Spot-up: catch-and-shoot from beyond the arc";
                    return play;
                }
            }
        }
    }

    play.confidence = 0.0;
    return play;
}

DetectedPlay PlayDetector::detect_off_screen(
    const std::vector<GameEvent>& events, int offensive_team) const
{
    DetectedPlay play;
    play.play_type = PlayType::OFF_SCREEN;
    play.team_id = offensive_team;

    // SCREEN (off-ball) -> PASS -> SHOT
    for (size_t i = 0; i < events.size(); ++i) {
        if (events[i].event_type != EventType::SCREEN) continue;
        if (events[i].team_id != offensive_team) continue;

        int screener = events[i].player_id;

        for (size_t j = i + 1; j < std::min(i + 4, events.size()); ++j) {
            if (events[j].event_type == EventType::PASS &&
                events[j].team_id == offensive_team) {

                for (size_t k = j + 1; k < std::min(j + 3, events.size()); ++k) {
                    bool is_shot = events[k].event_type == EventType::SHOT ||
                                   events[k].event_type == EventType::MADE_SHOT ||
                                   events[k].event_type == EventType::MISSED_SHOT;

                    if (is_shot && events[k].player_id != screener) {
                        play.confidence = 0.70;
                        play.primary_player = events[k].player_id;
                        play.secondary_player = screener;
                        play.start_clock = events[i].game_clock;
                        play.end_clock = events[k].game_clock;
                        play.description = "Off-screen: screen away from ball into catch-and-shoot";
                        return play;
                    }
                }
            }
        }
    }

    play.confidence = 0.0;
    return play;
}

DetectedPlay PlayDetector::detect_transition(
    const std::vector<GameEvent>& events, int offensive_team) const
{
    DetectedPlay play;
    play.play_type = PlayType::TRANSITION;
    play.team_id = offensive_team;

    // Similar to fast break but slower (shot within 10 seconds of possession change)
    for (size_t i = 0; i < events.size(); ++i) {
        bool is_trigger =
            events[i].event_type == EventType::STEAL ||
            events[i].event_type == EventType::REBOUND ||
            events[i].event_type == EventType::TURNOVER;

        if (!is_trigger) continue;

        double trigger_time = events[i].game_clock;

        for (size_t j = i + 1; j < events.size(); ++j) {
            double elapsed = trigger_time - events[j].game_clock;
            if (elapsed > 10.0) break;
            if (elapsed < 6.0) continue;  // too fast = fast break, not transition

            bool is_shot = events[j].event_type == EventType::SHOT ||
                           events[j].event_type == EventType::MADE_SHOT ||
                           events[j].event_type == EventType::MISSED_SHOT;

            if (is_shot) {
                play.confidence = 0.60;
                play.primary_player = events[j].player_id;
                play.start_clock = events[i].game_clock;
                play.end_clock = events[j].game_clock;
                play.description = "Transition: semi-fast attack before defense sets";
                return play;
            }
        }
    }

    play.confidence = 0.0;
    return play;
}

DetectedPlay PlayDetector::detect_handoff(
    const std::vector<GameEvent>& events, int offensive_team) const
{
    DetectedPlay play;
    play.play_type = PlayType::HANDOFF_PLAY;
    play.team_id = offensive_team;

    for (size_t i = 0; i < events.size(); ++i) {
        if (events[i].event_type != EventType::HANDOFF) continue;
        if (events[i].team_id != offensive_team) continue;

        // Look for immediate action after handoff
        for (size_t j = i + 1; j < std::min(i + 4, events.size()); ++j) {
            if (events[j].team_id != offensive_team) continue;

            bool is_action = events[j].event_type == EventType::DRIVE ||
                             events[j].event_type == EventType::DRIBBLE ||
                             events[j].event_type == EventType::SHOT ||
                             events[j].event_type == EventType::MADE_SHOT;

            if (is_action) {
                play.confidence = 0.70;
                play.primary_player = events[j].player_id;
                play.secondary_player = events[i].player_id;
                play.start_clock = events[i].game_clock;
                play.end_clock = events[j].game_clock;
                play.description = "Handoff play: dribble handoff into action";
                return play;
            }
        }
    }

    play.confidence = 0.0;
    return play;
}

DetectedPlay PlayDetector::detect_cut(
    const std::vector<GameEvent>& events, int offensive_team) const
{
    DetectedPlay play;
    play.play_type = PlayType::CUT_PLAY;
    play.team_id = offensive_team;

    for (size_t i = 0; i < events.size(); ++i) {
        if (events[i].event_type != EventType::CUT) continue;
        if (events[i].team_id != offensive_team) continue;

        int cutter = events[i].player_id;

        // Look for a pass to the cutter or a shot by the cutter
        for (size_t j = i + 1; j < std::min(i + 4, events.size()); ++j) {
            if (events[j].team_id != offensive_team) continue;

            if (events[j].event_type == EventType::PASS ||
                events[j].event_type == EventType::SHOT ||
                events[j].event_type == EventType::MADE_SHOT) {
                if (events[j].player_id == cutter || j == i + 1) {
                    play.confidence = 0.70;
                    play.primary_player = cutter;
                    play.start_clock = events[i].game_clock;
                    play.end_clock = events[j].game_clock;
                    play.description = "Cut play: off-ball cut to the basket";

                    if (is_in_paint(events[j].position)) {
                        play.confidence = 0.85;
                    }
                    return play;
                }
            }
        }
    }

    play.confidence = 0.0;
    return play;
}

// ═══════════════════════════════════════════════════════════════════════════
// Helpers
// ═══════════════════════════════════════════════════════════════════════════

bool PlayDetector::is_in_paint(const Position& pos) {
    // Paint is roughly a rectangle near the basket
    // Basket at approximately (5.25, 25.0) on the offensive end
    // Also check the far end at (94 - 5.25, 25.0)
    double dx1 = std::abs(pos.x - BASKET_X);
    double dy1 = std::abs(pos.y - BASKET_Y);
    double dx2 = std::abs(pos.x - (COURT_LENGTH - BASKET_X));
    double dy2 = std::abs(pos.y - BASKET_Y);

    return (dx1 < PAINT_RADIUS && dy1 < PAINT_RADIUS) ||
           (dx2 < PAINT_RADIUS && dy2 < PAINT_RADIUS);
}

bool PlayDetector::is_beyond_three(const Position& pos) {
    // Distance from the nearest basket
    double d1 = std::sqrt(std::pow(pos.x - BASKET_X, 2) +
                           std::pow(pos.y - BASKET_Y, 2));
    double d2 = std::sqrt(std::pow(pos.x - (COURT_LENGTH - BASKET_X), 2) +
                           std::pow(pos.y - BASKET_Y, 2));
    double min_dist = std::min(d1, d2);
    return min_dist > THREE_PT_DIST;
}

double PlayDetector::advancement_speed(const GameEvent& a, const GameEvent& b) {
    double dist = a.position.distance_to(b.position);
    double dt = std::abs(a.game_clock - b.game_clock);
    if (dt < 0.01) return 0.0;
    return dist / dt;  // feet per second
}

} // namespace nba
