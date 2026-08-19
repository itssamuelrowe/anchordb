#pragma once

#include "memtable/memtable.h"

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <random>
#include <string>

/**
 * Implements `MemtableStrategy` using a probabilistic skip list.
 *
 * A skip list is a layered linked list where each node is promoted to higher
 * levels with probability `kProbability`.  This yields O(log n) average-case
 * performance for all operations with a simpler implementation than a
 * balanced BST, and cache-friendly sequential access during iteration.
 *
 * Deletion is lazy: nodes are marked as deleted rather than immediately
 * unlinked, which keeps `remove` simple and avoids pointer-relinking edge
 * cases.  Deleted nodes are skipped transparently by the iterator.
 *
 * Average-case complexity: O(log n) for `put`, `get`, and `remove`.
 * Worst-case complexity:   O(n)     (degenerate level distribution).
 */

namespace anchordb {

class SkipListMemtableStrategy : public MemtableStrategy {
public:
    static constexpr int kMaxLevel       = 16;
    static constexpr double kProbability = 0.5;

    SkipListMemtableStrategy();

    void put(std::string_view key, std::string_view value) override;
    std::optional<std::string> get(std::string_view key) const override;
    void remove(std::string_view key) override;
    std::size_t sizeBytes() const override;
    std::unique_ptr<Iterator> makeIterator() const override;

private:
    struct Node {
        std::string key;
        std::string value;
        bool deleted{false};
        std::array<Node*, kMaxLevel> forward{};

        Node(std::string k, std::string v) : key(std::move(k)), value(std::move(v)) {
            forward.fill(nullptr);
        }
    };

    /** Returns a random level in [1, kMaxLevel] drawn from a geometric distribution. */
    int randomLevel();

    std::unique_ptr<Node> head;  ///< Sentinel head node with an empty key.
    int level;                   ///< Current highest active level.
    std::size_t bytes;           ///< Approximate heap usage.
    mutable std::mt19937 randomEngine;
};

}  // namespace anchordb
