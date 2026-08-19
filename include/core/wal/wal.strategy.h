#pragma once

#include "memtable/memtable.h"

#include <functional>
#include <memory>
#include <string_view>

/**
 * Interface for write-ahead log (WAL) backends.  Every mutation — write,
 * update, and delete — must be logged before it is applied to the memtable.
 * This ensures that in-flight data can be replayed after a crash.
 *
 * The WAL records two operation types:
 *   - PUT   key=value
 *   - DEL   key
 *
 * Concrete implementations decide the on-disk format and durability level
 * (e.g. whether to call fsync after each record).
 */

namespace anchordb {

struct WalStrategy {
    virtual ~WalStrategy() = default;

    /** Appends a PUT record for `key`/`value` to the log. */
    virtual bool logPut(std::string_view key, std::string_view value) = 0;

    /** Appends a DEL record for `key` to the log. */
    virtual bool logDelete(std::string_view key) = 0;

    /**
     * Replays the WAL into a fresh memtable and returns it.  The factory is
     * called once to produce the memtable strategy; the engine supplies its
     * configured strategy factory so recovery uses the same data structure.
     *
     * Returns a fully populated `Memtable` whose `onFull` callback is a no-op.
     * The engine will install its real callback after recovery completes.
     */
    virtual std::unique_ptr<Memtable> recover(
        std::function<std::unique_ptr<MemtableStrategy>()> strategyFactory,
        std::size_t maxBytes) const = 0;

    /**
     * Discards all records from the WAL.  Called by the engine after a
     * memtable flush completes successfully, so that already-persisted records
     * are not replayed again on the next startup.
     */
    virtual bool truncate() = 0;
};

}  // namespace anchordb
