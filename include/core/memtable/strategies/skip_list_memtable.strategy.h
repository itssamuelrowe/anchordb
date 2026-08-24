#pragma once

#include "memtable/memtable.h"

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <random>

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

    void put(Bytes key, Bytes value) override;
    std::optional<ByteVector> get(Bytes key) const override;
    void remove(Bytes key) override;
    std::size_t sizeBytes() const override;
    std::unique_ptr<Iterator> makeIterator() const override;

private:
    struct Node {
        ByteVector key;
        ByteVector value;
        bool deleted{false};
        std::array<Node*, kMaxLevel> forward{};

        Node(ByteVector k, ByteVector v) : key(std::move(k)), value(std::move(v)) {
            forward.fill(nullptr);
        }
    };

    int randomLevel();

    std::unique_ptr<Node> head;
    int level;
    std::size_t bytes;
    mutable std::mt19937 randomEngine;
};

}  // namespace anchordb
