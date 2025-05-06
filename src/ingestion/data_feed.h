#pragma once

#include <string>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <memory>
#include <optional>
#include <chrono>
#include <nlohmann/json.hpp>

#include "engine/event_types.h"

namespace nba {

/// Thread-safe bounded queue for buffering GameEvents between the
/// ingestion thread(s) and the processing pipeline.
class EventQueue {
public:
    explicit EventQueue(size_t max_size = 4096) : max_size_(max_size) {}

    /// Push an event; blocks if the queue is full.
    void push(GameEvent event) {
        std::unique_lock<std::mutex> lock(mutex_);
        not_full_.wait(lock, [this] { return queue_.size() < max_size_ || done_; });
        if (done_) return;
        queue_.push(std::move(event));
        lock.unlock();
        not_empty_.notify_one();
    }

    /// Try to pop an event with a timeout. Returns nullopt on timeout or done.
    std::optional<GameEvent> pop(std::chrono::milliseconds timeout = std::chrono::milliseconds(100)) {
        std::unique_lock<std::mutex> lock(mutex_);
        if (!not_empty_.wait_for(lock, timeout, [this] { return !queue_.empty() || done_; })) {
            return std::nullopt;
        }
        if (queue_.empty()) return std::nullopt;
        GameEvent event = std::move(queue_.front());
        queue_.pop();
        lock.unlock();
        not_full_.notify_one();
        return event;
    }

    /// Signal that no more events will be produced.
    void signal_done() {
        std::lock_guard<std::mutex> lock(mutex_);
        done_ = true;
        not_empty_.notify_all();
        not_full_.notify_all();
    }

    bool is_done() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return done_ && queue_.empty();
    }

    size_t size() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return queue_.size();
    }

private:
    std::queue<GameEvent>    queue_;
    mutable std::mutex       mutex_;
    std::condition_variable  not_empty_;
    std::condition_variable  not_full_;
    size_t                   max_size_;
    bool                     done_ = false;
};

/// Abstract interface for data feeds.
class DataFeed {
public:
    virtual ~DataFeed() = default;

    /// Start producing events into the shared queue.
    virtual void start(std::shared_ptr<EventQueue> queue) = 0;

    /// Signal the feed to stop.
    virtual void stop() = 0;

    /// Returns true if the feed has finished producing all events.
    virtual bool finished() const = 0;
};

/// Reads a JSON file of play-by-play events and pushes them into the queue
/// at a configurable rate to simulate a live feed.
class SimulatedFeed : public DataFeed {
public:
    /// @param json_path  Path to the sample game JSON file.
    /// @param delay_ms   Delay between events in milliseconds (0 = no delay).
    explicit SimulatedFeed(const std::string& json_path, int delay_ms = 50);

    void start(std::shared_ptr<EventQueue> queue) override;
    void stop() override;
    bool finished() const override;

private:
    std::string              json_path_;
    int                      delay_ms_;
    std::atomic<bool>        running_{false};
    std::atomic<bool>        finished_{false};
};

/// Stub for a real-time live data feed (e.g., from a WebSocket or API).
/// Demonstrates the interface; actual network code is not implemented.
class LiveFeed : public DataFeed {
public:
    explicit LiveFeed(const std::string& endpoint, const std::string& api_key = "");

    void start(std::shared_ptr<EventQueue> queue) override;
    void stop() override;
    bool finished() const override;

private:
    std::string        endpoint_;
    std::string        api_key_;
    std::atomic<bool>  running_{false};
};

} // namespace nba
