#pragma once

#include "sst/sst_compression.strategy.h"

/**
 * A CompressionStrategy that passes bytes through unchanged.
 * Used as the default when no compression is configured.
 * Codec: CompressionCodec::None.
 */

namespace anchordb {

class NoCompressionStrategy : public CompressionStrategy {
public:
    CompressionCodec codec() const override { return CompressionCodec::None; }

    bool compress(const char* input, std::size_t inputLength,
                  std::vector<char>& output) const override {
        output.assign(input, input + inputLength);
        return true;
    }

    bool decompress(const char* input, std::size_t inputLength,
                    std::vector<char>& output) const override {
        output.assign(input, input + inputLength);
        return true;
    }
};

}  // namespace anchordb
