#pragma once

#include "sst/sst_segment_write.strategy.h"

#include <cstdio>
#include <stdexcept>
#include <string>

/**
 * A SegmentWriteStrategy that writes the segment payload to a file on disk.
 * The file is opened in binary-write mode, truncating any existing content,
 * written in one call, then closed immediately.
 */

namespace anchordb {

class FileSegmentWriteStrategy : public SegmentWriteStrategy {
public:
    explicit FileSegmentWriteStrategy(std::string path) : filePath(std::move(path)) {}

    bool write(const char* data, std::size_t length) override {
        std::FILE* file = std::fopen(filePath.c_str(), "wb");
        if (!file) return false;
        const bool success = std::fwrite(data, 1, length, file) == length;
        std::fclose(file);
        return success;
    }

private:
    std::string filePath;
};

}  // namespace anchordb
