#pragma once

#include <string>
#include <nlohmann/json.hpp>
#include "engine/event_types.h"

namespace nba {

/// Parses raw JSON objects from the data feed into structured GameEvent objects.
/// Handles missing fields gracefully with sensible defaults.
class EventParser {
public:
    EventParser() = default;

    /// Parse a single JSON object into a GameEvent.
    GameEvent parse(const nlohmann::json& j) const;

    /// Parse a raw JSON string into a GameEvent.
    GameEvent parse_string(const std::string& raw_json) const;

    /// Validate that a JSON object has the minimum required fields.
    bool validate(const nlohmann::json& j) const;

private:
    /// Safely extract a field or return a default.
    template <typename T>
    static T get_or(const nlohmann::json& j, const std::string& key, const T& default_val) {
        if (j.contains(key) && !j[key].is_null()) {
            return j[key].get<T>();
        }
        return default_val;
    }
};

} // namespace nba
