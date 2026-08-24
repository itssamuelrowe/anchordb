#include "engine/lsm_tree_storage_engine.h"

#include "sst/sst_merger.h"

#include <map>
#include <stdexcept>

namespace anchordb {

LSMTreeStorageEngine::LSMTreeStorageEngine(LsmEngineConfig config, std::shared_ptr<WalStrategy> wal)
    : config(std::move(config)), wal(std::move(wal)) {
    if (!this->config.memtableFactory)
        throw std::invalid_argument("LsmEngineConfig::memtableFactory must not be null");
    if (!this->config.bloomFactory)
        throw std::invalid_argument("LsmEngineConfig::bloomFactory must not be null");

    auto recovered =
        this->wal->recover(this->config.memtableFactory, this->config.segmentSizeBytes);

    memtable =
        std::make_unique<Memtable>(this->config.memtableFactory(), this->config.segmentSizeBytes,
                                   [this](const Memtable&) { flushMemtable(); });

    auto recoveredIterator = recovered->getIterator();
    for (; recoveredIterator->valid(); recoveredIterator->next())
        memtable->put(recoveredIterator->key(), recoveredIterator->value());

    rebuildNavigator();
}

bool LSMTreeStorageEngine::write(Bytes id, Bytes value) {
    if (!wal->logPut(id, value)) return false;
    memtable->put(id, value);
    return true;
}

std::optional<ByteVector> LSMTreeStorageEngine::read(Bytes id) const {
    auto memtableResult = memtable->get(id);
    if (memtableResult.has_value())
        return memtableResult->empty() ? std::nullopt : memtableResult;
    return navigator->lookup(id);
}

bool LSMTreeStorageEngine::update(Bytes id, Bytes value) {
    if (!read(id).has_value()) return false;
    return write(id, value);
}

bool LSMTreeStorageEngine::remove(Bytes id) {
    if (!wal->logDelete(id)) return false;
    memtable->put(id, Bytes{});
    return true;
}

void LSMTreeStorageEngine::range(
    Bytes startId, Bytes endId,
    const std::function<void(Bytes, Bytes)>& visitor) const {

    const ByteVector startVec(startId.begin(), startId.end());
    const ByteVector endVec(endId.begin(), endId.end());

    std::map<ByteVector, ByteVector> merged;

    navigator->range(startId, endId, [&](Bytes key, Bytes value) {
        merged[ByteVector(key.begin(), key.end())] = ByteVector(value.begin(), value.end());
    });

    auto memtableIterator = memtable->getIterator();
    for (; memtableIterator->valid(); memtableIterator->next()) {
        const ByteVector key(memtableIterator->key().begin(), memtableIterator->key().end());
        if (key >= startVec && key <= endVec) {
            if (memtableIterator->value().empty())
                merged.erase(key);
            else
                merged[key] = ByteVector(memtableIterator->value().begin(),
                                         memtableIterator->value().end());
        }
    }

    for (const auto& [key, value] : merged)
        visitor(Bytes(key), Bytes(value));
}

void LSMTreeStorageEngine::compact() {
    if (segments.size() < 2) return;

    auto outputSegment = std::make_shared<SstSegment>(nextSegmentPath(), config.bloomFactory(),
                                                      nextSequenceNumber++);
    SstMerger merger(segments, outputSegment);
    if (!merger.merge()) return;

    for (const auto& segment : segments)
        std::remove(segment->path().c_str());

    segments = {outputSegment};
    rebuildNavigator();
}

void LSMTreeStorageEngine::flushMemtable() {
    std::shared_ptr<const Memtable> snapshot(std::move(memtable));

    memtable = std::make_unique<Memtable>(config.memtableFactory(), config.segmentSizeBytes,
                                          [this](const Memtable&) { flushMemtable(); });

    auto newSegment = std::make_shared<SstSegment>(nextSegmentPath(), config.bloomFactory(),
                                                   nextSequenceNumber++);

    std::vector<std::pair<ByteVector, ByteVector>> entries;
    auto snapshotIterator = snapshot->getIterator();
    for (; snapshotIterator->valid(); snapshotIterator->next()) {
        entries.emplace_back(
            ByteVector(snapshotIterator->key().begin(), snapshotIterator->key().end()),
            ByteVector(snapshotIterator->value().begin(), snapshotIterator->value().end()));
    }

    if (newSegment->write(entries)) {
        segments.push_back(newSegment);
        rebuildNavigator();
        wal->truncate();
    }
}

void LSMTreeStorageEngine::rebuildNavigator() {
    navigator = std::make_unique<SegmentNavigator>(segments);
}

std::string LSMTreeStorageEngine::nextSegmentPath() {
    return config.dataDir + "/sst_" + std::to_string(nextSequenceNumber) + ".db";
}

}  // namespace anchordb
