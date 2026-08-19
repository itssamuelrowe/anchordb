#pragma once

#include "memtable/memtable.h"

#include <cstddef>
#include <map>
#include <optional>
#include <string>

/**
 * Implements `MemtableStrategy` using `std::map`, which the C++ standard
 * mandates to be a red-black tree (or an equivalent balanced BST).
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
    void put(std::string_view key, std::string_view value) override;
    std::optional<std::string> get(std::string_view key) const override;
    void remove(std::string_view key) override;
    std::size_t sizeBytes() const override;
    std::unique_ptr<Iterator> makeIterator() const override;

private:
    std::map<std::string, std::string> tree;
    std::size_t bytes{0};
};

}  // namespace anchordb
