#pragma once

#include "memtable/memtable.h"

#include <cstddef>
#include <map>
#include <optional>
#include <vector>

/**
 * Implements `MemtableStrategy` using `std::map` with `ByteVector` keys,
 * which the C++ standard mandates to be a red-black tree (or an equivalent
 * balanced BST).
 *
 * Unlike the skip list, this strategy provides guaranteed O(log n) worst-case
 * performance for all operations, making it the safest default when
 * predictable latency matters more than raw throughput.  In-order iteration
 * is a natural property of the tree and requires no extra bookkeeping.
 *
 * Worst-case complexity: O(log n) for `put`, `get`, and `remove`.
 */

namespace anchordb {

class RedBlackTreeMemtableStrategy : public MemtableStrategy {
public:
    void put(Bytes key, Bytes value) override;
    std::optional<ByteVector> get(Bytes key) const override;
    void remove(Bytes key) override;
    std::size_t sizeBytes() const override;
    std::unique_ptr<Iterator> makeIterator() const override;

private:
    std::map<ByteVector, ByteVector> tree;
    std::size_t bytes{0};
};

}  // namespace anchordb
