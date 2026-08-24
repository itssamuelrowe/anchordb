#include "engine/thread_safe_lsm_tree_storage_engine.h"

#include <mutex>

namespace anchordb {

ThreadSafeLSMTreeStorageEngine::ThreadSafeLSMTreeStorageEngine(LsmEngineConfig config,
                                                               std::shared_ptr<WalStrategy> wal)
    : engine(std::move(config), std::move(wal)) {}

bool ThreadSafeLSMTreeStorageEngine::write(Bytes id, Bytes value) {
    std::unique_lock lock(mutex);
    return engine.write(id, value);
}

std::optional<ByteVector> ThreadSafeLSMTreeStorageEngine::read(Bytes id) const {
    std::shared_lock lock(mutex);
    return engine.read(id);
}

bool ThreadSafeLSMTreeStorageEngine::update(Bytes id, Bytes value) {
    std::unique_lock lock(mutex);
    return engine.update(id, value);
}

bool ThreadSafeLSMTreeStorageEngine::remove(Bytes id) {
    std::unique_lock lock(mutex);
    return engine.remove(id);
}

void ThreadSafeLSMTreeStorageEngine::range(
    Bytes startId, Bytes endId,
    const std::function<void(Bytes, Bytes)>& visitor) const {
    std::shared_lock lock(mutex);
    engine.range(startId, endId, visitor);
}

void ThreadSafeLSMTreeStorageEngine::compact() {
    std::unique_lock lock(mutex);
    engine.compact();
}

}  // namespace anchordb
