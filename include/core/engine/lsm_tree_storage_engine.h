#pragma once

#include "bloom_filter/bloom_filter.strategy.h"
#include "engine/storage_engine.strategy.h"
#include "memtable/memtable.h"
#include "sst/segment_navigator.h"
#include "sst/sst_segment.h"
#include "wal/wal.strategy.h"

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

/**
 * A single-threaded LSM-tree (Log-Structured Merge-tree) storage engine.
 *
 * Writes go first to the WAL for crash recovery, then to an in-memory
 * memtable. When the memtable reaches `segmentSizeBytes` it is atomically
 * swapped out: the full memtable becomes a read-only snapshot, a fresh active
 * memtable is installed immediately so writes can continue, and the snapshot
 * is flushed to an SST segment. Once the flush completes the snapshot is
 * released. No other code holds a reference to it, so it is freed immediately.
 *
 * On construction the engine replays the WAL to recover any data that was in
 * the memtable at the time of the last crash.
 *
 * For concurrent access use `ThreadSafeLSMTreeStorageEngine`, which wraps
 * this class with a `shared_mutex`.
 */

namespace anchordb {

struct LsmEngineConfig {
    /** Maximum memtable size in bytes before a flush is triggered. */
    std::size_t segmentSizeBytes = 64 * 1024 * 1024;  // 64 MiB default

    /** Directory where SST segment files are written. */
    std::string dataDir = ".";

    /**
     * Factory that produces a fresh `MemtableStrategy` instance. Called once
     * during construction (or recovery) and again after every flush to
     * initialise the new active memtable.
     */
    std::function<std::unique_ptr<MemtableStrategy>()> memtableFactory;

    /** Factory that produces a fresh bloom filter for each new SST segment. */
    std::function<std::shared_ptr<BloomFilterStrategy>()> bloomFactory;
};

class LSMTreeStorageEngine : public StorageEngine {
public:
    /**
     * Constructs the engine, replays the WAL to recover any unflushed data,
     * and installs the active memtable.
     *
     * @param config  Engine configuration.
     * @param wal     Write-ahead log; receives every mutation before it
     *                touches the memtable.
     */
    LSMTreeStorageEngine(LsmEngineConfig config, std::shared_ptr<WalStrategy> wal);

    bool write(const std::string& id, const std::string& value) override;
    std::optional<std::string> read(const std::string& id) const override;
    bool update(const std::string& id, const std::string& value) override;
    bool remove(const std::string& id) override;
    void range(
        const std::string& startId, const std::string& endId,
        const std::function<void(const std::string&, const std::string&)>& visitor) const override;

    /**
     * Merges all existing SST segments into a single compacted segment.
     * This is a blocking operation; call it during a maintenance window or
     * from a background thread.
     */
    void compact();

protected:
    /**
     * Swaps the active memtable for a fresh one, flushes the old (now
     * read-only) snapshot to an SST segment, then releases the snapshot.
     * No caller can hold a reference to the old memtable after this returns.
     */
    void flushMemtable();

    void rebuildNavigator();
    std::string nextSegmentPath();

    LsmEngineConfig config;
    std::shared_ptr<WalStrategy> wal;
    std::unique_ptr<Memtable> memtable;
    std::vector<std::shared_ptr<SstSegment>> segments;
    std::unique_ptr<SegmentNavigator> navigator;
    std::size_t nextSequenceNumber{0};
};

}  // namespace anchordb
