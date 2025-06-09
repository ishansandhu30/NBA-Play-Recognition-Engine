#pragma once

#include <vector>
#include <string>
#include "engine/event_types.h"

namespace nba {

/// Rule-based play classification system.
/// Combines temporal patterns, spatial analysis, and game context
/// to classify possessions with confidence scores.
/// Acts as a complement to the pattern-matching PlayDetector,
/// providing a second opinion based on broader heuristics.
class RuleEngine {
public:
    RuleEngine();

    /// Classify a possession using rule-based reasoning.
    /// Returns a ranked list of possible play types with confidence scores.
    std::vector<DetectedPlay> classify(const Possession& possession) const;

    /// Classify from raw features (for integration with ML pipeline).
    std::vector<DetectedPlay> classify_from_features(const PlayFeatures& features) const;

    /// Evaluate a single play type hypothesis against the evidence.
    double evaluate_hypothesis(PlayType hypothesis,
                               const Possession& possession) const;

private:
    // ── Rule evaluators (each returns a confidence 0.0 - 1.0) ───────────

    double rule_pick_and_roll(const Possession& poss) const;
    double rule_isolation(const Possession& poss) const;
    double rule_fast_break(const Possession& poss) const;
    double rule_post_up(const Possession& poss) const;
    double rule_spot_up(const Possession& poss) const;
    double rule_off_screen(const Possession& poss) const;
    double rule_transition(const Possession& poss) const;
    double rule_handoff(const Possession& poss) const;
    double rule_cut(const Possession& poss) const;

    // ── Feature-based rules ─────────────────────────────────────────────

    double feature_rule_pick_and_roll(const PlayFeatures& f) const;
    double feature_rule_isolation(const PlayFeatures& f) const;
    double feature_rule_fast_break(const PlayFeatures& f) const;
    double feature_rule_post_up(const PlayFeatures& f) const;
    double feature_rule_spot_up(const PlayFeatures& f) const;

    // ── Helpers ─────────────────────────────────────────────────────────

    int count_event_type(const Possession& poss, EventType type) const;
    bool has_event_sequence(const Possession& poss,
                            EventType first, EventType second,
                            double max_gap_seconds = 4.0) const;
    double paint_touch_ratio(const Possession& poss) const;
    int dominant_player(const Possession& poss) const;
};

} // namespace nba
