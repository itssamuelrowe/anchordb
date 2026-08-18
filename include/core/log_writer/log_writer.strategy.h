#pragma once

#include <cstddef>
#include <string_view>

namespace anchordb {

/**
 * Interface for log writer I/O backends.  A concrete implementation decides
 * where bytes are persisted: a file, a network socket, an in-memory buffer,
 * etc. `LogWriter` calls `write` for every byte span it needs to persist,
 * keeping the framing logic decoupled from the storage medium.
 */
struct LogWriterStrategy {
    virtual ~LogWriterStrategy() = default;

    /**
     * Persists `length` bytes starting at `data`.
     * Returns `true` on success and `false` on any I/O failure.
     */
    virtual bool write(const char* data, std::size_t length) = 0;
};

}  // namespace anchordb
