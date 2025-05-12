#include "ingestion/event_parser.h"
#include <iostream>

namespace nba {

GameEvent EventParser::parse(const nlohmann::json& j) const {
    GameEvent event;

    event.event_id    = get_or<uint64_t>(j, "event_id", 0);
    event.game_clock  = get_or<double>(j, "game_clock", 720.0);
    event.period      = get_or<int>(j, "period", 1);
    event.shot_clock  = get_or<double>(j, "shot_clock", 24.0);
    event.player_id   = get_or<int>(j, "player_id", 0);
    event.team_id     = get_or<int>(j, "team_id", 0);
    event.description = get_or<std::string>(j, "description", "");
    event.timestamp_ms = get_or<double>(j, "timestamp_ms", 0.0);

    // Parse event type from string
    std::string type_str = get_or<std::string>(j, "event_type", "UNKNOWN");
    event.event_type = event_type_from_string(type_str);

    // Parse position
    if (j.contains("position") && j["position"].is_object()) {
        event.position.x = get_or<double>(j["position"], "x", 0.0);
        event.position.y = get_or<double>(j["position"], "y", 0.0);
    } else {
        event.position.x = get_or<double>(j, "position_x", 0.0);
        event.position.y = get_or<double>(j, "position_y", 0.0);
    }

    event.ingestion_time = GameEvent::Clock::now();

    return event;
}

GameEvent EventParser::parse_string(const std::string& raw_json) const {
    try {
        nlohmann::json j = nlohmann::json::parse(raw_json);
        return parse(j);
    } catch (const nlohmann::json::parse_error& e) {
        std::cerr << "[EventParser] Failed to parse JSON: " << e.what() << "\n";
        GameEvent event;
        event.event_type = EventType::UNKNOWN_EVENT;
        return event;
    }
}

bool EventParser::validate(const nlohmann::json& j) const {
    // Minimum: must have event_type
    if (!j.contains("event_type")) return false;
    if (!j["event_type"].is_string()) return false;

    std::string type_str = j["event_type"].get<std::string>();
    if (event_type_from_string(type_str) == EventType::UNKNOWN_EVENT &&
        type_str != "UNKNOWN") {
        return false;
    }

    return true;
}

} // namespace nba
