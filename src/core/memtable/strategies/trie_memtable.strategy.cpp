#include "memtable/strategies/trie_memtable.strategy.h"

namespace anchordb {

TrieMemtableStrategy::TrieMemtableStrategy() : root(std::make_unique<Node>()) {}

void TrieMemtableStrategy::put(std::string_view key, std::string_view value) {
    Node* current = root.get();
    for (unsigned char character : key) {
        if (!current->children[character]) {
            current->children[character] = std::make_unique<Node>();
        }
        current = current->children[character].get();
    }

    if (current->value) {
        // Overwrite: subtract the old value's byte contribution before updating.
        bytes -= current->value->size();
    } else {
        bytes += key.size();
        current->key = std::string(key);
    }
    current->value = std::string(value);
    bytes += value.size();
}

std::optional<std::string> TrieMemtableStrategy::get(std::string_view key) const {
    const Node* current = root.get();
    for (unsigned char character : key) {
        if (!current->children[character]) {
            return std::nullopt;
        }
        current = current->children[character].get();
    }
    return current->value;
}

void TrieMemtableStrategy::remove(std::string_view key) {
    Node* current = root.get();
    for (unsigned char character : key) {
        if (!current->children[character]) {
            return;
        }
        current = current->children[character].get();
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
                           std::vector<std::pair<std::string, std::string>>& output) const {
    if (node->value) {
        output.emplace_back(node->key, *node->value);
    }
    for (const auto& child : node->children) {
        if (child) {
            collect(child.get(), output);
        }
    }
}

std::unique_ptr<MemtableStrategy::Iterator> TrieMemtableStrategy::makeIterator() const {
    struct TrieIterator : Iterator {
        explicit TrieIterator(std::vector<std::pair<std::string, std::string>> collectedEntries)
            : entries(std::move(collectedEntries)), index(0) {}
        bool valid() const override { return index < entries.size(); }
        void next() override { ++index; }
        std::string_view key() const override { return entries[index].first; }
        std::string_view value() const override { return entries[index].second; }
        std::vector<std::pair<std::string, std::string>> entries;
        std::size_t index;
    };

    std::vector<std::pair<std::string, std::string>> entries;
    collect(root.get(), entries);
    return std::make_unique<TrieIterator>(std::move(entries));
}

}  // namespace anchordb
