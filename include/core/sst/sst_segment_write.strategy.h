#pragma once

#include <cstddef>

/**
 * Interface for SST segment write backends. A concrete implementation decides
 * where the serialised segment bytes are sent: a file, a network socket, a
 * pipe, an in-memory buffer, etc.
 *
 * SstSegment serialises the entire segment into a contiguous buffer and calls
 * write() exactly once with the complete payload, so implementations do not
 * need to handle partial writes or state between calls.
 */

namespace anchordb {

struct SegmentWriteStrategy {
    virtual ~SegmentWriteStrategy() = default;

    /**
     * Receives the fully serialised segment payload.
     * Returns true on success, false on any transport error.
     */
    virtual bool write(const char* data, std::size_t length) = 0;
};

}  // namespace anchordb
