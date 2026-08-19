#pragma once

#include "sst/sst_segment.h"

#include <memory>
#include <string>
#include <vector>

/**
 * Merges a set of SST segments into a single compacted output segment.
 *
 * Compaction is the process of collapsing multiple overlapping segments into
 * one.  It reclaims space by discarding superseded values and tombstones for
 * keys that no longer exist in any newer segment.
 *
 * The merger performs a sort-merge over all input segments (which are each
 * individually sorted) and writes the result to `outputSegment`.  For each
 * key, only the value from the newest input segment is kept.  If that value
 * is a tombstone the key is dropped entirely from the output, since there is
 * no older segment left that could resurrect it.
 *
 * After a successful merge the caller is responsible for replacing the input
 * segments with the output segment in the engine's segment list and deleting
 * the old segment files.
 */

namespace anchordb {

class SstMerger {
public:
    /**
     * @param inputs        Segments to merge, in ascending sequence-number order.
     * @param outputSegment Pre-constructed segment that will receive the merged data.
     */
    SstMerger(std::vector<std::shared_ptr<SstSegment>> inputs,
              std::shared_ptr<SstSegment> outputSegment);

    /**
     * Executes the merge and writes the result to `outputSegment`.
     * Returns `true` on success, `false` if any I/O error occurs.
     */
    bool merge();

private:
    std::vector<std::shared_ptr<SstSegment>> inputs;
    std::shared_ptr<SstSegment> output;
};

}  // namespace anchordb
