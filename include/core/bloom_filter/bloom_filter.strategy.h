#pragma once

#include <string_view>

/**
 * Interface for bloom filter implementations.  The LSM engine uses this to
 * guard SST segment lookups. If `mightContain` returns `false`, the key is
 * definitely absent from that segment and the I/O can be skipped entirely.
 *
 * Concrete implementations may differ in their hashing scheme, serialisation
 * format, or false-positive rate, but must honour the no-false-negatives
 * guarantee: if a key was previously passed to `add`, `mightContain` must
 * return `true` for that key.
 */

namespace anchordb {

struct BloomFilterStrategy {
    virtual ~BloomFilterStrategy() = default;

    /** Records `key` in the filter. */
    virtual void add(std::string_view key) = 0;

    /**
     * Returns `false` if `key` is definitely absent.
     * Returns `true` if `key` is probably present (false positives possible).
     */
    virtual bool mightContain(std::string_view key) const = 0;

    /** Resets the filter to an empty state. */
    virtual void clear() = 0;
};

}  // namespace anchordb
