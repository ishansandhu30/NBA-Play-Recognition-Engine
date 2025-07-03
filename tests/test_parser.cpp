#include <iostream>
#include <cassert>
#include <cmath>
#include <string>

#include <nlohmann/json.hpp>
#include "ingestion/event_parser.h"
#include "engine/event_types.h"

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

#define ASSERT_EQ(a, b) \
    if ((a) != (b)) { \
        std::cout << "FAILED: " << #a << " != " << #b \
                  << " (" << static_cast<long long>(a) << " vs " << static_cast<long long>(b) << ")\n"; \
        tests_failed++; \
        return; \
    }

#define ASSERT_NEAR(a, b, eps) \
    if (std::abs((a) - (b)) > (eps)) { \
        std::cout << "FAILED: " << #a << " !~= " << #b \
                  << " (" << (a) << " vs " << (b) << ")\n"; \
        tests_failed++; \
        return; \
    }

void test_parse_basic_event() {
    TEST(parse_basic_event) {
        EventParser parser;

        nlohmann::json j = {
            {"event_id", 42},
            {"game_clock", 350.5},
            {"period", 2},
            {"shot_clock", 14.0},
            {"event_type", "PASS"},
            {"player_id", 101},
            {"team_id", 1610612744},
            {"position", {{"x", 35.5}, {"y", 22.0}}},
            {"description", "Entry pass to wing"}
        };

        GameEvent event = parser.parse(j);

        ASSERT_EQ(event.event_id, 42u);
        ASSERT_NEAR(event.game_clock, 350.5, 0.01);
        ASSERT_EQ(event.period, 2);
        ASSERT_NEAR(event.shot_clock, 14.0, 0.01);
        ASSERT_EQ(event.event_type, EventType::PASS);
        ASSERT_EQ(event.player_id, 101);
        ASSERT_EQ(event.team_id, 1610612744);
        ASSERT_NEAR(event.position.x, 35.5, 0.01);
        ASSERT_NEAR(event.position.y, 22.0, 0.01);

        PASS();
    } catch (const std::exception& e) {
        FAIL(e.what());
    }
}

void test_parse_missing_fields() {
    TEST(parse_missing_fields) {
        EventParser parser;

        nlohmann::json j = {
            {"event_type", "DRIBBLE"},
            {"player_id", 201}
        };

        GameEvent event = parser.parse(j);

        ASSERT_EQ(event.event_type, EventType::DRIBBLE);
        ASSERT_EQ(event.player_id, 201);
        // Defaults
        ASSERT_NEAR(event.game_clock, 720.0, 0.01);
        ASSERT_EQ(event.period, 1);
        ASSERT_NEAR(event.shot_clock, 24.0, 0.01);
        ASSERT_NEAR(event.position.x, 0.0, 0.01);
        ASSERT_NEAR(event.position.y, 0.0, 0.01);

        PASS();
    } catch (const std::exception& e) {
        FAIL(e.what());
    }
}

void test_parse_all_event_types() {
    TEST(parse_all_event_types) {
        EventParser parser;
        std::vector<std::pair<std::string, EventType>> types = {
            {"PASS", EventType::PASS},
            {"DRIBBLE", EventType::DRIBBLE},
            {"SCREEN", EventType::SCREEN},
            {"SHOT", EventType::SHOT},
            {"MADE_SHOT", EventType::MADE_SHOT},
            {"MISSED_SHOT", EventType::MISSED_SHOT},
            {"TURNOVER", EventType::TURNOVER},
            {"REBOUND", EventType::REBOUND},
            {"STEAL", EventType::STEAL},
            {"BLOCK", EventType::BLOCK},
            {"FOUL", EventType::FOUL},
            {"FREE_THROW", EventType::FREE_THROW},
            {"HANDOFF", EventType::HANDOFF},
            {"CUT", EventType::CUT},
            {"POST_ENTRY", EventType::POST_ENTRY},
            {"DRIVE", EventType::DRIVE},
        };

        for (const auto& [name, expected] : types) {
            nlohmann::json j = {{"event_type", name}};
            GameEvent event = parser.parse(j);
            if (event.event_type != expected) {
                std::cout << "FAILED: event type " << name << " parsed incorrectly\n";
                tests_failed++;
                return;
            }
        }

        PASS();
    } catch (const std::exception& e) {
        FAIL(e.what());
    }
}

void test_parse_unknown_event_type() {
    TEST(parse_unknown_event_type) {
        EventParser parser;

        nlohmann::json j = {{"event_type", "INVALID_TYPE"}};
        GameEvent event = parser.parse(j);

        ASSERT_EQ(event.event_type, EventType::UNKNOWN_EVENT);

        PASS();
    } catch (const std::exception& e) {
        FAIL(e.what());
    }
}

void test_parse_string_json() {
    TEST(parse_string_json) {
        EventParser parser;

        std::string raw = R"({
            "event_id": 99,
            "event_type": "SCREEN",
            "player_id": 105,
            "team_id": 1610612744,
            "game_clock": 500.0,
            "position": {"x": 30.0, "y": 25.0}
        })";

        GameEvent event = parser.parse_string(raw);

        ASSERT_EQ(event.event_id, 99u);
        ASSERT_EQ(event.event_type, EventType::SCREEN);
        ASSERT_EQ(event.player_id, 105);
        ASSERT_NEAR(event.position.x, 30.0, 0.01);

        PASS();
    } catch (const std::exception& e) {
        FAIL(e.what());
    }
}

void test_parse_invalid_json_string() {
    TEST(parse_invalid_json_string) {
        EventParser parser;

        GameEvent event = parser.parse_string("not valid json {{{");

        ASSERT_EQ(event.event_type, EventType::UNKNOWN_EVENT);

        PASS();
    } catch (const std::exception& e) {
        FAIL(e.what());
    }
}

void test_validate() {
    TEST(validate) {
        EventParser parser;

        nlohmann::json valid = {{"event_type", "PASS"}};
        nlohmann::json no_type = {{"player_id", 101}};
        nlohmann::json bad_type = {{"event_type", 42}};

        if (!parser.validate(valid)) {
            FAIL("valid event rejected");
            return;
        }
        if (parser.validate(no_type)) {
            FAIL("event without event_type accepted");
            return;
        }
        if (parser.validate(bad_type)) {
            FAIL("event with non-string event_type accepted");
            return;
        }

        PASS();
    } catch (const std::exception& e) {
        FAIL(e.what());
    }
}

void test_position_flat_format() {
    TEST(position_flat_format) {
        EventParser parser;

        nlohmann::json j = {
            {"event_type", "DRIBBLE"},
            {"position_x", 42.5},
            {"position_y", 18.0}
        };

        GameEvent event = parser.parse(j);

        ASSERT_NEAR(event.position.x, 42.5, 0.01);
        ASSERT_NEAR(event.position.y, 18.0, 0.01);

        PASS();
    } catch (const std::exception& e) {
        FAIL(e.what());
    }
}

void test_position_distance() {
    TEST(position_distance) {
        Position a{0, 0};
        Position b{3, 4};

        ASSERT_NEAR(a.distance_to(b), 5.0, 0.01);

        Position c{10, 10};
        Position d{10, 10};
        ASSERT_NEAR(c.distance_to(d), 0.0, 0.01);

        PASS();
    } catch (const std::exception& e) {
        FAIL(e.what());
    }
}

void test_event_type_name_roundtrip() {
    TEST(event_type_name_roundtrip) {
        // Test that converting to string and back yields the same type
        std::vector<EventType> types = {
            EventType::PASS, EventType::DRIBBLE, EventType::SCREEN,
            EventType::SHOT, EventType::TURNOVER, EventType::REBOUND,
        };

        for (auto t : types) {
            const char* name = event_type_name(t);
            EventType roundtrip = event_type_from_string(name);
            if (roundtrip != t) {
                std::cout << "FAILED: roundtrip failed for " << name << "\n";
                tests_failed++;
                return;
            }
        }

        PASS();
    } catch (const std::exception& e) {
        FAIL(e.what());
    }
}

int main() {
    std::cout << "\n=== Event Parser Tests ===\n\n";

    test_parse_basic_event();
    test_parse_missing_fields();
    test_parse_all_event_types();
    test_parse_unknown_event_type();
    test_parse_string_json();
    test_parse_invalid_json_string();
    test_validate();
    test_position_flat_format();
    test_position_distance();
    test_event_type_name_roundtrip();

    std::cout << "\n=== Results: " << tests_passed << " passed, "
              << tests_failed << " failed ===\n\n";

    return tests_failed > 0 ? 1 : 0;
}
