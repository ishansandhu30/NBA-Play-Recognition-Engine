cmake_minimum_required(VERSION 3.14)
project(NBAPlayRecognitionEngine VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ── nlohmann/json ────────────────────────────────────────────────────────────
include(FetchContent)
FetchContent_Declare(
    json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG        v3.11.3
)
FetchContent_MakeAvailable(json)

# ── Source files ─────────────────────────────────────────────────────────────
set(ENGINE_SOURCES
    src/ingestion/data_feed.cpp
    src/ingestion/event_parser.cpp
    src/engine/possession_tracker.cpp
    src/engine/play_detector.cpp
    src/ai/rule_engine.cpp
    src/ai/feature_extractor.cpp
)

# ── Main executable ──────────────────────────────────────────────────────────
add_executable(nba_engine src/main.cpp ${ENGINE_SOURCES})
target_include_directories(nba_engine PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(nba_engine PRIVATE nlohmann_json::nlohmann_json)

find_package(Threads REQUIRED)
target_link_libraries(nba_engine PRIVATE Threads::Threads)

# ── Tests ────────────────────────────────────────────────────────────────────
enable_testing()

add_executable(test_parser tests/test_parser.cpp
    src/ingestion/event_parser.cpp
    src/ingestion/data_feed.cpp
)
target_include_directories(test_parser PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_parser PRIVATE nlohmann_json::nlohmann_json Threads::Threads)

add_executable(test_play_detector tests/test_play_detector.cpp
    ${ENGINE_SOURCES}
)
target_include_directories(test_play_detector PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_play_detector PRIVATE nlohmann_json::nlohmann_json Threads::Threads)

add_test(NAME ParserTest COMMAND test_parser)
add_test(NAME PlayDetectorTest COMMAND test_play_detector)
