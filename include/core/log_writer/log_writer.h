#pragma once

#include "log_writer/log_writer.strategy.h"

#include <memory>
#include <string_view>

namespace anchordb {

/**
 * An append-only log writer that delegates the actual I/O to a pluggable
 * `LogWriterStrategy` supplied at construction time.  This keeps the
 * log-framing logic decoupled from the underlying storage medium.
 *
 * Each record is framed as a 4-byte little-endian length prefix followed by
 * the raw payload bytes.  This lets readers reconstruct individual records
 * without scanning for delimiters.
 *
 * `LogWriter` is not thread-safe. Synchronise externally when multiple
 * threads share a single instance.
 */
class LogWriter {
public:
    /**
     * Constructs a `LogWriter` backed by `strategy`.  Ownership is shared so
     * that the engine can hold a reference to the same strategy object.
     */
    explicit LogWriter(std::shared_ptr<LogWriterStrategy> strategy);

    /**
     * Appends `record` to the log.  The payload is framed with a 4-byte
     * length prefix and forwarded to the write strategy in two calls,
     * header first, then body.
     *
     * Returns `true` if both writes succeeded, `false` otherwise.
     */
    bool append(std::string_view record);

private:
    std::shared_ptr<LogWriterStrategy> writeStrategy;
};

}  // namespace anchordb
