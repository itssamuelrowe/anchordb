#pragma once

#include <cstdint>
#include <cstddef>
#include <vector>

/**
 * Identifies the compression codec used for a segment's data blocks.
 * Values 1 through 100 are reserved for built-in codecs.
 * Values 101 and above are available for custom codecs.
 */
enum class CompressionCodec : std::uint8_t {
    None   = 0,
    Snappy = 1,
    Zstd   = 2,

    // 3-100 reserved for future built-in codecs.

    // Custom codec range starts at 101.
    Custom = 101,
};

/**
 * Interface for block compression backends. SstSegment calls compress() on
 * each data block before writing it to the segment buffer, and decompress()
 * when reading a block back. The codec() value written into the compression
 * dict block identifies which implementation was used.
 */

namespace anchordb {

struct CompressionStrategy {
    virtual ~CompressionStrategy() = default;

    /** Returns the codec that identifies this implementation on disk. */
    virtual CompressionCodec codec() const = 0;

    /**
     * Compresses inputLength bytes at input into output.
     * Returns true on success. output may be larger than input if the
     * compressor expands incompressible data.
     */
    virtual bool compress(const char* input, std::size_t inputLength,
                          std::vector<char>& output) const = 0;

    /**
     * Decompresses inputLength bytes at input into output.
     * Returns true on success.
     */
    virtual bool decompress(const char* input, std::size_t inputLength,
                            std::vector<char>& output) const = 0;
};

}  // namespace anchordb
