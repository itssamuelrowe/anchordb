#pragma once

#include "memtable/memtable.h"

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

/**
 * Implements `MemtableStrategy` using a character trie (prefix tree).
 *
 * Each character of a key occupies one trie node, so lookups touch exactly
 * `L` nodes for a key of length `L`, regardless of how many entries are
 * stored.  This makes the trie ideal for workloads with long shared prefixes
 * such as URL paths, file-system paths, or column-family-prefixed keys.
 *
 * DFS traversal of the trie visits keys in lexicographic order naturally,
 * so the iterator simply materialises the DFS result into a vector.
 *
 * Only ASCII keys (character range 0–127) are supported.  Memory usage can
 * be high for sparse key sets due to the fixed-size child arrays; consider a
 * compressed trie (Patricia / radix tree) for those workloads.
 *
 * Complexity: O(L) for `put`, `get`, and `remove`, where L is the key length.
 */

namespace anchordb {

class TrieMemtableStrategy : public MemtableStrategy {
public:
    TrieMemtableStrategy();

    void put(std::string_view key, std::string_view value) override;
    std::optional<std::string> get(std::string_view key) const override;
    void remove(std::string_view key) override;
    std::size_t sizeBytes() const override;
    std::unique_ptr<Iterator> makeIterator() const override;

private:
    static constexpr int kAlphabet = 128;

    struct Node {
        std::array<std::unique_ptr<Node>, kAlphabet> children;
        std::optional<std::string> value;  ///< Non-empty only at terminal nodes.
        std::string key;                   ///< Full key stored at terminal nodes.
    };

    /**
     * Recursively collects all live entries into `out` in lexicographic order,
     * which is the natural DFS traversal order of a trie.
     */
    void collect(const Node* node, std::vector<std::pair<std::string, std::string>>& out) const;

    std::unique_ptr<Node> root;
    std::size_t bytes{0};
};

}  // namespace anchordb
