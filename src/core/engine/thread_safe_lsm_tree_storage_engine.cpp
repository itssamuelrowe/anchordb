#include "engine/thread_safe_lsm_tree_storage_engine.h"

#include <mutex>

namespace anchordb {

ThreadSafeLSMTreeStorageEngine::ThreadSafeLSMTreeStorageEngine(LsmEngineConfig config,
                                                               std::shared_ptr<WalStrategy> wal)
    : engine(std::move(config), std::move(wal)) {}

bool ThreadSafeLSMTreeStorageEngine::write(const std::string& id, const std::string& value) {
    std::unique_lock lock(mutex);
    return engine.write(id, value);
}

std::optional<std::string> ThreadSafeLSMTreeStorageEngine::read(const std::string& id) const {
    std::shared_lock lock(mutex);
    return engine.read(id);
}

bool ThreadSafeLSMTreeStorageEngine::update(const std::string& id, const std::string& value) {
    std::unique_lock lock(mutex);
    return engine.update(id, value);
}

bool ThreadSafeLSMTreeStorageEngine::remove(const std::string& id) {
    std::unique_lock lock(mutex);
    return engine.remove(id);
}

void ThreadSafeLSMTreeStorageEngine::range(
    const std::string& startId, const std::string& endId,
    const std::function<void(const std::string&, const std::string&)>& visitor) const {
    std::shared_lock lock(mutex);
    engine.range(startId, endId, visitor);
}

void ThreadSafeLSMTreeStorageEngine::compact() {
    std::unique_lock lock(mutex);
    engine.compact();
}

}  // namespace anchordb
