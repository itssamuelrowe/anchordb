#include "bloom_filter/standard_bloom_filter.h"
#include "bytes.h"
#include "sst/sst_segment.h"
#include "wal/wal_opcode.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

// ---------------------------------------------------------------------------
// Formatting helpers
// ---------------------------------------------------------------------------

static std::string padRight(const std::string& text, std::size_t width) {
    if (text.size() >= width) return text;
    return text + std::string(width - text.size(), ' ');
}

static std::string repeatChar(char character, std::size_t count) {
    return std::string(count, character);
}

static std::string formatUnixTimestamp(std::uint64_t unixSeconds) {
    const std::time_t time = static_cast<std::time_t>(unixSeconds);
    std::ostringstream stream;
    stream << std::put_time(std::gmtime(&time), "%Y-%m-%d %H:%M:%S UTC");
    return stream.str();
}

static std::string formatHex32(std::uint32_t value) {
    std::ostringstream stream;
    stream << "0x" << std::uppercase << std::hex << std::setfill('0')
           << std::setw(8) << value;
    return stream.str();
}

// ---------------------------------------------------------------------------
// File type detection
// ---------------------------------------------------------------------------

enum class AnchorFileType { SST, WAL, UNKNOWN };

// Returns true if the byte is a valid WAL opcode.
static bool isWalOpcode(std::uint8_t byte) {
    return byte == static_cast<std::uint8_t>(anchordb::WalOpcode::PUT) ||
           byte == static_cast<std::uint8_t>(anchordb::WalOpcode::DELETE);
}

// Probes the footer for the SST magic number. Falls back to WAL detection
// by scanning the first 64 bytes for a valid opcode followed by a plausible
// key length — this handles files that begin mid-frame after a truncation.
static AnchorFileType detectFileType(const std::string& path) {
    std::FILE* file = std::fopen(path.c_str(), "rb");
    if (!file) return AnchorFileType::UNKNOWN;

    // Check SST magic: it sits at offset FOOTER_SIZE - 4 from the end.
    if (std::fseek(file, -4, SEEK_END) == 0) {
        std::uint32_t magic = 0;
        if (std::fread(&magic, 4, 1, file) == 1 && magic == anchordb::SST_MAGIC) {
            std::fclose(file);
            return AnchorFileType::SST;
        }
    }

    // Check WAL: scan the first 64 bytes for a valid opcode byte followed by
    // a non-zero key length that fits within the remaining file size.
    std::rewind(file);
    if (std::fseek(file, 0, SEEK_END) == 0) {
        const long fileSize = std::ftell(file);
        std::rewind(file);

        char probe[64] = {};
        const std::size_t probeBytes = std::fread(probe, 1, sizeof(probe), file);

        for (std::size_t offset = 0; offset + 5 <= probeBytes; ++offset) {
            const auto opcode = static_cast<std::uint8_t>(probe[offset]);
            if (!isWalOpcode(opcode)) continue;

            std::uint32_t keyLength = 0;
            std::memcpy(&keyLength, probe + offset + 1, 4);
            if (keyLength == 0 || keyLength > static_cast<std::uint32_t>(fileSize)) continue;

            std::fclose(file);
            return AnchorFileType::WAL;
        }
    }

    std::fclose(file);
    return AnchorFileType::UNKNOWN;
}

// ---------------------------------------------------------------------------
// Help
// ---------------------------------------------------------------------------

static void printTopLevelUsage(const char* programName) {
    std::cerr << "Usage: " << programName << " <subcommand> [options]\n"
              << "\n"
              << "Subcommands:\n"
              << "  dump <file>   Print contents of an SST segment or WAL file\n"
              << "\n"
              << "Run '" << programName << " <subcommand> --help' for subcommand options.\n";
}

static void printDumpUsage(const char* programName) {
    std::cerr << "Usage: " << programName << " dump [options] <file>\n"
              << "\n"
              << "Options:\n"
              << "  --no-meta    Omit footer, metaindex, and index block sections (SST only)\n"
              << "  --help       Show this help message\n"
              << "\n"
              << "Accepts SST segment files and WAL files. File type is detected automatically.\n";
}

// ---------------------------------------------------------------------------
// dump subcommand
// ---------------------------------------------------------------------------

struct DumpOptions {
    std::string segmentPath;
    bool showMeta = true;
};

static DumpOptions parseDumpArgs(int argc, char* argv[], int startIndex) {
    DumpOptions options;

    for (int index = startIndex; index < argc; ++index) {
        const std::string flag = argv[index];

        if (flag == "--help") {
            printDumpUsage(argv[0]);
            std::exit(EXIT_SUCCESS);
        } else if (flag == "--no-meta") {
            options.showMeta = false;
        } else if (flag[0] == '-') {
            std::cerr << "Unknown option: " << flag << "\n";
            printDumpUsage(argv[0]);
            std::exit(EXIT_FAILURE);
        } else {
            if (!options.segmentPath.empty()) {
                std::cerr << "Unexpected argument: " << flag << "\n";
                printDumpUsage(argv[0]);
                std::exit(EXIT_FAILURE);
            }
            options.segmentPath = flag;
        }
    }

    if (options.segmentPath.empty()) {
        std::cerr << "Error: no file specified.\n";
        printDumpUsage(argv[0]);
        std::exit(EXIT_FAILURE);
    }

    return options;
}

// ---------------------------------------------------------------------------
// Shared record table printer
// ---------------------------------------------------------------------------

static void printRecordTable(
    const std::vector<std::pair<anchordb::ByteVector, anchordb::ByteVector>>& records) {

    auto bvToStr = [](const anchordb::ByteVector& v) {
        return std::string(reinterpret_cast<const char*>(v.data()), v.size());
    };

    static constexpr std::size_t INDEX_HEADER_WIDTH   = 1;
    static constexpr std::size_t OP_COLUMN_WIDTH      = 3;
    static constexpr std::size_t KEY_HEADER_WIDTH     = 3;
    static constexpr std::size_t VALUE_HEADER_WIDTH   = 5;
    static constexpr std::string_view TOMBSTONE_LABEL = "<tombstone>";

    std::size_t indexColumnWidth = std::to_string(records.size() - 1).size();
    indexColumnWidth = std::max(indexColumnWidth, INDEX_HEADER_WIDTH);

    std::size_t keyColumnWidth   = KEY_HEADER_WIDTH;
    std::size_t valueColumnWidth = VALUE_HEADER_WIDTH;
    for (const auto& [key, value] : records) {
        keyColumnWidth   = std::max(keyColumnWidth, key.size());
        valueColumnWidth = std::max(valueColumnWidth,
                                    value.empty() ? TOMBSTONE_LABEL.size() : value.size());
    }
    const std::string horizontalIndex = repeatChar('-', indexColumnWidth + 2);
    const std::string horizontalOp    = repeatChar('-', OP_COLUMN_WIDTH + 2);
    const std::string horizontalKey   = repeatChar('-', keyColumnWidth + 2);
    const std::string horizontalValue = repeatChar('-', valueColumnWidth + 2);
    const std::string border = "+" + horizontalIndex + "+" + horizontalOp +
                               "+" + horizontalKey   + "+" + horizontalValue + "+";

    auto printRow = [&](const std::string& indexCell, const std::string& opCell,
                        const std::string& keyCell,   const std::string& valueCell) {
        std::cout << "| " << padRight(indexCell, indexColumnWidth)
                  << " | " << padRight(opCell,   OP_COLUMN_WIDTH)
                  << " | " << padRight(keyCell,   keyColumnWidth)
                  << " | " << padRight(valueCell, valueColumnWidth)
                  << " |\n";
    };

    std::cout << "Records : " << records.size() << "\n\n";
    std::cout << border << "\n";
    printRow("#", "op", "key", "value");
    std::cout << border << "\n";

    for (std::size_t recordIndex = 0; recordIndex < records.size(); ++recordIndex) {
        const auto& [key, value] = records[recordIndex];
        const bool isTombstone   = value.empty();
        printRow(std::to_string(recordIndex),
                 isTombstone ? "DEL" : "PUT",
                 bvToStr(key),
                 isTombstone ? std::string(TOMBSTONE_LABEL) : bvToStr(value));
    }

    std::cout << border << "\n";
}

// ---------------------------------------------------------------------------
// SST dump
// ---------------------------------------------------------------------------

static int runDumpSst(const DumpOptions& options) {
    auto bloomFilter = std::make_shared<anchordb::StandardBloomFilter>(std::size_t{1}, std::size_t{1});
    anchordb::SstSegment segment(options.segmentPath, bloomFilter, 0);

    segment.loadIndex();
    const auto records             = segment.readAll();
    const anchordb::SstFooter& footer = segment.footer();

    std::cout << "File    : " << options.segmentPath << "\n";
    std::cout << "Type    : SST segment\n";

    if (options.showMeta) {
        std::cout << "\nFooter\n";
        std::cout << "  version         : "
                  << static_cast<int>(footer.versionMajor) << "."
                  << static_cast<int>(footer.versionMinor) << "\n";
        std::cout << "  magic           : " << formatHex32(footer.magic) << "\n";
        std::cout << "  entries         : " << footer.entryCount << "\n";
        std::cout << "  tombstones      : " << footer.tombstoneCount << "\n";
        std::cout << "  created         : " << formatUnixTimestamp(footer.createdAtUnixSeconds) << "\n";
        std::cout << "  metaindex       : offset=" << footer.metaindexOffset
                  << "  size=" << footer.metaindexSize << "\n";
        std::cout << "  index           : offset=" << footer.indexOffset
                  << "  size=" << footer.indexSize << "\n";
    }

    std::cout << "\n";

    if (records.empty()) {
        std::cout << "(no records)\n";
        return EXIT_SUCCESS;
    }

    printRecordTable(records);
    return EXIT_SUCCESS;
}

// ---------------------------------------------------------------------------
// WAL dump
// ---------------------------------------------------------------------------

static int runDumpWal(const DumpOptions& options) {
    std::FILE* file = std::fopen(options.segmentPath.c_str(), "rb");
    if (!file) {
        std::cerr << "Error: cannot open '" << options.segmentPath << "'.\n";
        return EXIT_FAILURE;
    }

    std::cout << "File    : " << options.segmentPath << "\n";
    std::cout << "Type    : WAL\n\n";

    // Slurp the whole file so we can scan without repeated seeks.
    std::fseek(file, 0, SEEK_END);
    const long fileSize = std::ftell(file);
    std::rewind(file);
    std::vector<char> data(static_cast<std::size_t>(fileSize));
    std::fread(data.data(), 1, data.size(), file);
    std::fclose(file);

    std::vector<std::pair<anchordb::ByteVector, anchordb::ByteVector>> records;

    // The WAL is written as [4B frameLength][1B opcode][4B keyLen][key][4B valueLen][value]
    // but after a truncation the file may start mid-frame. We scan for a valid
    // opcode byte and attempt to parse a full record from that position.
    std::size_t position = 0;
    while (position < data.size()) {
        const auto opcode = static_cast<std::uint8_t>(data[position]);
        if (!isWalOpcode(opcode)) { ++position; continue; }

        const char* cursor = data.data() + position + 1;
        const char* end    = data.data() + data.size();

        if (cursor + 4 > end) break;
        std::uint32_t keyLength = 0;
        std::memcpy(&keyLength, cursor, 4); cursor += 4;
        if (keyLength == 0 || cursor + keyLength > end) { ++position; continue; }
        anchordb::ByteVector key(reinterpret_cast<const std::byte*>(cursor),
                                 reinterpret_cast<const std::byte*>(cursor) + keyLength);
        cursor += keyLength;

        if (opcode == static_cast<std::uint8_t>(anchordb::WalOpcode::PUT)) {
            if (cursor + 4 > end) { ++position; continue; }
            std::uint32_t valueLength = 0;
            std::memcpy(&valueLength, cursor, 4); cursor += 4;
            if (cursor + valueLength > end) { ++position; continue; }
            anchordb::ByteVector value(reinterpret_cast<const std::byte*>(cursor),
                                      reinterpret_cast<const std::byte*>(cursor) + valueLength);
            records.emplace_back(std::move(key), std::move(value));
            position = static_cast<std::size_t>(cursor + valueLength - data.data()) + 4;
        } else {
            records.emplace_back(std::move(key), anchordb::ByteVector{});
            position = static_cast<std::size_t>(cursor - data.data()) + 4;
        }
    }

    if (records.empty()) {
        std::cout << "(no records)\n";
        return EXIT_SUCCESS;
    }

    printRecordTable(records);
    return EXIT_SUCCESS;
}

// ---------------------------------------------------------------------------
// dump dispatcher
// ---------------------------------------------------------------------------

static int runDump(const DumpOptions& options) {
    const AnchorFileType fileType = detectFileType(options.segmentPath);

    if (fileType == AnchorFileType::UNKNOWN) {
        std::cerr << "Error: '" << options.segmentPath
                  << "' is not a recognised AnchorDB file.\n";
        return EXIT_FAILURE;
    }

    if (fileType == AnchorFileType::WAL) return runDumpWal(options);
    return runDumpSst(options);
}

// ---------------------------------------------------------------------------
// Entry point
// ---------------------------------------------------------------------------

int main(int argc, char* argv[]) {
    if (argc < 2) {
        printTopLevelUsage(argv[0]);
        return EXIT_FAILURE;
    }

    const std::string subcommand = argv[1];

    if (subcommand == "--help" || subcommand == "-h") {
        printTopLevelUsage(argv[0]);
        return EXIT_SUCCESS;
    }

    if (subcommand == "dump") {
        return runDump(parseDumpArgs(argc, argv, 2));
    }

    std::cerr << "Unknown subcommand: " << subcommand << "\n";
    printTopLevelUsage(argv[0]);
    return EXIT_FAILURE;
}
