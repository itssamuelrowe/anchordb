#pragma once

#include "engine/lsm_tree_storage_engine.h"

#include <functional>
#include <memory>
#include <optional>
#include <shared_mutex>
#include <string>

/**
 * A thread-safe wrapper around `LSMTreeStorageEngine`.
 *
 * Thread safety: all public methods are safe to call concurrently from
 * multiple threads. Concurrent reads are served in parallel using a shared
 * lock. Any mutation (write, update, remove) takes an exclusive lock for its
 * full duration, including the memtable flush that may be triggered at the
 * end of the call.
 *
 * The flush itself swaps the active memtable under the exclusive lock, so the
 * read-only snapshot is never visible to readers and is freed as soon as the
 * flush completes. No thread can hold a stale reference to it.
 *
 * `compact()` also takes an exclusive lock because it replaces the segment
 * list and rebuilds the navigator.
 */

namespace anchordb {

class ThreadSafeLSMTreeStorageEngine : public StorageEngine {
public:
    ThreadSafeLSMTreeStorageEngine(LsmEngineConfig config, std::shared_ptr<WalStrategy> wal);

    // Thread-safe: acquires an exclusive lock.
    bool write(const std::string& id, const std::string& value) override;

    // Thread-safe: acquires a shared lock; concurrent reads do not block each other.
    std::optional<std::string> read(const std::string& id) const override;

    // Thread-safe: acquires an exclusive lock.
    bool update(const std::string& id, const std::string& value) override;

    // Thread-safe: acquires an exclusive lock.
    bool remove(const std::string& id) override;

    // Thread-safe: acquires a shared lock.
    void range(
        const std::string& startId, const std::string& endId,
        const std::function<void(const std::string&, const std::string&)>& visitor) const override;

    // Thread-safe: acquires an exclusive lock.
    void compact();

private:
    LSMTreeStorageEngine engine;
    mutable std::shared_mutex mutex;
};

}  // namespace anchordb
