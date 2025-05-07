#include "ingestion/data_feed.h"
#include "ingestion/event_parser.h"

#include <fstream>
#include <iostream>
#include <thread>
#include <chrono>

namespace nba {

// ═══════════════════════════════════════════════════════════════════════════
// SimulatedFeed
// ═══════════════════════════════════════════════════════════════════════════

SimulatedFeed::SimulatedFeed(const std::string& json_path, int delay_ms)
    : json_path_(json_path), delay_ms_(delay_ms) {}

void SimulatedFeed::start(std::shared_ptr<EventQueue> queue) {
    running_ = true;
    finished_ = false;

    // Load JSON file
    std::ifstream file(json_path_);
    if (!file.is_open()) {
        std::cerr << "[SimulatedFeed] ERROR: Cannot open " << json_path_ << "\n";
        finished_ = true;
        queue->signal_done();
        return;
    }

    nlohmann::json root;
    try {
        file >> root;
    } catch (const nlohmann::json::parse_error& e) {
        std::cerr << "[SimulatedFeed] JSON parse error: " << e.what() << "\n";
        finished_ = true;
        queue->signal_done();
        return;
    }

    // Extract events array
    nlohmann::json events_json;
    if (root.contains("events") && root["events"].is_array()) {
        events_json = root["events"];
    } else if (root.is_array()) {
        events_json = root;
    } else {
        std::cerr << "[SimulatedFeed] Expected 'events' array in JSON\n";
        finished_ = true;
        queue->signal_done();
        return;
    }

    EventParser parser;
    int count = 0;

    for (const auto& event_json : events_json) {
        if (!running_) break;

        auto event = parser.parse(event_json);
        event.ingestion_time = GameEvent::Clock::now();
        queue->push(std::move(event));
        ++count;

        if (delay_ms_ > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(delay_ms_));
        }
    }

    std::cout << "[SimulatedFeed] Finished ingesting " << count << " events.\n";
    finished_ = true;
    queue->signal_done();
}

void SimulatedFeed::stop() {
    running_ = false;
}

bool SimulatedFeed::finished() const {
    return finished_.load();
}

// ═══════════════════════════════════════════════════════════════════════════
// LiveFeed (stub)
// ═══════════════════════════════════════════════════════════════════════════

LiveFeed::LiveFeed(const std::string& endpoint, const std::string& api_key)
    : endpoint_(endpoint), api_key_(api_key) {}

void LiveFeed::start(std::shared_ptr<EventQueue> queue) {
    running_ = true;
    std::cout << "[LiveFeed] Connecting to " << endpoint_ << " ...\n";
    std::cout << "[LiveFeed] NOTE: Live feed is a stub. "
              << "Implement WebSocket/API integration here.\n";

    // In a real implementation this would:
    // 1. Open a WebSocket connection to the endpoint
    // 2. Authenticate using the API key
    // 3. Parse incoming messages into GameEvent objects
    // 4. Push events into the queue
    // 5. Handle reconnection logic and heartbeats

    queue->signal_done();
}

void LiveFeed::stop() {
    running_ = false;
}

bool LiveFeed::finished() const {
    return !running_.load();
}

} // namespace nba
