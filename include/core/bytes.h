#pragma once

#include <cstddef>
#include <span>
#include <vector>

namespace anchordb {

/** Non-owning view over a sequence of bytes. */
using Bytes = std::span<const std::byte>;

/** Owning byte buffer. */
using ByteVector = std::vector<std::byte>;

}  // namespace anchordb
