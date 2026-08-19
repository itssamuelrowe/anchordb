#pragma once

#include <cstdint>

/**
 * One-byte operation codes written at the start of every WAL record.
 * Using a fixed-width integer avoids any text-parsing overhead and keeps
 * the on-disk format compact and unambiguous.
 */

namespace anchordb {

enum class WalOpcode : std::uint8_t {
    PUT    = 0x01,
    DELETE = 0x02,
};

}  // namespace anchordb
