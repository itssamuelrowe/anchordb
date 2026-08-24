#include "memtable/strategies/red_black_tree_memtable.strategy.h"

namespace anchordb {

void RedBlackTreeMemtableStrategy::put(Bytes key, Bytes value) {
    ByteVector keyVec(key.begin(), key.end());
    ByteVector valueVec(value.begin(), value.end());

    auto iterator = tree.find(keyVec);
    if (iterator != tree.end()) {
        bytes -= iterator->second.size();
        bytes += valueVec.size();
        iterator->second = std::move(valueVec);
    } else {
        bytes += keyVec.size() + valueVec.size();
        tree.emplace(std::move(keyVec), std::move(valueVec));
    }
}

std::optional<ByteVector> RedBlackTreeMemtableStrategy::get(Bytes key) const {
    const ByteVector keyVec(key.begin(), key.end());
    auto iterator = tree.find(keyVec);
    if (iterator == tree.end()) return std::nullopt;
    return iterator->second;
}

void RedBlackTreeMemtableStrategy::remove(Bytes key) {
    const ByteVector keyVec(key.begin(), key.end());
    auto iterator = tree.find(keyVec);
    if (iterator == tree.end()) return;
    bytes -= iterator->first.size() + iterator->second.size();
    tree.erase(iterator);
}

std::size_t RedBlackTreeMemtableStrategy::sizeBytes() const {
    return bytes;
}

std::unique_ptr<MemtableStrategy::Iterator> RedBlackTreeMemtableStrategy::makeIterator() const {
    struct RedBlackTreeIterator : Iterator {
        using MapIterator = std::map<ByteVector, ByteVector>::const_iterator;
        RedBlackTreeIterator(MapIterator current, MapIterator end)
            : current(current), end(end) {}
        bool valid() const override { return current != end; }
        void next() override { ++current; }
        Bytes key() const override { return Bytes(current->first); }
        Bytes value() const override { return Bytes(current->second); }
        MapIterator current;
        MapIterator end;
    };
    return std::make_unique<RedBlackTreeIterator>(tree.cbegin(), tree.cend());
}

}  // namespace anchordb
