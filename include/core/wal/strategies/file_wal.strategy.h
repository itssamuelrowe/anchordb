#pragma once

#include "log_writer/log_writer.h"
#include "log_writer/log_writer.strategy.h"
#include "wal/wal_opcode.h"
#include "wal/wal.strategy.h"

#include <memory>
#include <string>
#include <string_view>

/**
 * A `WalStrategy` implementation that persists records to disk via a
 * `LogWriter`.  Each record is serialised in binary as:
 *
 *   [opcode: 1 byte][key length: 4 bytes][key bytes][value length: 4 bytes][value bytes]
 *
 * The opcode is a `WalOpcode` value cast to `uint8_t`.  Delete records omit
 * the value field entirely (the length field is not written either).
 *
 * The `LogWriter` frames each record with a 4-byte length prefix, so the
 * file can be replayed record-by-record without delimiter scanning.
 *
 * After a successful memtable flush the engine calls `truncate()` to clear
 * the WAL, ensuring that already-persisted records are not replayed on the
 * next startup.
 */

namespace anchordb {

class FileWalStrategy : public WalStrategy {
public:
    /**
     * @param logStrategy  I/O backend used for appending new records.
     * @param walPath      Path to the WAL file, used during recovery to read
     *                     previously written records.
     */
    FileWalStrategy(std::shared_ptr<LogWriterStrategy> logStrategy, std::string walPath);

    bool logPut(std::string_view key, std::string_view value) override;
    bool logDelete(std::string_view key) override;
    bool truncate() override;

    std::unique_ptr<Memtable> recover(
        std::function<std::unique_ptr<MemtableStrategy>()> strategyFactory,
        std::size_t maxBytes) const override;

private:
    LogWriter writer;
    std::string path;
};

}  // namespace anchordb
