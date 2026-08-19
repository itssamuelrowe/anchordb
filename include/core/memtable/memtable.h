#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

/**
 * An in-memory key/value store that wraps a pluggable `MemtableStrategy` and
 * fires a user-supplied callback when the table reaches its byte-size limit.
 * This mirrors the memtable component found in LSM-tree storage engines such
 * as LevelDB and RocksDB.
 *
 * After every successful `put`, the memtable checks whether the accumulated
 * byte size has reached `maxBytes`.  When it does, `onFull` is invoked once
 * so the caller can flush the table to disk and reset it.
 *
 * `getIterator()` returns a heap-allocated `Iterator` that walks the
 * underlying strategy's entries in sorted key order.
 */

namespace anchordb {

/**
 * Interface that concrete data-structure strategies must implement.
 * All keys and values are `std::string`.
 */
struct MemtableStrategy {
    virtual ~MemtableStrategy() = default;

    /** Inserts or updates `key` with `value`. */
    virtual void put(std::string_view key, std::string_view value) = 0;

    /** Returns the value for `key`, or `std::nullopt` if absent. */
    virtual std::optional<std::string> get(std::string_view key) const = 0;

    /** Removes `key` from the table.  No-op if the key does not exist. */
    virtual void remove(std::string_view key) = 0;

    /**
     * Returns the approximate heap memory consumed by all stored entries in
     * bytes.  `Memtable` uses this to decide when the table is full.
     */
    virtual std::size_t sizeBytes() const = 0;

    /**
     * A forward iterator over the strategy's entries in sorted key order.
     *
     * ```cpp
     * auto it = memtable.getIterator();
     * for (; it->valid(); it->next()) {
     *     use(it->key(), it->value());
     * }
     * ```
     */
    struct Iterator {
        virtual ~Iterator()                    = default;
        virtual bool valid() const             = 0;
        virtual void next()                    = 0;
        virtual std::string_view key() const   = 0;
        virtual std::string_view value() const = 0;
    };

    /** Returns a fresh iterator positioned at the first entry. */
    virtual std::unique_ptr<Iterator> makeIterator() const = 0;
};

class Memtable {
public:
    /**
     * @param strategy  Ownership of the underlying data structure.
     * @param maxBytes  Byte threshold that triggers `onFull`.
     * @param onFull    Callback invoked when the table reaches capacity.
     *                  Receives a const reference to this `Memtable`.
     */
    Memtable(std::unique_ptr<MemtableStrategy> strategy, std::size_t maxBytes,
             std::function<void(const Memtable&)> onFull);

    /** Inserts or updates `key`, then fires `onFull` if capacity is reached. */
    void put(std::string_view key, std::string_view value);

    /** Looks up `key`.  Returns `std::nullopt` if not found. */
    std::optional<std::string> get(std::string_view key) const;

    /** Removes `key` from the table. */
    void remove(std::string_view key);

    /** Returns the current approximate memory usage in bytes. */
    std::size_t sizeBytes() const;

    /**
     * Returns an iterator over all entries in sorted key order.
     * The iterator is valid as long as no mutations occur.
     */
    std::unique_ptr<MemtableStrategy::Iterator> getIterator() const;

private:
    std::unique_ptr<MemtableStrategy> strategy;
    std::size_t maxBytes;
    std::function<void(const Memtable&)> onFull;
};

}  // namespace anchordb
