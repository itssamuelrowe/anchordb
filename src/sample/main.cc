#include "bloom_filter/bloom_filter.h"
#include "engine/lsm_tree_storage_engine.h"
#include "engine/thread_safe_lsm_tree_storage_engine.h"
#include "log_writer/strategies/file_log_writer.strategy.h"
#include "memtable/strategies/skip_list_memtable.strategy.h"
#include "wal/strategies/file_wal.strategy.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

// ---------------------------------------------------------------------------
// Configuration
// ---------------------------------------------------------------------------

// Small database: 500 entries, ~50 bytes per record = ~25 KiB total.
// Segment size of 4 KiB forces ~6 flushes, producing multiple SST files
// and exercising the navigator, compaction, and bloom/prefix filters.
static constexpr std::size_t SMALL_ENTRY_COUNT   = 500;
static constexpr std::size_t SMALL_SEGMENT_BYTES = 4 * 1024;

// Large database: 100 000 entries, ~100 bytes per record = ~10 MiB total.
// Segment size of 64 KiB forces ~160 flushes, stressing compaction and
// multi-level reads across many SST files.
static constexpr std::size_t LARGE_ENTRY_COUNT   = 100'000;
static constexpr std::size_t LARGE_SEGMENT_BYTES = 64 * 1024;

struct SampleConfig {
    std::string dataDir    = ".";
    std::string walFile    = "wal.log";
    std::string walTsFile  = "wal_ts.log";
    bool        runSmall   = true;
    bool        runLarge   = false;
    bool        runThreads = true;
};

static void printUsage(const char* programName) {
    std::cerr << "Usage: " << programName << " [options]\n"
              << "\n"
              << "Options:\n"
              << "  --data-dir <path>   Directory for SST segment files (default: .)\n"
              << "  --wal <file>        WAL file for the single-threaded demo (default: wal.log)\n"
              << "  --wal-ts <file>     WAL file for the thread-safe demo (default: wal_ts.log)\n"
              << "  --small             Run the small database demo (500 entries, 4 KiB segments)\n"
              << "  --large             Run the large database demo (100 000 entries, 64 KiB segments)\n"
              << "  --no-threads        Skip the concurrent engine demo\n"
              << "  --help              Show this help message\n"
              << "\n"
              << "By default only --small is run. Pass --large to run the large demo instead\n"
              << "(or both flags to run both).\n";
}

static SampleConfig parseArgs(int argc, char* argv[]) {
    SampleConfig config;

    for (int index = 1; index < argc; ++index) {
        const std::string flag = argv[index];

        if (flag == "--help") {
            printUsage(argv[0]);
            std::exit(EXIT_SUCCESS);
        } else if (flag == "--data-dir" && index + 1 < argc) {
            config.dataDir = argv[++index];
        } else if (flag == "--wal" && index + 1 < argc) {
            config.walFile = argv[++index];
        } else if (flag == "--wal-ts" && index + 1 < argc) {
            config.walTsFile = argv[++index];
        } else if (flag == "--small") {
            config.runSmall = true;
        } else if (flag == "--large") {
            config.runLarge = true;
        } else if (flag == "--no-threads") {
            config.runThreads = false;
        } else {
            std::cerr << "Unknown option: " << flag << "\n";
            printUsage(argv[0]);
            std::exit(EXIT_FAILURE);
        }
    }

    return config;
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static anchordb::LsmEngineConfig makeEngineConfig(const std::string& dataDir,
                                                   std::size_t segmentBytes) {
    anchordb::LsmEngineConfig config;
    config.segmentSizeBytes = segmentBytes;
    config.dataDir          = dataDir;
    config.memtableFactory  = [] { return std::make_unique<anchordb::SkipListMemtableStrategy>(); };
    config.bloomFactory     = [] { return std::make_shared<anchordb::BloomFilter>(1000, 0.01); };
    return config;
}

static std::shared_ptr<anchordb::FileWalStrategy> makeWal(const std::string& walPath) {
    auto logStrategy = std::make_shared<anchordb::FileLogWriterStrategy>(walPath);
    return std::make_shared<anchordb::FileWalStrategy>(logStrategy, walPath);
}

static std::string paddedNumber(int value, int width) {
    std::string result = std::to_string(value);
    while (static_cast<int>(result.size()) < width)
        result = "0" + result;
    return result;
}

// ---------------------------------------------------------------------------
// Small database demo
// ---------------------------------------------------------------------------

static void runSmallDemo(const SampleConfig& config) {
    std::puts("\n=== small database (500 entries, 4 KiB segments) ===");

    const std::string walPath = config.dataDir + "/" + config.walFile;

    anchordb::LSMTreeStorageEngine engine(
        makeEngineConfig(config.dataDir, SMALL_SEGMENT_BYTES), makeWal(walPath));

    // Insert 500 entries across three namespaces to exercise the prefix filter.
    for (int index = 0; index < 200; ++index)
        engine.write("user:" + paddedNumber(index, 5), "name_" + std::to_string(index));

    for (int index = 0; index < 200; ++index)
        engine.write("order:" + paddedNumber(index, 5), "item_" + std::to_string(index));

    for (int index = 0; index < 100; ++index)
        engine.write("product:" + paddedNumber(index, 5), "sku_" + std::to_string(index));

    std::puts("\n--- point reads ---");
    for (const char* key : {"user:00042", "order:00100", "product:00050", "user:99999"}) {
        auto value = engine.read(key);
        std::printf("  read(%s) = %s\n", key, value ? value->c_str() : "(not found)");
    }

    std::puts("\n--- update and delete ---");
    engine.update("user:00001", "updated_name");
    std::printf("  user:00001 = %s\n", engine.read("user:00001")->c_str());
    engine.remove("order:00050");
    std::printf("  order:00050 after delete = %s\n",
                engine.read("order:00050") ? "found" : "(not found)");

    std::puts("\n--- range [user:00010, user:00015] ---");
    engine.range("user:00010", "user:00015",
                 [](const std::string& key, const std::string& value) {
                     std::printf("  %s -> %s\n", key.c_str(), value.c_str());
                 });

    std::puts("\n--- compaction ---");
    engine.compact();
    std::printf("  user:00042 after compact = %s\n", engine.read("user:00042")->c_str());

    std::puts("\n--- recovery ---");
    anchordb::LSMTreeStorageEngine recovered(
        makeEngineConfig(config.dataDir, SMALL_SEGMENT_BYTES), makeWal(walPath));
    std::printf("  user:00042 (recovered) = %s\n",
                recovered.read("user:00042") ? recovered.read("user:00042")->c_str()
                                             : "(not found)");
}

// ---------------------------------------------------------------------------
// Large database demo
// ---------------------------------------------------------------------------

static void runLargeDemo(const SampleConfig& config) {
    std::puts("\n=== large database (100 000 entries, 64 KiB segments) ===");

    const std::string walPath = config.dataDir + "/" + config.walFile;

    anchordb::LSMTreeStorageEngine engine(
        makeEngineConfig(config.dataDir, LARGE_SEGMENT_BYTES), makeWal(walPath));

    const auto startTime = std::chrono::steady_clock::now();

    for (int index = 0; index < static_cast<int>(LARGE_ENTRY_COUNT); ++index) {
        const std::string key   = "record:" + paddedNumber(index, 8);
        const std::string value = "payload_" + std::to_string(index) +
                                  "_data_" + std::string(60, 'x');
        engine.write(key, value);
    }

    const auto writeTime = std::chrono::steady_clock::now();
    const auto writeMs   = std::chrono::duration_cast<std::chrono::milliseconds>(
        writeTime - startTime).count();
    std::printf("  wrote %zu entries in %ld ms\n", LARGE_ENTRY_COUNT, writeMs);

    std::puts("\n--- point reads (first, middle, last, absent) ---");
    for (const char* key : {"record:00000000", "record:00050000",
                             "record:00099999", "record:99999999"}) {
        auto value = engine.read(key);
        std::printf("  read(%s) = %s\n", key,
                    value ? value->c_str() : "(not found)");
    }

    std::puts("\n--- range [record:00010000, record:00010005] ---");
    engine.range("record:00010000", "record:00010005",
                 [](const std::string& key, const std::string& value) {
                     std::printf("  %s -> %.20s...\n", key.c_str(), value.c_str());
                 });

    std::puts("\n--- compaction ---");
    const auto compactStart = std::chrono::steady_clock::now();
    engine.compact();
    const auto compactMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - compactStart).count();
    std::printf("  compaction completed in %ld ms\n", compactMs);
    std::printf("  record:00050000 after compact = %s\n",
                engine.read("record:00050000") ? "found" : "(not found)");
}

// ---------------------------------------------------------------------------
// Concurrent engine demo
// ---------------------------------------------------------------------------

static void runThreadDemo(const SampleConfig& config) {
    std::puts("\n=== thread-safe engine (4 writers, 2 readers) ===");

    const std::string walPath = config.dataDir + "/" + config.walTsFile;

    anchordb::ThreadSafeLSMTreeStorageEngine engine(
        makeEngineConfig(config.dataDir, SMALL_SEGMENT_BYTES * 2), makeWal(walPath));

    std::vector<std::thread> threads;

    for (int writer = 0; writer < 4; ++writer) {
        threads.emplace_back([&engine, writer] {
            for (int entry = 0; entry < 50; ++entry) {
                const std::string key = "thread:" + std::to_string(writer) +
                                        ":" + paddedNumber(entry, 3);
                engine.write(key, "value_" + std::to_string(entry));
            }
        });
    }

    for (int reader = 0; reader < 2; ++reader) {
        threads.emplace_back([&engine, reader] {
            for (int entry = 0; entry < 50; ++entry) {
                engine.read("thread:" + std::to_string(reader) + ":" + paddedNumber(entry, 3));
            }
        });
    }

    for (auto& thread : threads) thread.join();

    std::puts("  concurrent writes and reads completed");

    for (int writer = 0; writer < 4; ++writer) {
        auto value = engine.read("thread:" + std::to_string(writer) + ":025");
        std::printf("  thread:%d:025 = %s\n", writer,
                    value ? value->c_str() : "(not found)");
    }
}

// ---------------------------------------------------------------------------
// Entry point
// ---------------------------------------------------------------------------

int main(int argc, char* argv[]) {
    const SampleConfig config = parseArgs(argc, argv);

    if (config.runSmall)   runSmallDemo(config);
    if (config.runLarge)   runLargeDemo(config);
    if (config.runThreads) runThreadDemo(config);

    return EXIT_SUCCESS;
}
