#pragma once

#include "bytes.h"
#include "sst/sst_segment.h"

#include <functional>
#include <memory>
#include <optional>
#include <vector>

/**
 * Scans a list of SST segments from oldest to newest to answer point lookups
 * and range queries.  Both operations share this single utility so that the
 * traversal order and tombstone-handling logic live in exactly one place.
 *
 * Segments must be supplied in ascending sequence-number order (oldest first).
 * The navigator always returns the value from the newest segment that contains
 * a given key, which is correct because later writes supersede earlier ones.
 *
 * Tombstones (empty values) are treated as deletions: if the newest record for
 * a key is a tombstone, the key is considered absent.
 */

namespace anchordb {

class SegmentNavigator {
public:
    /**
     * @param segments  Segments in ascending sequence-number order (oldest first).
     */
    explicit SegmentNavigator(std::vector<std::shared_ptr<SstSegment>> segments);

    /**
     * Searches all segments for `key` and returns the most recent value, or
     * `std::nullopt` if the key is absent or was deleted.
     */
    std::optional<ByteVector> lookup(Bytes key) const;

    /**
     * Calls `visitor` for every live key whose value falls in [`startKey`,
     * `endKey`] (both inclusive).  The visitor receives the key and the most
     * recent value for that key.  Deleted keys are not visited.
     *
     * The scan merges all segments in memory so that each key is visited
     * exactly once with its most recent value.
     */
    void range(
        Bytes startKey, Bytes endKey,
        const std::function<void(Bytes key, Bytes value)>& visitor) const;

private:
    std::vector<std::shared_ptr<SstSegment>> segments;
};

}  // namespace anchordb
