#include "memtable/memtable.h"

namespace anchordb {

Memtable::Memtable(std::unique_ptr<MemtableStrategy> strategy, std::size_t maxBytes,
                   std::function<void(const Memtable&)> onFull)
    : strategy(std::move(strategy)), maxBytes(maxBytes), onFull(std::move(onFull)) {}

void Memtable::put(std::string_view key, std::string_view value) {
    strategy->put(key, value);
    if (strategy->sizeBytes() >= maxBytes) {
        onFull(*this);
    }
}

std::optional<std::string> Memtable::get(std::string_view key) const {
    return strategy->get(key);
}

void Memtable::remove(std::string_view key) {
    strategy->remove(key);
}

std::size_t Memtable::sizeBytes() const {
    return strategy->sizeBytes();
}

std::unique_ptr<MemtableStrategy::Iterator> Memtable::getIterator() const {
    return strategy->makeIterator();
}

}  // namespace anchordb
