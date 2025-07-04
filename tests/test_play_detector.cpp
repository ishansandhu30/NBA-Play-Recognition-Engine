#include <iostream>
#include <cassert>
#include <cmath>
#include <vector>
#include <string>
#include <algorithm>

#include "engine/event_types.h"
#include "engine/play_detector.h"
#include "engine/possession_tracker.h"
#include "ai/rule_engine.h"
#include "ai/feature_extractor.h"

using namespace nba;

static int tests_passed = 0;
static int tests_failed = 0;

#define TEST(name) \
    std::cout << "  TEST: " << #name << " ... "; \
    try

#define PASS() \
    std::cout << "PASSED\n"; tests_passed++

#define FAIL(msg) \
    std::cout << "FAILED: " << msg << "\n"; tests_failed++

// Helper to create a GameEvent quickly
static GameEvent make_event(EventType type, int player, int team,
                             double clock, double x, double y) {
    GameEvent e;
    e.event_type = type;
    e.player_id = player;
    e.team_id = team;
    e.game_clock = clock;
    e.shot_clock = 24.0 - (720.0 - clock);
    e.position = {x, y};
    e.period = 1;
    return e;
}

// ── Pick-and-Roll Detection ─────────────────────────────────────────────────

void test_detect_pick_and_roll() {
    TEST(detect_pick_and_roll) {
        PlayDetector detector;

        std::vector<GameEvent> events = {
            make_event(EventType::DRIBBLE, 101, 100, 715.0, 60.0, 25.0),
            make_event(EventType::SCREEN,  105, 100, 712.0, 32.0, 27.0),
            make_event(EventType::DRIVE,   101, 100, 710.5, 26.0, 25.0),
            make_event(EventType::MADE_SHOT, 101, 100, 709.0, 8.0, 24.0),
        };

        auto plays = detector.analyze_events(events, 100);

        bool found_pnr = false;
        for (const auto& p : plays) {
            if (p.play_type == PlayType::PICK_AND_ROLL && p.confidence > 0.5) {
                found_pnr = true;
                if (p.primary_player != 101) {
                    FAIL("Expected primary player 101 for PnR");
                    return;
                }
                if (p.secondary_player != 105) {
                    FAIL("Expected secondary player 105 (screener) for PnR");
                    return;
                }
            }
        }

        if (!found_pnr) {
            FAIL("Pick-and-roll not detected");
            return;
        }

        PASS();
    } catch (const std::exception& e) {
        FAIL(e.what());
    }
}

// ── Isolation Detection ─────────────────────────────────────────────────────

void test_detect_isolation() {
    TEST(detect_isolation) {
        PlayDetector detector;

        std::vector<GameEvent> events = {
            make_event(EventType::DRIBBLE, 201, 200, 700.0, 55.0, 28.0),
            make_event(EventType::DRIBBLE, 201, 200, 698.0, 58.0, 26.0),
            make_event(EventType::DRIBBLE, 201, 200, 696.0, 62.0, 25.0),
            make_event(EventType::DRIVE,   201, 200, 694.0, 70.0, 24.0),
            make_event(EventType::MADE_SHOT, 201, 200, 692.0, 85.0, 25.0),
        };

        auto plays = detector.analyze_events(events, 200);

        bool found_iso = false;
        for (const auto& p : plays) {
            if (p.play_type == PlayType::ISOLATION && p.confidence > 0.5) {
                found_iso = true;
                if (p.primary_player != 201) {
                    FAIL("Expected primary player 201 for ISO");
                    return;
                }
            }
        }

        if (!found_iso) {
            FAIL("Isolation not detected");
            return;
        }

        PASS();
    } catch (const std::exception& e) {
        FAIL(e.what());
    }
}

// ── Fast Break Detection ────────────────────────────────────────────────────

void test_detect_fast_break() {
    TEST(detect_fast_break) {
        PlayDetector detector;

        std::vector<GameEvent> events = {
            make_event(EventType::STEAL,    102, 100, 570.0, 80.0, 28.0),
            make_event(EventType::DRIBBLE,  102, 100, 568.0, 50.0, 25.0),
            make_event(EventType::MADE_SHOT, 102, 100, 566.0, 6.0, 24.0),
        };

        auto plays = detector.analyze_events(events, 100);

        bool found_fb = false;
        for (const auto& p : plays) {
            if (p.play_type == PlayType::FAST_BREAK && p.confidence > 0.5) {
                found_fb = true;
            }
        }

        if (!found_fb) {
            FAIL("Fast break not detected");
            return;
        }

        PASS();
    } catch (const std::exception& e) {
        FAIL(e.what());
    }
}

// ── Post-Up Detection ───────────────────────────────────────────────────────

void test_detect_post_up() {
    TEST(detect_post_up) {
        PlayDetector detector;

        std::vector<GameEvent> events = {
            make_event(EventType::PASS,       101, 100, 680.0, 30.0, 25.0),
            make_event(EventType::POST_ENTRY, 101, 100, 678.0, 10.0, 18.0),
            make_event(EventType::DRIBBLE,    105, 100, 676.0, 7.0, 22.0),
            make_event(EventType::MADE_SHOT,  105, 100, 674.0, 5.5, 24.0),
        };

        auto plays = detector.analyze_events(events, 100);

        bool found_post = false;
        for (const auto& p : plays) {
            if (p.play_type == PlayType::POST_UP && p.confidence > 0.5) {
                found_post = true;
            }
        }

        if (!found_post) {
            FAIL("Post-up not detected");
            return;
        }

        PASS();
    } catch (const std::exception& e) {
        FAIL(e.what());
    }
}

// ── Spot-Up Detection ───────────────────────────────────────────────────────

void test_detect_spot_up() {
    TEST(detect_spot_up) {
        PlayDetector detector;

        // Pass directly to a shooter beyond the arc, no dribbles
        std::vector<GameEvent> events = {
            make_event(EventType::PASS,      101, 100, 660.0, 35.0, 25.0),
            make_event(EventType::MADE_SHOT, 104, 100, 658.5, 30.0, 5.0),  // corner 3
        };

        auto plays = detector.analyze_events(events, 100);

        bool found_spot = false;
        for (const auto& p : plays) {
            if (p.play_type == PlayType::SPOT_UP && p.confidence > 0.5) {
                found_spot = true;
            }
        }

        if (!found_spot) {
            FAIL("Spot-up not detected");
            return;
        }

        PASS();
    } catch (const std::exception& e) {
        FAIL(e.what());
    }
}

// ── Handoff Detection ───────────────────────────────────────────────────────

void test_detect_handoff() {
    TEST(detect_handoff) {
        PlayDetector detector;

        std::vector<GameEvent> events = {
            make_event(EventType::DRIBBLE,   101, 100, 650.0, 40.0, 25.0),
            make_event(EventType::HANDOFF,   105, 100, 648.0, 35.0, 22.0),
            make_event(EventType::DRIVE,     102, 100, 646.0, 25.0, 20.0),
            make_event(EventType::MADE_SHOT, 102, 100, 644.0, 12.0, 23.0),
        };

        auto plays = detector.analyze_events(events, 100);

        bool found_handoff = false;
        for (const auto& p : plays) {
            if (p.play_type == PlayType::HANDOFF_PLAY && p.confidence > 0.5) {
                found_handoff = true;
            }
        }

        if (!found_handoff) {
            FAIL("Handoff play not detected");
            return;
        }

        PASS();
    } catch (const std::exception& e) {
        FAIL(e.what());
    }
}

// ── Cut Detection ───────────────────────────────────────────────────────────

void test_detect_cut() {
    TEST(detect_cut) {
        PlayDetector detector;

        std::vector<GameEvent> events = {
            make_event(EventType::DRIBBLE,   201, 200, 640.0, 60.0, 25.0),
            make_event(EventType::CUT,       204, 200, 638.0, 75.0, 30.0),
            make_event(EventType::PASS,      204, 200, 637.0, 62.0, 25.0),
            make_event(EventType::MADE_SHOT, 204, 200, 636.0, 87.5, 25.0),
        };

        auto plays = detector.analyze_events(events, 200);

        bool found_cut = false;
        for (const auto& p : plays) {
            if (p.play_type == PlayType::CUT_PLAY && p.confidence > 0.5) {
                found_cut = true;
            }
        }

        if (!found_cut) {
            FAIL("Cut play not detected");
            return;
        }

        PASS();
    } catch (const std::exception& e) {
        FAIL(e.what());
    }
}

// ── No False Positive on Empty Events ───────────────────────────────────────

void test_no_false_positive_empty() {
    TEST(no_false_positive_empty) {
        PlayDetector detector;

        std::vector<GameEvent> events;
        auto plays = detector.analyze_events(events, 100);

        if (!plays.empty()) {
            FAIL("Detected plays from empty event list");
            return;
        }

        PASS();
    } catch (const std::exception& e) {
        FAIL(e.what());
    }
}

// ── Possession Tracker Basic ────────────────────────────────────────────────

void test_possession_tracker_basic() {
    TEST(possession_tracker_basic) {
        PossessionTracker tracker;
        int completions = 0;

        tracker.on_possession_complete([&](const Possession& p) {
            completions++;
        });

        // Home team possession
        tracker.process_event(make_event(EventType::INBOUND, 101, 100, 720.0, 88.0, 25.0));
        tracker.process_event(make_event(EventType::DRIBBLE, 101, 100, 718.0, 60.0, 25.0));
        tracker.process_event(make_event(EventType::MADE_SHOT, 101, 100, 715.0, 8.0, 24.0));

        // Made shot triggers possession change
        if (completions != 1) {
            FAIL("Expected 1 possession completion after made shot, got "
                 + std::to_string(completions));
            return;
        }

        PASS();
    } catch (const std::exception& e) {
        FAIL(e.what());
    }
}

// ── Rule Engine Classification ──────────────────────────────────────────────

void test_rule_engine_pnr() {
    TEST(rule_engine_pnr) {
        RuleEngine engine;

        Possession poss;
        poss.possession_id = 1;
        poss.offensive_team = 100;
        poss.defensive_team = 200;
        poss.start_clock = 715.0;
        poss.end_clock = 709.0;
        poss.period = 1;
        poss.events = {
            make_event(EventType::DRIBBLE,   101, 100, 715.0, 60.0, 25.0),
            make_event(EventType::SCREEN,    105, 100, 712.0, 32.0, 27.0),
            make_event(EventType::DRIVE,     101, 100, 710.5, 26.0, 25.0),
            make_event(EventType::MADE_SHOT, 101, 100, 709.0, 8.0, 24.0),
        };

        auto results = engine.classify(poss);

        bool found_pnr = false;
        for (const auto& r : results) {
            if (r.play_type == PlayType::PICK_AND_ROLL && r.confidence > 0.4) {
                found_pnr = true;
            }
        }

        if (!found_pnr) {
            FAIL("Rule engine did not classify PnR possession");
            return;
        }

        PASS();
    } catch (const std::exception& e) {
        FAIL(e.what());
    }
}

// ── Feature Extractor ───────────────────────────────────────────────────────

void test_feature_extractor() {
    TEST(feature_extractor) {
        FeatureExtractor extractor;

        Possession poss;
        poss.possession_id = 1;
        poss.offensive_team = 100;
        poss.start_clock = 700.0;
        poss.end_clock = 690.0;
        poss.period = 2;
        poss.events = {
            make_event(EventType::DRIBBLE, 101, 100, 700.0, 60.0, 25.0),
            make_event(EventType::PASS,    101, 100, 698.0, 40.0, 30.0),
            make_event(EventType::SCREEN,  105, 100, 696.0, 30.0, 25.0),
            make_event(EventType::DRIVE,   102, 100, 694.0, 20.0, 22.0),
            make_event(EventType::MADE_SHOT, 102, 100, 692.0, 6.0, 24.0),
        };

        PlayFeatures features = extractor.extract(poss);

        if (features.num_dribbles != 1) {
            FAIL("Expected 1 dribble, got " + std::to_string(features.num_dribbles));
            return;
        }
        if (features.num_passes != 1) {
            FAIL("Expected 1 pass, got " + std::to_string(features.num_passes));
            return;
        }
        if (features.num_screens != 1) {
            FAIL("Expected 1 screen, got " + std::to_string(features.num_screens));
            return;
        }
        if (features.num_shots != 1) {
            FAIL("Expected 1 shot, got " + std::to_string(features.num_shots));
            return;
        }
        if (features.total_events != 5) {
            FAIL("Expected 5 total events, got " + std::to_string(features.total_events));
            return;
        }
        if (features.offensive_team != 100) {
            FAIL("Expected team 100");
            return;
        }
        if (std::abs(features.possession_duration - 10.0) > 0.1) {
            FAIL("Expected ~10s duration, got "
                 + std::to_string(features.possession_duration));
            return;
        }

        // Test vector conversion
        auto vec = features.to_vector();
        if (vec.size() != PlayFeatures::feature_names().size()) {
            FAIL("Feature vector size mismatch");
            return;
        }

        PASS();
    } catch (const std::exception& e) {
        FAIL(e.what());
    }
}

// ── Feature Extractor CSV ───────────────────────────────────────────────────

void test_feature_extractor_csv() {
    TEST(feature_extractor_csv) {
        FeatureExtractor extractor;

        Possession poss;
        poss.offensive_team = 100;
        poss.start_clock = 700.0;
        poss.end_clock = 694.0;
        poss.events = {
            make_event(EventType::DRIBBLE, 101, 100, 700.0, 50.0, 25.0),
            make_event(EventType::PASS,    101, 100, 698.0, 30.0, 20.0),
            make_event(EventType::SHOT,    102, 100, 696.0, 10.0, 24.0),
        };

        auto features = extractor.extract(poss);
        std::vector<PlayFeatures> batch = {features};
        std::string csv = extractor.to_csv(batch);

        // Should have header + 1 data row
        int newlines = 0;
        for (char c : csv) if (c == '\n') newlines++;
        if (newlines != 2) {
            FAIL("Expected 2 lines (header + 1 row), got " + std::to_string(newlines));
            return;
        }

        // Header should start with feature names
        if (csv.find("num_passes") == std::string::npos) {
            FAIL("CSV header missing feature names");
            return;
        }

        PASS();
    } catch (const std::exception& e) {
        FAIL(e.what());
    }
}

int main() {
    std::cout << "\n=== Play Detector Tests ===\n\n";

    test_detect_pick_and_roll();
    test_detect_isolation();
    test_detect_fast_break();
    test_detect_post_up();
    test_detect_spot_up();
    test_detect_handoff();
    test_detect_cut();
    test_no_false_positive_empty();
    test_possession_tracker_basic();
    test_rule_engine_pnr();
    test_feature_extractor();
    test_feature_extractor_csv();

    std::cout << "\n=== Results: " << tests_passed << " passed, "
              << tests_failed << " failed ===\n\n";

    return tests_failed > 0 ? 1 : 0;
}
