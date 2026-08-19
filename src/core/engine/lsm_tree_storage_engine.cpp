#include "engine/lsm_tree_storage_engine.h"

#include "sst/sst_merger.h"

#include <map>
#include <stdexcept>

namespace anchordb {

LSMTreeStorageEngine::LSMTreeStorageEngine(LsmEngineConfig config, std::shared_ptr<WalStrategy> wal)
    : config(std::move(config)), wal(std::move(wal)) {
    if (!this->config.memtableFactory) {
        throw std::invalid_argument("LsmEngineConfig::memtableFactory must not be null");
    }
    if (!this->config.bloomFactory) {
        throw std::invalid_argument("LsmEngineConfig::bloomFactory must not be null");
    }

    // Replay the WAL to recover any data that was in the memtable at the time
    // of the last crash. The recovered memtable has a no-op onFull callback;
    // it is replaced below with the real flush callback.
    auto recovered =
        this->wal->recover(this->config.memtableFactory, this->config.segmentSizeBytes);

    memtable =
        std::make_unique<Memtable>(this->config.memtableFactory(), this->config.segmentSizeBytes,
                                   [this](const Memtable&) { flushMemtable(); });

    // Replay recovered entries into the live memtable so the flush callback
    // is active from the start.
    auto recoveredIterator = recovered->getIterator();
    for (; recoveredIterator->valid(); recoveredIterator->next()) {
        memtable->put(recoveredIterator->key(), recoveredIterator->value());
    }

    rebuildNavigator();
}

bool LSMTreeStorageEngine::write(const std::string& id, const std::string& value) {
    if (!wal->logPut(id, value)) {
        return false;
    }
    memtable->put(id, value);
    return true;
}

std::optional<std::string> LSMTreeStorageEngine::read(const std::string& id) const {
    // The memtable holds the most recent writes; check it first.
    auto memtableResult = memtable->get(id);
    if (memtableResult.has_value()) {
        return memtableResult->empty() ? std::nullopt : memtableResult;
    }
    return navigator->lookup(id);
}

bool LSMTreeStorageEngine::update(const std::string& id, const std::string& value) {
    if (!read(id).has_value()) {
        return false;
    }
    return write(id, value);
}

bool LSMTreeStorageEngine::remove(const std::string& id) {
    if (!wal->logDelete(id)) {
        return false;
    }
    // Write a tombstone (empty value). The navigator and merger both treat
    // an empty value as a deletion marker.
    memtable->put(id, "");
    return true;
}

void LSMTreeStorageEngine::range(
    const std::string& startId, const std::string& endId,
    const std::function<void(const std::string&, const std::string&)>& visitor) const {
    // Merge SST segments first (oldest to newest), then overlay the memtable
    // because it always holds the most recent state.
    std::map<std::string, std::string> merged;

    navigator->range(startId, endId, [&](const std::string& key, const std::string& value) {
        merged[key] = value;
    });

    auto memtableIterator = memtable->getIterator();
    for (; memtableIterator->valid(); memtableIterator->next()) {
        const std::string key(memtableIterator->key());
        if (key >= startId && key <= endId) {
            if (memtableIterator->value().empty()) {
                merged.erase(key);
            } else {
                merged[key] = std::string(memtableIterator->value());
            }
        }
    }

    for (const auto& [key, value] : merged) {
        visitor(key, value);
    }
}

void LSMTreeStorageEngine::compact() {
    if (segments.size() < 2) {
        return;
    }

    auto outputSegment = std::make_shared<SstSegment>(nextSegmentPath(), config.bloomFactory(),
                                                      nextSequenceNumber++);

    SstMerger merger(segments, outputSegment);
    if (!merger.merge()) {
        return;
    }

    for (const auto& segment : segments) {
        std::remove(segment->path().c_str());
    }

    segments = {outputSegment};
    rebuildNavigator();
}

void LSMTreeStorageEngine::flushMemtable() {
    // Step 1: move the full memtable into a local shared_ptr. This is the
    // only reference to it; once the flush completes and this scope exits the
    // memtable is freed automatically.
    std::shared_ptr<const Memtable> snapshot(std::move(memtable));

    // Step 2: install a fresh active memtable immediately so that any writes
    // arriving after this point go into the new table, not the snapshot.
    memtable = std::make_unique<Memtable>(config.memtableFactory(), config.segmentSizeBytes,
                                          [this](const Memtable&) { flushMemtable(); });

    // Step 3: write the snapshot to an SST segment. The snapshot is
    // read-only from this point; no mutation can reach it.
    auto newSegment = std::make_shared<SstSegment>(nextSegmentPath(), config.bloomFactory(),
                                                   nextSequenceNumber++);

    std::vector<std::pair<std::string, std::string>> entries;
    auto snapshotIterator = snapshot->getIterator();
    for (; snapshotIterator->valid(); snapshotIterator->next()) {
        entries.emplace_back(std::string(snapshotIterator->key()),
                             std::string(snapshotIterator->value()));
    }

    if (newSegment->write(entries)) {
        segments.push_back(newSegment);
        rebuildNavigator();
        wal->truncate();
    }

    // Step 4: `snapshot` goes out of scope here. Because this is the sole
    // owner, the memtable is destroyed immediately. No thread can hold a
    // reference to it after this point.
}

void LSMTreeStorageEngine::rebuildNavigator() {
    navigator = std::make_unique<SegmentNavigator>(segments);
}

std::string LSMTreeStorageEngine::nextSegmentPath() {
    return config.dataDir + "/sst_" + std::to_string(nextSequenceNumber) + ".db";
}

}  // namespace anchordb
