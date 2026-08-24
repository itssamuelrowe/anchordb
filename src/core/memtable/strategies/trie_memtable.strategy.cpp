#include "memtable/strategies/trie_memtable.strategy.h"

namespace anchordb {

TrieMemtableStrategy::TrieMemtableStrategy() : root(std::make_unique<Node>()) {}

void TrieMemtableStrategy::put(Bytes key, Bytes value) {
    Node* current = root.get();
    for (std::byte b : key) {
        const auto index = static_cast<unsigned>(b);
        if (!current->children[index])
            current->children[index] = std::make_unique<Node>();
        current = current->children[index].get();
    }

    if (current->value) {
        bytes -= current->value->size();
    } else {
        bytes += key.size();
        current->key = ByteVector(key.begin(), key.end());
    }
    current->value = ByteVector(value.begin(), value.end());
    bytes += value.size();
}

std::optional<ByteVector> TrieMemtableStrategy::get(Bytes key) const {
    const Node* current = root.get();
    for (std::byte b : key) {
        const auto index = static_cast<unsigned>(b);
        if (!current->children[index]) return std::nullopt;
        current = current->children[index].get();
    }
    return current->value;
}

void TrieMemtableStrategy::remove(Bytes key) {
    Node* current = root.get();
    for (std::byte b : key) {
        const auto index = static_cast<unsigned>(b);
        if (!current->children[index]) return;
        current = current->children[index].get();
    }
    if (current->value) {
        bytes -= key.size() + current->value->size();
        current->value.reset();
    }
}

std::size_t TrieMemtableStrategy::sizeBytes() const {
    return bytes;
}

void TrieMemtableStrategy::collect(const Node* node,
                                   std::vector<std::pair<ByteVector, ByteVector>>& out) const {
    if (node->value)
        out.emplace_back(node->key, *node->value);
    for (const auto& child : node->children)
        if (child) collect(child.get(), out);
}

std::unique_ptr<MemtableStrategy::Iterator> TrieMemtableStrategy::makeIterator() const {
    struct TrieIterator : Iterator {
        explicit TrieIterator(std::vector<std::pair<ByteVector, ByteVector>> entries)
            : entries(std::move(entries)), index(0) {}
        bool valid() const override { return index < entries.size(); }
        void next() override { ++index; }
        Bytes key() const override { return Bytes(entries[index].first); }
        Bytes value() const override { return Bytes(entries[index].second); }
        std::vector<std::pair<ByteVector, ByteVector>> entries;
        std::size_t index;
    };

    std::vector<std::pair<ByteVector, ByteVector>> entries;
    collect(root.get(), entries);
    return std::make_unique<TrieIterator>(std::move(entries));
}

}  // namespace anchordb
