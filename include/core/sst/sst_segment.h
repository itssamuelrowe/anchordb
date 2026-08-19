#pragma once

#include "bloom_filter/bloom_filter.strategy.h"
#include "sst/sst_compression.strategy.h"
#include "sst/sst_segment_write.strategy.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

/**
 * An immutable, sorted SST (Sorted String Table) segment stored on disk.
 *
 * On-disk layout (in order):
 *
 *   [ data block 0 ]
 *   [ data block 1 ]
 *   ...
 *   [ bloom filter block     ]
 *   [ prefix filter block    ]
 *   [ compression dict block ]
 *   [ stats block            ]
 *   [ metaindex block        ]
 *   [ index block            ]
 *   [ footer                 ]  <- fixed 62 bytes
 *
 * DATA BLOCK
 *   Records written in sorted key order:
 *     [4B keyLength][key bytes][4B valueLength][value bytes]
 *   Followed by a restart table at the end of each block:
 *     [8B restartOffset_0][8B restartOffset_1]...[4B restartCount]
 *   Every RESTART_INTERVAL-th record is a restart point (full key stored).
 *   The restart table enables binary search within a block.
 *
 * BLOOM FILTER BLOCK
 *   [4B hashCount][4B bitCount][N bytes: raw bit array]
 *   Guards point lookups — if mightContain returns false the data blocks
 *   are not read at all.
 *
 * PREFIX FILTER BLOCK
 *   [4B prefixLength][4B hashCount][4B bitCount][N bytes: raw bit array]
 *   Guards range queries — built from key prefixes of length prefixLength.
 *   If the queried prefix is absent the entire segment is skipped.
 *
 * COMPRESSION DICT BLOCK
 *   [1B codec: 0x00=none][4B dictionaryLength][dictionaryLength bytes]
 *   codec=0x00 means no compression; dictionaryLength will be 0.
 *
 * STATS BLOCK
 *   [4B minKeyLength][minKey bytes][4B maxKeyLength][maxKey bytes]
 *   Variable-length fields; used by the engine for compaction decisions.
 *
 * METAINDEX BLOCK
 *   One entry per optional metadata section:
 *     [4B keyLength][key bytes][8B sectionOffset][8B sectionSize]
 *   Keys: "bloom", "prefix", "dict", "stats"
 *
 * INDEX BLOCK
 *   One entry per data block:
 *     [4B lastKeyLength][lastKey bytes][8B blockOffset][8B blockSize]
 *
 * FOOTER (fixed 62 bytes, always at end of file)
 *   [1B versionMajor][1B versionMinor]
 *   [8B metaindexOffset][8B metaindexSize]
 *   [8B indexOffset][8B indexSize]
 *   [8B entryCount][8B tombstoneCount][8B createdAtUnixSeconds]
 *   [4B magic: 0xADB0CAFE]
 *
 * A tombstone (deletion marker) is a record whose value length is 0.
 */

namespace anchordb {

// Magic number encodes the author's birthday: Samuel Rowe, born May 19 1999
// (day=0x19, month=0x05, year=0x1999). His wife is Anu Monisha, whose
// birthdays are January 12th (celebrated) and April 5th (legal).
static constexpr std::uint32_t SST_MAGIC         = 0x19051999;
static constexpr std::uint8_t  SST_VERSION_MAJOR = 1;
static constexpr std::uint8_t  SST_VERSION_MINOR = 0;
static constexpr std::size_t   RESTART_INTERVAL  = 16;
static constexpr std::size_t   FOOTER_SIZE        = 62;
static constexpr std::size_t   DEFAULT_BLOCK_SIZE = 4 * 1024;  // 4 KiB
static constexpr std::size_t   PREFIX_FILTER_LEN  = 6;

// In-memory representation of the fixed-size footer.
struct SstFooter {
    std::uint8_t  versionMajor{SST_VERSION_MAJOR};
    std::uint8_t  versionMinor{SST_VERSION_MINOR};
    std::uint64_t metaindexOffset{0};
    std::uint64_t metaindexSize{0};
    std::uint64_t indexOffset{0};
    std::uint64_t indexSize{0};
    std::uint64_t entryCount{0};
    std::uint64_t tombstoneCount{0};
    std::uint64_t createdAtUnixSeconds{0};
    std::uint32_t magic{SST_MAGIC};
};

// One entry in the metaindex block.
struct SstMetaindexEntry {
    std::string   key;
    std::uint64_t offset{0};
    std::uint64_t size{0};
};

// One entry in the index block — one per data block.
struct SstIndexEntry {
    std::string   lastKey;
    std::uint64_t blockOffset{0};
    std::uint64_t blockSize{0};
};

class SstSegment {
public:
    /**
     * @param path              Identifier for this segment (used as the read path).
     * @param bloomFilter       Bloom filter used to guard point lookups.
     * @param sequenceNumber    Monotonically increasing; higher = newer.
     * @param writeStrategy     Destination for serialised bytes. Defaults to a
     *                          FileSegmentWriteStrategy writing to path.
     * @param compression       Compression codec applied to data blocks.
     *                          Defaults to NoCompressionStrategy.
     */
    SstSegment(std::string path,
               std::shared_ptr<BloomFilterStrategy> bloomFilter,
               std::size_t sequenceNumber,
               std::shared_ptr<SegmentWriteStrategy> writeStrategy = nullptr,
               std::shared_ptr<CompressionStrategy> compression    = nullptr);

    /**
     * Serialises entries into a contiguous in-memory buffer using the full
     * binary layout, then flushes the buffer through the write strategy in
     * one call.  Entries must be supplied in sorted key order.
     * Returns true on success.
     */
    bool write(const std::vector<std::pair<std::string, std::string>>& entries);

    /**
     * Looks up key using the in-memory index for O(log n) block location,
     * then reads only the relevant data block.
     * Returns nullopt if absent or deleted (tombstone).
     */
    std::optional<std::string> lookup(const std::string& key) const;

    /**
     * Reads all records from the segment in sorted order.
     * Used by the merger and range queries.
     */
    std::vector<std::pair<std::string, std::string>> readAll() const;

    /**
     * Returns true if any key with the given prefix might exist in this
     * segment. Uses the in-memory prefix filter for a fast bit-array check.
     */
    bool prefixMightExist(const std::string& prefix) const;

    const std::string& path() const { return filePath; }
    std::size_t sequenceNumber() const { return segmentSequenceNumber; }
    const std::shared_ptr<BloomFilterStrategy>& bloomFilter() const { return bloom; }
    const SstFooter& footer() const { return cachedFooter; }

    // Loads the footer and index block from disk. Called automatically by
    // lookup() and readAll(); exposed publicly so callers like the dump
    // command can access the footer without reading all records.
    bool loadIndex() const;

private:
    // Writes one data block worth of entries to buffer, appends a restart
    // table, and pushes an SstIndexEntry into indexCache.
    void writeDataBlock(std::vector<char>& buffer,
                        const std::vector<std::pair<std::string, std::string>>& entries,
                        std::size_t startIndex, std::size_t endIndex,
                        std::uint64_t blockStartOffset);

    // Reads the footer from an open file. Returns false if magic is wrong.
    static bool readFooter(std::FILE* file, SstFooter& output);

    // Reads the index block from an open file using the footer's index offset.
    static std::vector<SstIndexEntry> readIndexBlock(std::FILE* file, const SstFooter& footer);

    // Reads a single data block from file at the given offset into a buffer,
    // then parses records. When searchKey is non-empty, binary-searches the
    // restart table and returns at most one matching record. When searchKey is
    // empty, returns all records (used by readAll).
    static std::vector<std::pair<std::string, std::string>> readDataBlock(
        std::FILE* file, std::uint64_t blockOffset, std::uint64_t blockSize,
        const std::string& searchKey);

    std::string filePath;
    std::shared_ptr<BloomFilterStrategy> bloom;
    std::size_t segmentSequenceNumber;
    std::shared_ptr<SegmentWriteStrategy> writeStrategy;
    std::shared_ptr<CompressionStrategy> compression;

    // In-memory index loaded after write() or lazily on first lookup().
    // Each entry corresponds to one data block.
    mutable std::vector<SstIndexEntry> indexCache;
    mutable SstFooter cachedFooter;
    mutable bool indexLoaded{false};

    // Prefix filter bit array loaded into memory after write() or lazily.
    mutable std::vector<bool> prefixFilterBits;
    mutable std::uint32_t prefixFilterHashCount{0};
    mutable bool prefixFilterLoaded{false};

    bool loadPrefixFilter() const;
};

}  // namespace anchordb
