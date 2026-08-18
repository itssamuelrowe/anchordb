#pragma once

#include "bloom_filter/bloom_filter.strategy.h"

#include <cstddef>
#include <vector>

namespace anchordb {

/**
 * A space-efficient probabilistic data structure that answers membership
 * queries with no false negatives and a tunable false-positive rate.
 *
 * `k` independent hash functions each map a key to a bit position in a
 * bit-array of size `m`. On `add`, all `k` bits are set. On `mightContain`,
 * all `k` bits must be set for the query to return `true`.
 *
 * Given an expected number of elements `n` and a desired false-positive
 * probability `p`, the optimal parameters are:
 *
 *   m = -n * ln(p) / (ln 2)^2   (bits)
 *   k =  m / n * ln 2           (hash functions)
 *
 * The convenience constructor `BloomFilter(n, p)` performs this calculation
 * automatically. Elements cannot be removed; rebuild the filter on restart.
 */
class StandardBloomFilter : public BloomFilterStrategy {
public:
    /**
     * Constructs a filter sized for `expectedElements` with a target
     * false-positive probability of `falsePositiveRate` (e.g. `0.01` for 1 %).
     */
    StandardBloomFilter(std::size_t expectedElements, double falsePositiveRate);

    /**
     * Constructs a filter with an explicit bit-array size and hash-function
     * count, for callers that want direct control over the parameters.
     */
    StandardBloomFilter(std::size_t numberOfBits, std::size_t numberOfHashFunctions);

    void add(std::string_view key) override;
    bool mightContain(std::string_view key) const override;
    void clear() override;

    /** Returns the number of bits in the internal bit array. */
    std::size_t numberOfBits() const { return bits.size(); }

    /** Returns the number of hash functions applied per key. */
    std::size_t numberOfHashes() const { return numberOfHashFunctions; }

    /**
     * Packs the internal bit array into bytes (LSB-first within each byte) and
     * returns the result as an uppercase hex string, e.g. "A3FF0C...".
     */
    std::string hexDump() const;

private:
    /**
     * Produces the `index`-th hash value for `key` using the double-hashing
     * scheme `h(index, key) = primaryHash(key) + index * secondaryHash(key)`.
     * This simulates `k` independent hash functions from two, avoiding the
     * cost of computing `k` separate hashes while preserving good bit distribution.
     */
    std::size_t hash(std::string_view key, std::size_t index) const;

    std::vector<bool> bits;
    std::size_t numberOfHashFunctions;
};

}  // namespace anchordb
