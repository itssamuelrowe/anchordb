cmake_minimum_required(VERSION 3.16)
project(anchordb LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---------------------------------------------------------------------------
# Dependencies
# ---------------------------------------------------------------------------

include(FetchContent)

FetchContent_Declare(
    nlohmann_json
    URL      https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d
)
FetchContent_MakeAvailable(nlohmann_json)

FetchContent_Declare(
    cpp_httplib
    URL      https://github.com/yhirose/cpp-httplib/archive/refs/tags/v0.18.5.tar.gz
    URL_HASH SHA256=731190e97acd63edce57cc3dacd496f57e7743bfc7933da7137cb3e93ec6c9a0
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
set(HTTPLIB_USE_OPENSSL_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
set(HTTPLIB_REQUIRE_OPENSSL           OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(cpp_httplib)

# ---------------------------------------------------------------------------
# anchordbcore — LSM-tree storage engine
# ---------------------------------------------------------------------------

add_library(anchordbcore
    src/core/log_writer/log_writer.cpp
    src/core/memtable/memtable.cpp
    src/core/bloom_filter/bloom_filter.cpp
    src/core/memtable/strategies/skip_list_memtable.strategy.cpp
    src/core/memtable/strategies/red_black_tree_memtable.strategy.cpp
    src/core/memtable/strategies/trie_memtable.strategy.cpp
    src/core/sst/sst_segment.cpp
    src/core/sst/segment_navigator.cpp
    src/core/sst/sst_merger.cpp
    src/core/wal/strategies/file_wal_strategy.strategy.cpp
    src/core/engine/lsm_tree_storage_engine.cpp
    src/core/engine/thread_safe_lsm_tree_storage_engine.cpp
)

target_include_directories(anchordbcore PUBLIC include/core)

# ---------------------------------------------------------------------------
# documentstore — MongoDB-compatible query layer
# ---------------------------------------------------------------------------

add_library(documentstore
    source/document_store/document_store.cpp
)

target_include_directories(documentstore PUBLIC include PRIVATE source/document_store)
target_link_libraries(documentstore PUBLIC anchordbcore nlohmann_json::nlohmann_json)

# ---------------------------------------------------------------------------
# Executables
# ---------------------------------------------------------------------------

add_executable(anchordb_sample src/sample/main.cc)
target_link_libraries(anchordb_sample PRIVATE anchordbcore)

add_executable(anchordb src/cli/anchordb.cc)
target_link_libraries(anchordb PRIVATE anchordbcore)

# ---------------------------------------------------------------------------
# Examples
# ---------------------------------------------------------------------------

add_executable(document_store_example source/examples/document_store_example.cc)
target_link_libraries(document_store_example PRIVATE documentstore)

add_executable(anchordb_server source/server/server.cc)
target_link_libraries(anchordb_server PRIVATE documentstore httplib::httplib)
