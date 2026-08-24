#pragma once

#include "bytes.h"
#include "engine/lsm_tree_storage_engine.h"

#include <functional>
#include <memory>
#include <optional>
#include <shared_mutex>

/**
 * A thread-safe wrapper around `LSMTreeStorageEngine`.
 *
 * Thread safety: all public methods are safe to call concurrently from
 * multiple threads. Concurrent reads are served in parallel using a shared
 * lock. Any mutation (write, update, remove) takes an exclusive lock for its
 * full duration, including the memtable flush that may be triggered at the
 * end of the call.
 */

namespace anchordb {

class ThreadSafeLSMTreeStorageEngine : public StorageEngine {
public:
    ThreadSafeLSMTreeStorageEngine(LsmEngineConfig config, std::shared_ptr<WalStrategy> wal);

    bool write(Bytes id, Bytes value) override;
    std::optional<ByteVector> read(Bytes id) const override;
    bool update(Bytes id, Bytes value) override;
    bool remove(Bytes id) override;
    void range(Bytes startId, Bytes endId,
               const std::function<void(Bytes, Bytes)>& visitor) const override;

    void compact();

private:
    LSMTreeStorageEngine engine;
    mutable std::shared_mutex mutex;
};

}  // namespace anchordb
