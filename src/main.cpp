#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <atomic>
#include <chrono>
#include <iomanip>

#include "ingestion/data_feed.h"
#include "ingestion/event_parser.h"
#include "engine/event_types.h"
#include "engine/thread_pool.h"
#include "engine/possession_tracker.h"
#include "engine/play_detector.h"
#include "ai/rule_engine.h"
#include "ai/feature_extractor.h"

using namespace nba;

// ── ANSI colors for terminal output ─────────────────────────────────────────

static const char* RESET  = "\033[0m";
static const char* BOLD   = "\033[1m";
static const char* GREEN  = "\033[32m";
static const char* YELLOW = "\033[33m";
static const char* CYAN   = "\033[36m";
static const char* WHITE  = "\033[37m";

static void print_banner() {
    std::cout << BOLD << CYAN
              << "============================================================\n"
              << "   NBA Play Recognition Engine v1.0\n"
              << "   Real-time offensive play detection from play-by-play data\n"
              << "============================================================\n"
              << RESET << "\n";
}

static void print_detected_play(const DetectedPlay& play) {
    std::cout << GREEN << "[PLAY DETECTED] " << RESET
              << BOLD << play_type_name(play.play_type) << RESET
              << "  confidence=" << YELLOW
              << std::fixed << std::setprecision(2) << play.confidence << RESET
              << "  period=" << play.period
              << "  clock=" << std::fixed << std::setprecision(1)
              << play.start_clock << "-" << play.end_clock
              << "  team=" << play.team_id;
    if (play.primary_player != 0) {
        std::cout << "  player=" << play.primary_player;
    }
    if (play.secondary_player != 0) {
        std::cout << "  screener/partner=" << play.secondary_player;
    }
    std::cout << "\n";
    if (!play.description.empty()) {
        std::cout << "         " << WHITE << play.description << RESET << "\n";
    }
}

static void print_usage(const char* program) {
    std::cerr << "Usage: " << program << " <game_data.json> [--delay <ms>] [--threads <n>]\n"
              << "\n"
              << "Options:\n"
              << "  --delay <ms>      Delay between events in ms (default: 30)\n"
              << "  --threads <n>     Number of worker threads (default: 4)\n"
              << "  --no-color        Disable colored output\n";
}

int main(int argc, char* argv[]) {
    // ── Parse arguments ─────────────────────────────────────────────────
    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }

    std::string json_path = argv[1];
    int delay_ms = 30;
    int num_threads = 4;

    for (int i = 2; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--delay" && i + 1 < argc) {
            delay_ms = std::stoi(argv[++i]);
        } else if (arg == "--threads" && i + 1 < argc) {
            num_threads = std::stoi(argv[++i]);
        } else if (arg == "--no-color") {
            RESET = BOLD = GREEN = YELLOW = CYAN = WHITE = "";
        } else {
            print_usage(argv[0]);
            return 1;
        }
    }

    print_banner();

    // ── Initialize components ───────────────────────────────────────────

    auto event_queue = std::make_shared<EventQueue>(2048);
    auto feed = std::make_unique<SimulatedFeed>(json_path, delay_ms);

    PossessionTracker tracker;
    PlayDetector detector;
    RuleEngine rule_engine;
    FeatureExtractor feature_extractor;

    ThreadPool pool(num_threads);
    std::atomic<int> events_processed{0};
    std::atomic<int> plays_detected{0};
    auto start_time = std::chrono::steady_clock::now();

    std::cout << "[ENGINE] Threads: " << num_threads
              << "  Event delay: " << delay_ms << " ms"
              << "  Data: " << json_path << "\n\n";

    // ── Set up play detection callback ──────────────────────────────────

    detector.on_play_detected([&](const DetectedPlay& play) {
        plays_detected++;
        print_detected_play(play);
    });

    // ── Set up possession completion callback ───────────────────────────

    tracker.on_possession_complete([&](const Possession& possession) {
        // Submit possession analysis as a task to the thread pool
        pool.enqueue([&, possession]() {
            // Run pattern-based detection
            auto pattern_plays = detector.analyze_possession(possession);

            // Run rule-based classification
            auto rule_plays = rule_engine.classify(possession);

            // Extract features (for potential ML inference)
            auto features = feature_extractor.extract(possession);

            // Log rule-based results that differ from pattern results
            for (const auto& rp : rule_plays) {
                bool already_found = false;
                for (const auto& pp : pattern_plays) {
                    if (pp.play_type == rp.play_type) {
                        already_found = true;
                        break;
                    }
                }
                if (!already_found && rp.confidence > 0.5) {
                    std::cout << CYAN << "[RULE ENGINE] " << RESET
                              << play_type_name(rp.play_type)
                              << "  confidence=" << YELLOW
                              << std::fixed << std::setprecision(2)
                              << rp.confidence << RESET
                              << "  (rule-based only)\n";
                    plays_detected++;
                }
            }
        });
    });

    // ── Start ingestion on a dedicated thread ───────────────────────────

    std::cout << "[ENGINE] Starting data ingestion...\n\n";

    std::thread ingestion_thread([&]() {
        feed->start(event_queue);
    });

    // ── Main event processing loop ──────────────────────────────────────

    while (true) {
        auto event = event_queue->pop(std::chrono::milliseconds(200));
        if (!event.has_value()) {
            if (event_queue->is_done()) break;
            continue;
        }

        events_processed++;

        // Log event ingestion (compact format)
        std::cout << "  [" << std::setw(4) << events_processed.load() << "] "
                  << "P" << event->period
                  << " " << std::fixed << std::setprecision(1)
                  << std::setw(6) << event->game_clock << "s  "
                  << std::setw(12) << std::left
                  << event_type_name(event->event_type) << std::right
                  << "  team=" << event->team_id
                  << "  player=" << event->player_id
                  << "  (" << std::setprecision(1)
                  << event->position.x << ", " << event->position.y << ")\n";

        // Feed event to possession tracker (triggers analysis on possession change)
        tracker.process_event(*event);

        // Also run real-time detection on recent events
        auto recent = tracker.recent_events(10);
        if (recent.size() >= 3) {
            pool.enqueue([&, recent]() {
                detector.analyze_events(recent, tracker.offensive_team());
            });
        }
    }

    // ── Wait for all analysis tasks to complete ─────────────────────────

    pool.shutdown();
    ingestion_thread.join();

    // ── Final statistics ────────────────────────────────────────────────

    auto elapsed = std::chrono::steady_clock::now() - start_time;
    double elapsed_sec = std::chrono::duration<double>(elapsed).count();

    std::cout << "\n" << BOLD << CYAN
              << "============================================================\n"
              << "   Processing Complete\n"
              << "============================================================\n"
              << RESET
              << "  Events processed:  " << events_processed.load() << "\n"
              << "  Possessions:       " << tracker.total_possessions() << "\n"
              << "  Plays detected:    " << plays_detected.load() << "\n"
              << "  Wall-clock time:   " << std::fixed << std::setprecision(2)
              << elapsed_sec << " s\n"
              << "  Throughput:        " << std::fixed << std::setprecision(0)
              << (events_processed.load() / elapsed_sec) << " events/s\n\n";

    return 0;
}
