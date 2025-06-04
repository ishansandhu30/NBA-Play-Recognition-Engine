# NBA Play Recognition Engine

A low-latency event processing system that ingests live NBA play-by-play and tracking-style data to identify higher-level offensive actions in real time.

## Architecture

```
                    +------------------+
                    |   Data Source    |
                    | (JSON / WebSocket)|
                    +--------+---------+
                             |
                    +--------v---------+
                    |   Data Feed      |  Ingestion thread
                    | (SimulatedFeed   |  Thread-safe EventQueue
                    |  or LiveFeed)    |
                    +--------+---------+
                             |
                    +--------v---------+
                    |  Event Parser    |  JSON -> GameEvent structs
                    +--------+---------+
                             |
                    +--------v---------+
                    | Possession       |  Tracks ball possession,
                    | Tracker          |  shot clock, team on offense
                    +--------+---------+
                             |
              +--------------+--------------+
              |                             |
    +---------v----------+     +------------v-----------+
    |  Play Detector     |     |   Rule Engine          |
    | (Pattern Matching) |     | (Heuristic Rules)      |
    +--------------------+     +------------------------+
              |                             |
              +--------------+--------------+
                             |
                    +--------v---------+
                    | Feature Extractor|  Numeric features for ML
                    +--------+---------+
                             |
                    +--------v---------+
                    | ML Classifier    |  scikit-learn (Python)
                    | (RandomForest /  |  Exported weights for
                    |  GradientBoosting)|  C++ inference
                    +------------------+
```

### Pipeline

1. **Ingestion** -- `SimulatedFeed` reads a JSON game file and pushes `GameEvent` objects into a thread-safe bounded queue. `LiveFeed` is a stub for real-time WebSocket/API integration.
2. **Parsing** -- `EventParser` converts raw JSON into strongly-typed `GameEvent` structs with timestamp, event type, player/team IDs, and court position.
3. **Possession Tracking** -- `PossessionTracker` monitors the event stream to detect possession changes (turnovers, steals, made shots, defensive rebounds) and maintains a sliding window of recent events.
4. **Play Detection** -- `PlayDetector` uses temporal pattern matching on event sequences to identify plays (e.g., SCREEN + DRIVE near screen location = pick-and-roll).
5. **Rule Engine** -- `RuleEngine` applies heuristic rules combining event counts, spatial data, and game context to classify possessions with confidence scores.
6. **Feature Extraction** -- `FeatureExtractor` computes numerical feature vectors (event counts, durations, speeds, spatial ratios) for ML classification.
7. **ML Classification** -- Python scripts train a RandomForest or GradientBoosting classifier on synthetic data and export model weights as JSON for potential C++ inference.

### Concurrency Model

- Dedicated ingestion thread reads the data source and pushes events into a bounded, lock-free queue
- Main thread consumes events and feeds them to the possession tracker
- A configurable thread pool (default 4 workers) processes possession analysis tasks concurrently
- Mutex-protected shared state in the possession tracker and play detector

### Detected Play Types

| Play Type | Detection Method |
|---|---|
| Pick-and-Roll | SCREEN + DRIVE/DRIBBLE near screen location within 4s |
| Isolation | 3+ dribble/drive events by same player, no screens or passes |
| Fast Break | Steal/rebound trigger + rapid advancement + shot within 6s |
| Post-Up | POST_ENTRY + dribble/shot action in the paint |
| Spot-Up | PASS + immediate SHOT beyond the three-point arc, no dribbles |
| Off-Screen | SCREEN + PASS + SHOT (screen is off-ball) |
| Transition | Possession change + shot within 6-10s (slower than fast break) |
| Handoff | HANDOFF + immediate DRIVE/DRIBBLE/SHOT |
| Cut | CUT + PASS/SHOT toward the basket |

## Tech Stack

- **C++17** -- Core engine, event processing, multithreading
- **Python 3** -- ML training pipeline, data generation
- **scikit-learn** -- RandomForest / GradientBoosting classifiers
- **nlohmann/json** -- JSON parsing (fetched via CMake FetchContent)
- **std::thread / std::mutex / std::condition_variable** -- Thread pool and synchronization

## Building

### Prerequisites

- CMake 3.14+
- C++17-compatible compiler (GCC 7+, Clang 5+, MSVC 2017+)
- Python 3.8+ (for ML pipeline)

### Build the C++ Engine

```bash
mkdir build && cd build
cmake ..
make -j$(nproc)
```

### Run the Engine

```bash
# From the build directory, with sample data:
./nba_engine ../data/sample_game.json

# With options:
./nba_engine ../data/sample_game.json --delay 50 --threads 4

# No color output (for piping):
./nba_engine ../data/sample_game.json --no-color
```

### Run Tests

```bash
cd build
ctest --output-on-failure
```

Or run individually:

```bash
./test_parser
./test_play_detector
```

## Python ML Pipeline

### Setup

```bash
pip install -r requirements.txt
```

### Generate Synthetic Training Data

```bash
# Generate both a sample game and training CSV:
python python/generate_data.py --output-dir data

# Generate only training data with custom size:
python python/generate_data.py --training --num-samples 5000 --output-dir data
```

### Train the Classifier

```bash
python python/train_classifier.py --data data/training_data.csv \
    --model-type random_forest --output data/play_classifier.joblib

# Or use gradient boosting:
python python/train_classifier.py --model-type gradient_boosting
```

### Export Model Weights for C++

```bash
python python/model_export.py --model data/play_classifier.joblib \
    --output data/model_weights.json --format simplified
```

## Project Structure

```
NBA-Play-Recognition-Engine/
├── CMakeLists.txt              # Build configuration
├── requirements.txt            # Python dependencies
├── src/
│   ├── main.cpp                # Entry point
│   ├── ingestion/
│   │   ├── data_feed.h/cpp     # Data source abstraction + thread-safe queue
│   │   └── event_parser.h/cpp  # JSON -> GameEvent parsing
│   ├── engine/
│   │   ├── event_types.h       # Enums, structs (GameEvent, Possession, etc.)
│   │   ├── thread_pool.h       # Lock-based thread pool
│   │   ├── possession_tracker.h/cpp  # Possession state machine
│   │   └── play_detector.h/cpp       # Temporal pattern matching
│   └── ai/
│       ├── rule_engine.h/cpp         # Rule-based classification
│       └── feature_extractor.h/cpp   # Feature vector computation
├── python/
│   ├── generate_data.py        # Synthetic data generator
│   ├── train_classifier.py     # scikit-learn training script
│   └── model_export.py         # Export model weights to JSON
├── data/
│   └── sample_game.json        # Sample play-by-play data
└── tests/
    ├── test_parser.cpp         # Event parser tests
    └── test_play_detector.cpp  # Play detection + rule engine tests
```

