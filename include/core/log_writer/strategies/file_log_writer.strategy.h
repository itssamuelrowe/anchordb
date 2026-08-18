#pragma once

#include "log_writer/log_writer.strategy.h"

#include <cstdio>
#include <stdexcept>
#include <string>

namespace anchordb {

/**
 * A `LogWriterStrategy` implementation that appends bytes to a file on disk.
 * The file is opened in binary-append mode so that concurrent processes
 * writing to the same path do not truncate each other's data.
 *
 * The file is flushed and closed when this object is destroyed, ensuring that
 * all buffered data reaches the OS page cache.  For durability guarantees
 * beyond that (e.g. fsync), subclass and override `write`.
 */
class FileLogWriterStrategy : public LogWriterStrategy {
public:
    /**
     * Opens `path` for binary appending.  Throws `std::runtime_error` if the
     * file cannot be opened.
     */
    explicit FileLogWriterStrategy(const std::string& path) : file(std::fopen(path.c_str(), "ab")) {
        if (!file) {
            throw std::runtime_error("FileLogWriterStrategy: cannot open " + path);
        }
    }

    ~FileLogWriterStrategy() override {
        if (file) {
            std::fclose(file);
        }
    }

    FileLogWriterStrategy(const FileLogWriterStrategy&)            = delete;
    FileLogWriterStrategy& operator=(const FileLogWriterStrategy&) = delete;

    bool write(const char* data, std::size_t length) override {
        return std::fwrite(data, 1, length, file) == length;
    }

private:
    std::FILE* file;
};

}  // namespace anchordb
