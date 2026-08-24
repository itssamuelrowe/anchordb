#include "wal/strategies/file_wal.strategy.h"

#include "bytes.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace anchordb {

static constexpr std::size_t kOpcodeBytes = sizeof(std::uint8_t);
static constexpr std::size_t kLengthBytes = sizeof(std::uint32_t);

FileWalStrategy::FileWalStrategy(std::shared_ptr<LogWriterStrategy> logStrategy,
                                 std::string walPath)
    : writer(std::move(logStrategy)), path(std::move(walPath)) {}

// Serialises a WAL record as: [opcode:1][key_len:4][key][value_len:4][value].
// Delete records omit the value length and value bytes entirely.
bool FileWalStrategy::logPut(Bytes key, Bytes value) {
    const std::uint8_t opcode       = static_cast<std::uint8_t>(WalOpcode::PUT);
    const std::uint32_t keyLength   = static_cast<std::uint32_t>(key.size());
    const std::uint32_t valueLength = static_cast<std::uint32_t>(value.size());

    std::string record;
    record.reserve(kOpcodeBytes + kLengthBytes + key.size() + kLengthBytes + value.size());
    record.append(reinterpret_cast<const char*>(&opcode), kOpcodeBytes);
    record.append(reinterpret_cast<const char*>(&keyLength), kLengthBytes);
    record.append(reinterpret_cast<const char*>(key.data()), key.size());
    record.append(reinterpret_cast<const char*>(&valueLength), kLengthBytes);
    record.append(reinterpret_cast<const char*>(value.data()), value.size());

    return writer.append(record);
}

bool FileWalStrategy::logDelete(Bytes key) {
    const std::uint8_t opcode     = static_cast<std::uint8_t>(WalOpcode::DELETE);
    const std::uint32_t keyLength = static_cast<std::uint32_t>(key.size());

    std::string record;
    record.reserve(kOpcodeBytes + kLengthBytes + key.size());
    record.append(reinterpret_cast<const char*>(&opcode), kOpcodeBytes);
    record.append(reinterpret_cast<const char*>(&keyLength), kLengthBytes);
    record.append(reinterpret_cast<const char*>(key.data()), key.size());

    return writer.append(record);
}

bool FileWalStrategy::truncate() {
    // Reopen the WAL in write mode, which truncates it to zero bytes, then
    // close immediately. Subsequent appends via the LogWriter will re-create
    // the file as needed.
    std::FILE* walFile = std::fopen(path.c_str(), "wb");
    if (!walFile) {
        return false;
    }
    std::fclose(walFile);
    return true;
}

std::unique_ptr<Memtable> FileWalStrategy::recover(
    std::function<std::unique_ptr<MemtableStrategy>()> strategyFactory,
    std::size_t maxBytes) const {
    auto recovered =
        std::make_unique<Memtable>(strategyFactory(), maxBytes, [](const Memtable&) {});

    std::FILE* walFile = std::fopen(path.c_str(), "rb");
    if (!walFile) {
        return recovered;
    }

    std::uint32_t frameLength = 0;
    while (std::fread(&frameLength, 4, 1, walFile) == 1) {
        std::string frame(frameLength, '\0');
        const bool frameRead = std::fread(frame.data(), 1, frameLength, walFile) == frameLength;
        if (!frameRead) {
            break;
        }

        if (frameLength < kOpcodeBytes) {
            continue;
        }

        const auto opcode  = static_cast<WalOpcode>(static_cast<std::uint8_t>(frame[0]));
        const char* cursor = frame.data() + kOpcodeBytes;
        const char* end    = frame.data() + frameLength;

        // Read key.
        if (cursor + kLengthBytes > end) {
            continue;
        }
        std::uint32_t keyLength = 0;
        std::memcpy(&keyLength, cursor, kLengthBytes);
        cursor += kLengthBytes;

        if (cursor + keyLength > end) {
            continue;
        }
            const ByteVector key(reinterpret_cast<const std::byte*>(cursor),
                                  reinterpret_cast<const std::byte*>(cursor) + keyLength);
            cursor += keyLength;

        if (opcode == WalOpcode::PUT) {
            if (cursor + kLengthBytes > end) {
                continue;
            }
            std::uint32_t valueLength = 0;
            std::memcpy(&valueLength, cursor, kLengthBytes);
            cursor += kLengthBytes;

            if (cursor + valueLength > end) {
                continue;
            }
            const ByteVector value(reinterpret_cast<const std::byte*>(cursor),
                                   reinterpret_cast<const std::byte*>(cursor) + valueLength);

            recovered->put(Bytes(key), Bytes(value));
        } else if (opcode == WalOpcode::DELETE) {
            recovered->put(Bytes(key), Bytes{});
        }
    }

    std::fclose(walFile);
    return recovered;
}

}  // namespace anchordb
