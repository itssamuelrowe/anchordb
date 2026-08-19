cmake_minimum_required(VERSION 3.16)
project(anchordb LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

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

add_executable(anchordb_sample src/sample/main.cc)
target_link_libraries(anchordb_sample PRIVATE anchordbcore)

add_executable(anchordb src/cli/anchordb.cc)
target_link_libraries(anchordb PRIVATE anchordbcore)
