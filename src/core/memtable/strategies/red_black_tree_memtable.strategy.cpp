#include "memtable/strategies/red_black_tree_memtable.strategy.h"

namespace anchordb {

void RedBlackTreeMemtableStrategy::put(std::string_view key, std::string_view value) {
    auto iterator = tree.find(std::string(key));
    if (iterator != tree.end()) {
        bytes -= iterator->second.size();
        iterator->second = std::string(value);
    } else {
        tree.emplace(std::string(key), std::string(value));
        bytes += key.size();
    }
    bytes += value.size();
}

std::optional<std::string> RedBlackTreeMemtableStrategy::get(std::string_view key) const {
    auto iterator = tree.find(std::string(key));
    if (iterator == tree.end()) {
        return std::nullopt;
    }
    return iterator->second;
}

void RedBlackTreeMemtableStrategy::remove(std::string_view key) {
    auto iterator = tree.find(std::string(key));
    if (iterator == tree.end()) {
        return;
    }
    bytes -= iterator->first.size() + iterator->second.size();
    tree.erase(iterator);
}

std::size_t RedBlackTreeMemtableStrategy::sizeBytes() const {
    return bytes;
}

std::unique_ptr<MemtableStrategy::Iterator> RedBlackTreeMemtableStrategy::makeIterator() const {
    struct RedBlackTreeIterator : Iterator {
        using MapIterator = std::map<std::string, std::string>::const_iterator;
        RedBlackTreeIterator(MapIterator current, MapIterator end) : current(current), end(end) {}
        bool valid() const override { return current != end; }
        void next() override { ++current; }
        std::string_view key() const override { return current->first; }
        std::string_view value() const override { return current->second; }
        MapIterator current;
        MapIterator end;
    };
    return std::make_unique<RedBlackTreeIterator>(tree.cbegin(), tree.cend());
}

}  // namespace anchordb
