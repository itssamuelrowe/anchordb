#pragma once

#include "memtable/memtable.h"

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

/**
 * Implements `MemtableStrategy` using a byte trie (prefix tree).
 *
 * Each byte of a key occupies one trie node, so lookups touch exactly
 * `L` nodes for a key of length `L`, regardless of how many entries are
 * stored.  This makes the trie ideal for workloads with long shared prefixes
 * such as URL paths, file-system paths, or column-family-prefixed keys.
 *
 * DFS traversal of the trie visits keys in lexicographic order naturally,
 * so the iterator simply materialises the DFS result into a vector.
 *
 * Supports the full 0–255 byte range.
 *
 * Complexity: O(L) for `put`, `get`, and `remove`, where L is the key length.
 */

namespace anchordb {

class TrieMemtableStrategy : public MemtableStrategy {
public:
    TrieMemtableStrategy();

    void put(Bytes key, Bytes value) override;
    std::optional<ByteVector> get(Bytes key) const override;
    void remove(Bytes key) override;
    std::size_t sizeBytes() const override;
    std::unique_ptr<Iterator> makeIterator() const override;

private:
    static constexpr int kAlphabet = 256;

    struct Node {
        std::array<std::unique_ptr<Node>, kAlphabet> children;
        std::optional<ByteVector> value;
        ByteVector key;
    };

    void collect(const Node* node,
                 std::vector<std::pair<ByteVector, ByteVector>>& out) const;

    std::unique_ptr<Node> root;
    std::size_t bytes{0};
};

}  // namespace anchordb
