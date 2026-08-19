#include "log_writer/log_writer.h"

#include <array>
#include <cstdint>
#include <cstring>

namespace anchordb {

LogWriter::LogWriter(std::shared_ptr<LogWriterStrategy> strategy) : writeStrategy(std::move(strategy)) {}

bool LogWriter::append(std::string_view record) {
    // Frame the payload with a 4-byte little-endian length prefix so that
    // readers can reconstruct record boundaries without scanning for delimiters.
    const std::uint32_t length = static_cast<std::uint32_t>(record.size());
    std::array<char, 4> header{};
    std::memcpy(header.data(), &length, 4);

    const bool headerWritten = writeStrategy->write(header.data(), 4);
    const bool bodyWritten   = writeStrategy->write(record.data(), record.size());
    return headerWritten && bodyWritten;
}

}  // namespace anchordb
