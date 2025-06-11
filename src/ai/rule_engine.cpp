#include "ai/rule_engine.h"
#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace nba {

RuleEngine::RuleEngine() = default;

std::vector<DetectedPlay> RuleEngine::classify(const Possession& possession) const {
    if (possession.events.size() < 2) return {};

    // Evaluate all play type hypotheses
    struct Hypothesis {
        PlayType type;
        double confidence;
    };

    std::vector<Hypothesis> hypotheses = {
        { PlayType::PICK_AND_ROLL, rule_pick_and_roll(possession) },
        { PlayType::ISOLATION,     rule_isolation(possession) },
        { PlayType::FAST_BREAK,    rule_fast_break(possession) },
        { PlayType::POST_UP,       rule_post_up(possession) },
        { PlayType::SPOT_UP,       rule_spot_up(possession) },
        { PlayType::OFF_SCREEN,    rule_off_screen(possession) },
        { PlayType::TRANSITION,    rule_transition(possession) },
        { PlayType::HANDOFF_PLAY,  rule_handoff(possession) },
        { PlayType::CUT_PLAY,      rule_cut(possession) },
    };

    // Sort by confidence
    std::sort(hypotheses.begin(), hypotheses.end(),
              [](const Hypothesis& a, const Hypothesis& b) {
                  return a.confidence > b.confidence;
              });

    // Convert to DetectedPlay objects (only those above threshold)
    std::vector<DetectedPlay> results;
    for (const auto& h : hypotheses) {
        if (h.confidence < 0.25) break;

        DetectedPlay play;
        play.play_type = h.type;
        play.confidence = h.confidence;
        play.possession_id = possession.possession_id;
        play.team_id = possession.offensive_team;
        play.start_clock = possession.start_clock;
        play.end_clock = possession.end_clock;
        play.period = possession.period;
        play.primary_player = dominant_player(possession);
        play.description = std::string("Rule-based: ") + play_type_name(h.type);
        results.push_back(play);
    }

    return results;
}

std::vector<DetectedPlay> RuleEngine::classify_from_features(const PlayFeatures& features) const {
    struct Hypothesis {
        PlayType type;
        double confidence;
    };

    std::vector<Hypothesis> hypotheses = {
        { PlayType::PICK_AND_ROLL, feature_rule_pick_and_roll(features) },
        { PlayType::ISOLATION,     feature_rule_isolation(features) },
        { PlayType::FAST_BREAK,    feature_rule_fast_break(features) },
        { PlayType::POST_UP,       feature_rule_post_up(features) },
        { PlayType::SPOT_UP,       feature_rule_spot_up(features) },
    };

    std::sort(hypotheses.begin(), hypotheses.end(),
              [](const Hypothesis& a, const Hypothesis& b) {
                  return a.confidence > b.confidence;
              });

    std::vector<DetectedPlay> results;
    for (const auto& h : hypotheses) {
        if (h.confidence < 0.25) break;
        DetectedPlay play;
        play.play_type = h.type;
        play.confidence = h.confidence;
        play.team_id = features.offensive_team;
        play.period = features.period;
        play.description = std::string("Feature-rule: ") + play_type_name(h.type);
        results.push_back(play);
    }

    return results;
}

double RuleEngine::evaluate_hypothesis(PlayType hypothesis,
                                        const Possession& possession) const {
    switch (hypothesis) {
        case PlayType::PICK_AND_ROLL: return rule_pick_and_roll(possession);
        case PlayType::ISOLATION:     return rule_isolation(possession);
        case PlayType::FAST_BREAK:    return rule_fast_break(possession);
        case PlayType::POST_UP:       return rule_post_up(possession);
        case PlayType::SPOT_UP:       return rule_spot_up(possession);
        case PlayType::OFF_SCREEN:    return rule_off_screen(possession);
        case PlayType::TRANSITION:    return rule_transition(possession);
        case PlayType::HANDOFF_PLAY:  return rule_handoff(possession);
        case PlayType::CUT_PLAY:      return rule_cut(possession);
        default: return 0.0;
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// Possession-based rules
// ═══════════════════════════════════════════════════════════════════════════

double RuleEngine::rule_pick_and_roll(const Possession& poss) const {
    double score = 0.0;

    int screens = count_event_type(poss, EventType::SCREEN);
    if (screens == 0) return 0.0;

    score += 0.3;  // has a screen

    if (has_event_sequence(poss, EventType::SCREEN, EventType::DRIBBLE)) {
        score += 0.25;
    }
    if (has_event_sequence(poss, EventType::SCREEN, EventType::DRIVE)) {
        score += 0.25;
    }

    int drives = count_event_type(poss, EventType::DRIVE);
    if (drives > 0) score += 0.1;

    // PnR typically has moderate possession duration
    double duration = poss.duration_seconds();
    if (duration >= 4.0 && duration <= 14.0) score += 0.1;

    return std::min(score, 0.95);
}

double RuleEngine::rule_isolation(const Possession& poss) const {
    double score = 0.0;

    int dribbles = count_event_type(poss, EventType::DRIBBLE);
    int drives = count_event_type(poss, EventType::DRIVE);
    int passes = count_event_type(poss, EventType::PASS);
    int screens = count_event_type(poss, EventType::SCREEN);

    // Isolation = lots of dribbles, few passes, no screens
    if (screens > 0) return 0.0;

    if (dribbles + drives >= 3) score += 0.3;
    if (dribbles + drives >= 5) score += 0.2;
    if (passes <= 1) score += 0.2;

    // Check that one player dominates the touches
    int dom = dominant_player(poss);
    int dom_touches = 0;
    for (const auto& e : poss.events) {
        if (e.player_id == dom) ++dom_touches;
    }
    double dom_ratio = static_cast<double>(dom_touches) / poss.events.size();
    if (dom_ratio > 0.6) score += 0.2;

    return std::min(score, 0.95);
}

double RuleEngine::rule_fast_break(const Possession& poss) const {
    double score = 0.0;

    double duration = poss.duration_seconds();
    if (duration > 7.0) return 0.0;  // too slow for a fast break

    if (duration <= 4.0) score += 0.4;
    else if (duration <= 6.0) score += 0.2;

    // Should have few total events
    if (poss.events.size() <= 5) score += 0.2;

    // Check for a trigger event
    if (!poss.events.empty()) {
        auto first_type = poss.events.front().event_type;
        if (first_type == EventType::STEAL || first_type == EventType::REBOUND) {
            score += 0.2;
        }
    }

    // Paint finish boosts confidence
    double paint_ratio = paint_touch_ratio(poss);
    if (paint_ratio > 0.3) score += 0.15;

    return std::min(score, 0.95);
}

double RuleEngine::rule_post_up(const Possession& poss) const {
    double score = 0.0;

    int post_entries = count_event_type(poss, EventType::POST_ENTRY);
    if (post_entries == 0) return 0.0;

    score += 0.4;

    double paint_ratio = paint_touch_ratio(poss);
    if (paint_ratio > 0.3) score += 0.25;
    if (paint_ratio > 0.5) score += 0.15;

    if (has_event_sequence(poss, EventType::POST_ENTRY, EventType::DRIBBLE)) {
        score += 0.1;
    }

    return std::min(score, 0.95);
}

double RuleEngine::rule_spot_up(const Possession& poss) const {
    double score = 0.0;

    int passes = count_event_type(poss, EventType::PASS);
    int shots = count_event_type(poss, EventType::SHOT) +
                count_event_type(poss, EventType::MADE_SHOT) +
                count_event_type(poss, EventType::MISSED_SHOT);
    int dribbles = count_event_type(poss, EventType::DRIBBLE);

    if (shots == 0) return 0.0;

    if (has_event_sequence(poss, EventType::PASS, EventType::SHOT) ||
        has_event_sequence(poss, EventType::PASS, EventType::MADE_SHOT) ||
        has_event_sequence(poss, EventType::PASS, EventType::MISSED_SHOT)) {
        score += 0.4;
    }

    if (dribbles <= 1) score += 0.2;
    if (passes >= 2) score += 0.1;

    return std::min(score, 0.95);
}

double RuleEngine::rule_off_screen(const Possession& poss) const {
    double score = 0.0;

    int screens = count_event_type(poss, EventType::SCREEN);
    if (screens == 0) return 0.0;

    // Off-screen: screen + pass + shot (screen is off-ball)
    if (has_event_sequence(poss, EventType::SCREEN, EventType::PASS)) {
        score += 0.35;
    }

    int passes = count_event_type(poss, EventType::PASS);
    if (passes >= 2) score += 0.15;

    int dribbles = count_event_type(poss, EventType::DRIBBLE);
    if (dribbles <= 1) score += 0.15;

    return std::min(score, 0.90);
}

double RuleEngine::rule_transition(const Possession& poss) const {
    double score = 0.0;

    double duration = poss.duration_seconds();
    if (duration < 6.0 || duration > 12.0) return 0.0;

    score += 0.3;

    int passes = count_event_type(poss, EventType::PASS);
    if (passes >= 1 && passes <= 3) score += 0.15;

    if (!poss.events.empty()) {
        auto first_type = poss.events.front().event_type;
        if (first_type == EventType::STEAL || first_type == EventType::REBOUND) {
            score += 0.2;
        }
    }

    return std::min(score, 0.85);
}

double RuleEngine::rule_handoff(const Possession& poss) const {
    double score = 0.0;

    int handoffs = count_event_type(poss, EventType::HANDOFF);
    if (handoffs == 0) return 0.0;

    score += 0.5;

    if (has_event_sequence(poss, EventType::HANDOFF, EventType::DRIVE)) {
        score += 0.2;
    }
    if (has_event_sequence(poss, EventType::HANDOFF, EventType::DRIBBLE)) {
        score += 0.15;
    }

    return std::min(score, 0.90);
}

double RuleEngine::rule_cut(const Possession& poss) const {
    double score = 0.0;

    int cuts = count_event_type(poss, EventType::CUT);
    if (cuts == 0) return 0.0;

    score += 0.4;

    if (has_event_sequence(poss, EventType::CUT, EventType::PASS)) {
        score += 0.2;
    }

    double paint_ratio = paint_touch_ratio(poss);
    if (paint_ratio > 0.3) score += 0.15;

    return std::min(score, 0.90);
}

// ═══════════════════════════════════════════════════════════════════════════
// Feature-based rules
// ═══════════════════════════════════════════════════════════════════════════

double RuleEngine::feature_rule_pick_and_roll(const PlayFeatures& f) const {
    if (f.num_screens == 0) return 0.0;
    double score = 0.3;
    if (f.num_drives > 0) score += 0.2;
    if (f.num_dribbles >= 2) score += 0.15;
    if (f.possession_duration >= 4.0 && f.possession_duration <= 14.0) score += 0.1;
    return std::min(score, 0.90);
}

double RuleEngine::feature_rule_isolation(const PlayFeatures& f) const {
    if (f.num_screens > 0) return 0.0;
    double score = 0.0;
    if (f.num_dribbles + f.num_drives >= 3) score += 0.4;
    if (f.num_passes <= 1) score += 0.25;
    if (f.possession_duration >= 6.0) score += 0.1;
    return std::min(score, 0.90);
}

double RuleEngine::feature_rule_fast_break(const PlayFeatures& f) const {
    if (f.possession_duration > 7.0) return 0.0;
    double score = 0.0;
    if (f.possession_duration <= 4.0) score += 0.45;
    if (f.total_events <= 5) score += 0.2;
    if (f.max_ball_speed > 10.0) score += 0.15;
    if (f.paint_time_ratio > 0.3) score += 0.1;
    return std::min(score, 0.95);
}

double RuleEngine::feature_rule_post_up(const PlayFeatures& f) const {
    if (f.num_post_entries == 0) return 0.0;
    double score = 0.4;
    if (f.paint_time_ratio > 0.4) score += 0.3;
    if (f.num_dribbles >= 1) score += 0.1;
    return std::min(score, 0.90);
}

double RuleEngine::feature_rule_spot_up(const PlayFeatures& f) const {
    if (f.num_shots == 0) return 0.0;
    double score = 0.0;
    if (f.num_dribbles <= 1) score += 0.3;
    if (f.num_passes >= 1) score += 0.2;
    if (f.three_pt_ratio > 0.3) score += 0.2;
    return std::min(score, 0.85);
}

// ═══════════════════════════════════════════════════════════════════════════
// Helpers
// ═══════════════════════════════════════════════════════════════════════════

int RuleEngine::count_event_type(const Possession& poss, EventType type) const {
    int count = 0;
    for (const auto& e : poss.events) {
        if (e.event_type == type) ++count;
    }
    return count;
}

bool RuleEngine::has_event_sequence(const Possession& poss,
                                     EventType first, EventType second,
                                     double max_gap_seconds) const {
    for (size_t i = 0; i < poss.events.size(); ++i) {
        if (poss.events[i].event_type != first) continue;

        for (size_t j = i + 1; j < poss.events.size(); ++j) {
            double gap = poss.events[i].game_clock - poss.events[j].game_clock;
            if (gap > max_gap_seconds) break;

            if (poss.events[j].event_type == second) {
                return true;
            }
        }
    }
    return false;
}

double RuleEngine::paint_touch_ratio(const Possession& poss) const {
    if (poss.events.empty()) return 0.0;

    int paint_count = 0;
    for (const auto& e : poss.events) {
        double dx1 = std::abs(e.position.x - 5.25);
        double dy1 = std::abs(e.position.y - 25.0);
        double dx2 = std::abs(e.position.x - 88.75);
        double dy2 = std::abs(e.position.y - 25.0);

        if ((dx1 < 8.0 && dy1 < 8.0) || (dx2 < 8.0 && dy2 < 8.0)) {
            ++paint_count;
        }
    }

    return static_cast<double>(paint_count) / poss.events.size();
}

int RuleEngine::dominant_player(const Possession& poss) const {
    std::unordered_map<int, int> touch_count;
    for (const auto& e : poss.events) {
        if (e.player_id != 0 && e.team_id == poss.offensive_team) {
            touch_count[e.player_id]++;
        }
    }

    int best_player = 0;
    int best_count = 0;
    for (const auto& [player, count] : touch_count) {
        if (count > best_count) {
            best_count = count;
            best_player = player;
        }
    }
    return best_player;
}

} // namespace nba
