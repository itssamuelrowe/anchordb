#include "sst/sst_segment.h"

#include "bloom_filter/standard_bloom_filter.h"
#include "sst/strategies/file_segment_write.strategy.h"
#include "sst/strategies/no_compression.strategy.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace anchordb {

// ---------------------------------------------------------------------------
// Buffer helpers — append typed values into a std::vector<char>
// ---------------------------------------------------------------------------

static void bufferUint8(std::vector<char>& buffer, std::uint8_t value) {
    buffer.push_back(static_cast<char>(value));
}

static void bufferUint32(std::vector<char>& buffer, std::uint32_t value) {
    buffer.insert(buffer.end(),
                  reinterpret_cast<const char*>(&value),
                  reinterpret_cast<const char*>(&value) + 4);
}

static void bufferUint64(std::vector<char>& buffer, std::uint64_t value) {
    buffer.insert(buffer.end(),
                  reinterpret_cast<const char*>(&value),
                  reinterpret_cast<const char*>(&value) + 8);
}

static void bufferLengthPrefixedBytes(std::vector<char>& buffer, Bytes value) {
    bufferUint32(buffer, static_cast<std::uint32_t>(value.size()));
    buffer.insert(buffer.end(),
                  reinterpret_cast<const char*>(value.data()),
                  reinterpret_cast<const char*>(value.data()) + value.size());
}

static std::uint64_t bufferCurrentOffset(const std::vector<char>& buffer) {
    return static_cast<std::uint64_t>(buffer.size());
}

// ---------------------------------------------------------------------------
// File helpers — read typed values from a FILE*
// ---------------------------------------------------------------------------

static bool readUint8(std::FILE* file, std::uint8_t& output) {
    return std::fread(&output, 1, 1, file) == 1;
}

static bool readUint32(std::FILE* file, std::uint32_t& output) {
    return std::fread(&output, 4, 1, file) == 1;
}

static bool readUint64(std::FILE* file, std::uint64_t& output) {
    return std::fread(&output, 8, 1, file) == 1;
}

static bool readLengthPrefixedBytes(std::FILE* file, ByteVector& output) {
    std::uint32_t length = 0;
    if (!readUint32(file, length)) return false;
    output.resize(length);
    return length == 0 ||
           std::fread(reinterpret_cast<char*>(output.data()), 1, length, file) == length;
}

static std::uint64_t currentFileOffset(std::FILE* file) {
    return static_cast<std::uint64_t>(std::ftell(file));
}

// ---------------------------------------------------------------------------
// Prefix filter helpers
// ---------------------------------------------------------------------------

static std::size_t computePrefixHash(Bytes key, std::size_t index, std::size_t bitCount) {
    // FNV-1a primary hash over the key bytes.
    std::size_t primaryHash = std::size_t{14695981039346656037ULL};
    for (std::byte b : key) {
        primaryHash ^= static_cast<std::size_t>(b);
        primaryHash *= std::size_t{1099511628211ULL};
    }
    const std::size_t secondaryHash =
        primaryHash ^ (primaryHash >> 17) * std::size_t{0x9e3779b97f4a7c15ULL};
    return (primaryHash + index * secondaryHash) % bitCount;
}

static void addToPrefixFilter(std::vector<bool>& bits, std::uint32_t hashCount, Bytes key) {
    for (std::uint32_t index = 0; index < hashCount; ++index)
        bits[computePrefixHash(key, index, bits.size())] = true;
}

static bool prefixFilterMightContain(const std::vector<bool>& bits, std::uint32_t hashCount,
                                     Bytes key) {
    for (std::uint32_t index = 0; index < hashCount; ++index)
        if (!bits[computePrefixHash(key, index, bits.size())]) return false;
    return true;
}

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

SstSegment::SstSegment(std::string path,
                       std::shared_ptr<BloomFilterStrategy> bloomFilter,
                       std::size_t sequenceNumber,
                       std::shared_ptr<SegmentWriteStrategy> writeStrategyParam,
                       std::shared_ptr<CompressionStrategy> compressionParam)
    : filePath(std::move(path)),
      bloom(std::move(bloomFilter)),
      segmentSequenceNumber(sequenceNumber),
      writeStrategy(writeStrategyParam
                        ? std::move(writeStrategyParam)
                        : std::make_shared<FileSegmentWriteStrategy>(filePath)),
      compression(compressionParam
                      ? std::move(compressionParam)
                      : std::make_shared<NoCompressionStrategy>()) {}

// ---------------------------------------------------------------------------
// write()
// ---------------------------------------------------------------------------

void SstSegment::writeDataBlock(
    std::vector<char>& buffer,
    const std::vector<std::pair<ByteVector, ByteVector>>& entries,
    std::size_t startIndex, std::size_t endIndex,
    std::uint64_t blockStartOffset) {

    std::vector<std::uint64_t> restartOffsets;

    for (std::size_t index = startIndex; index < endIndex; ++index) {
        if ((index - startIndex) % RESTART_INTERVAL == 0)
            restartOffsets.push_back(bufferCurrentOffset(buffer) - blockStartOffset);

        bufferLengthPrefixedBytes(buffer, Bytes(entries[index].first));
        bufferLengthPrefixedBytes(buffer, Bytes(entries[index].second));
    }

    for (std::uint64_t restartOffset : restartOffsets)
        bufferUint64(buffer, restartOffset);

    bufferUint32(buffer, static_cast<std::uint32_t>(restartOffsets.size()));

    const std::uint64_t blockSize = bufferCurrentOffset(buffer) - blockStartOffset;
    indexCache.push_back({entries[endIndex - 1].first, blockStartOffset, blockSize});
}

bool SstSegment::write(const std::vector<std::pair<ByteVector, ByteVector>>& entries) {
    bloom->clear();
    indexCache.clear();
    prefixFilterBits.clear();
    indexLoaded        = false;
    prefixFilterLoaded = false;

    std::vector<char> buffer;

    // -----------------------------------------------------------------------
    // 1. Data blocks
    // -----------------------------------------------------------------------
    const std::size_t totalEntries = entries.size();
    std::size_t cursor = 0;
    while (cursor < totalEntries) {
        const std::uint64_t blockStartOffset = bufferCurrentOffset(buffer);
        const std::size_t   blockEndIndex    = std::min(cursor + DEFAULT_BLOCK_SIZE, totalEntries);
        writeDataBlock(buffer, entries, cursor, blockEndIndex, blockStartOffset);
        cursor = blockEndIndex;
    }

    // -----------------------------------------------------------------------
    // 2. Bloom filter block  [4B hashCount][4B bitCount][raw bit array]
    // -----------------------------------------------------------------------
    for (const auto& [key, value] : entries) bloom->add(Bytes(key));

    auto* concreteBloom = dynamic_cast<StandardBloomFilter*>(bloom.get());

    const std::uint64_t bloomBlockOffset = bufferCurrentOffset(buffer);
    const std::uint32_t bloomHashCount   = concreteBloom
        ? static_cast<std::uint32_t>(concreteBloom->numberOfHashes()) : 0;
    const std::uint32_t bloomBitCount    = concreteBloom
        ? static_cast<std::uint32_t>(concreteBloom->numberOfBits())   : 0;
    const std::size_t   bloomByteCount   = (bloomBitCount + 7) / 8;

    bufferUint32(buffer, bloomHashCount);
    bufferUint32(buffer, bloomBitCount);

    if (concreteBloom && bloomBitCount > 0) {
        const std::string hexDump = concreteBloom->hexDump();
        auto hexCharToNibble = [](char character) -> std::uint8_t {
            if (character >= '0' && character <= '9')
                return static_cast<std::uint8_t>(character - '0');
            return static_cast<std::uint8_t>(character - 'A' + 10);
        };
        for (std::size_t byteIndex = 0; byteIndex < bloomByteCount; ++byteIndex) {
            const std::uint8_t packedByte = static_cast<std::uint8_t>(
                (hexCharToNibble(hexDump[byteIndex * 2]) << 4) |
                 hexCharToNibble(hexDump[byteIndex * 2 + 1]));
            bufferUint8(buffer, packedByte);
        }
    }
    const std::uint64_t bloomBlockSize = bufferCurrentOffset(buffer) - bloomBlockOffset;

    // -----------------------------------------------------------------------
    // 3. Prefix filter block  [4B prefixLength][4B hashCount][4B bitCount][bits]
    // -----------------------------------------------------------------------
    const std::size_t   expectedPrefixCount = std::max(totalEntries, std::size_t{1});
    const double        ln2                 = 0.6931471805599453;
    const std::uint32_t prefixBitCount      = static_cast<std::uint32_t>(
        -static_cast<double>(expectedPrefixCount) * std::log(0.01) / (ln2 * ln2));
    const std::uint32_t prefixHashCount     = std::max(
        static_cast<std::uint32_t>(
            static_cast<double>(prefixBitCount) /
            static_cast<double>(expectedPrefixCount) * ln2),
        std::uint32_t{1});

    prefixFilterBits.assign(prefixBitCount, false);
    prefixFilterHashCount = prefixHashCount;

    for (const auto& [key, value] : entries) {
        if (key.size() >= PREFIX_FILTER_LEN)
            addToPrefixFilter(prefixFilterBits, prefixHashCount,
                              Bytes(key).subspan(0, PREFIX_FILTER_LEN));
    }

    const std::uint64_t prefixBlockOffset = bufferCurrentOffset(buffer);
    const std::size_t   prefixByteCount   = (prefixBitCount + 7) / 8;

    bufferUint32(buffer, static_cast<std::uint32_t>(PREFIX_FILTER_LEN));
    bufferUint32(buffer, prefixHashCount);
    bufferUint32(buffer, prefixBitCount);

    for (std::size_t byteIndex = 0; byteIndex < prefixByteCount; ++byteIndex) {
        std::uint8_t packedByte = 0;
        for (std::size_t bitPosition = 0; bitPosition < 8; ++bitPosition) {
            const std::size_t globalBitIndex = byteIndex * 8 + bitPosition;
            if (globalBitIndex < prefixFilterBits.size() && prefixFilterBits[globalBitIndex])
                packedByte |= static_cast<std::uint8_t>(1u << bitPosition);
        }
        bufferUint8(buffer, packedByte);
    }
    const std::uint64_t prefixBlockSize = bufferCurrentOffset(buffer) - prefixBlockOffset;

    // -----------------------------------------------------------------------
    // 4. Compression dict block  [1B codec][4B dictionaryLength]
    // -----------------------------------------------------------------------
    const std::uint64_t dictBlockOffset = bufferCurrentOffset(buffer);
    bufferUint8(buffer, static_cast<std::uint8_t>(compression->codec()));
    bufferUint32(buffer, 0);
    const std::uint64_t dictBlockSize = bufferCurrentOffset(buffer) - dictBlockOffset;

    // -----------------------------------------------------------------------
    // 5. Stats block  [4B minKeyLength][minKey][4B maxKeyLength][maxKey]
    // -----------------------------------------------------------------------
    const std::uint64_t statsBlockOffset = bufferCurrentOffset(buffer);
    const ByteVector emptyKey{};
    const Bytes minKey = entries.empty() ? Bytes(emptyKey) : Bytes(entries.front().first);
    const Bytes maxKey = entries.empty() ? Bytes(emptyKey) : Bytes(entries.back().first);
    bufferLengthPrefixedBytes(buffer, minKey);
    bufferLengthPrefixedBytes(buffer, maxKey);
    const std::uint64_t statsBlockSize = bufferCurrentOffset(buffer) - statsBlockOffset;

    // -----------------------------------------------------------------------
    // 6. Metaindex block
    // -----------------------------------------------------------------------
    const std::uint64_t metaindexBlockOffset = bufferCurrentOffset(buffer);

    auto bufferMetaindexEntry = [&](const char* sectionName,
                                    std::uint64_t sectionOffset,
                                    std::uint64_t sectionSize) {
        // Section names are ASCII string literals — safe to cast.
        const auto* nameBytes = reinterpret_cast<const std::byte*>(sectionName);
        bufferLengthPrefixedBytes(buffer, Bytes(nameBytes, std::strlen(sectionName)));
        bufferUint64(buffer, sectionOffset);
        bufferUint64(buffer, sectionSize);
    };

    bufferMetaindexEntry("bloom",  bloomBlockOffset,  bloomBlockSize);
    bufferMetaindexEntry("prefix", prefixBlockOffset, prefixBlockSize);
    bufferMetaindexEntry("dict",   dictBlockOffset,   dictBlockSize);
    bufferMetaindexEntry("stats",  statsBlockOffset,  statsBlockSize);

    const std::uint64_t metaindexBlockSize = bufferCurrentOffset(buffer) - metaindexBlockOffset;

    // -----------------------------------------------------------------------
    // 7. Index block
    // -----------------------------------------------------------------------
    const std::uint64_t indexBlockOffset = bufferCurrentOffset(buffer);
    for (const SstIndexEntry& entry : indexCache) {
        bufferLengthPrefixedBytes(buffer, Bytes(entry.lastKey));
        bufferUint64(buffer, entry.blockOffset);
        bufferUint64(buffer, entry.blockSize);
    }
    const std::uint64_t indexBlockSize = bufferCurrentOffset(buffer) - indexBlockOffset;

    // -----------------------------------------------------------------------
    // 8. Footer
    // -----------------------------------------------------------------------
    std::uint64_t tombstoneCount = 0;
    for (const auto& [key, value] : entries)
        if (value.empty()) ++tombstoneCount;

    const std::uint64_t unixSeconds = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count());

    cachedFooter.versionMajor         = SST_VERSION_MAJOR;
    cachedFooter.versionMinor         = SST_VERSION_MINOR;
    cachedFooter.metaindexOffset      = metaindexBlockOffset;
    cachedFooter.metaindexSize        = metaindexBlockSize;
    cachedFooter.indexOffset          = indexBlockOffset;
    cachedFooter.indexSize            = indexBlockSize;
    cachedFooter.entryCount           = static_cast<std::uint64_t>(totalEntries);
    cachedFooter.tombstoneCount       = tombstoneCount;
    cachedFooter.createdAtUnixSeconds = unixSeconds;
    cachedFooter.magic                = SST_MAGIC;

    bufferUint8(buffer,  cachedFooter.versionMajor);
    bufferUint8(buffer,  cachedFooter.versionMinor);
    bufferUint64(buffer, cachedFooter.metaindexOffset);
    bufferUint64(buffer, cachedFooter.metaindexSize);
    bufferUint64(buffer, cachedFooter.indexOffset);
    bufferUint64(buffer, cachedFooter.indexSize);
    bufferUint64(buffer, cachedFooter.entryCount);
    bufferUint64(buffer, cachedFooter.tombstoneCount);
    bufferUint64(buffer, cachedFooter.createdAtUnixSeconds);
    bufferUint32(buffer, cachedFooter.magic);

    const bool success = writeStrategy->write(buffer.data(), buffer.size());

    if (success) {
        indexLoaded        = true;
        prefixFilterLoaded = true;
    }

    return success;
}

// ---------------------------------------------------------------------------
// readFooter / readIndexBlock / readDataBlock
// ---------------------------------------------------------------------------

bool SstSegment::readFooter(std::FILE* file, SstFooter& output) {
    if (std::fseek(file, -static_cast<long>(FOOTER_SIZE), SEEK_END) != 0) return false;

    if (!readUint8(file,  output.versionMajor))         return false;
    if (!readUint8(file,  output.versionMinor))         return false;
    if (!readUint64(file, output.metaindexOffset))      return false;
    if (!readUint64(file, output.metaindexSize))        return false;
    if (!readUint64(file, output.indexOffset))          return false;
    if (!readUint64(file, output.indexSize))            return false;
    if (!readUint64(file, output.entryCount))           return false;
    if (!readUint64(file, output.tombstoneCount))       return false;
    if (!readUint64(file, output.createdAtUnixSeconds)) return false;
    if (!readUint32(file, output.magic))                return false;

    return output.magic == SST_MAGIC;
}

std::vector<SstIndexEntry> SstSegment::readIndexBlock(std::FILE* file, const SstFooter& footer) {
    std::vector<SstIndexEntry> entries;
    if (std::fseek(file, static_cast<long>(footer.indexOffset), SEEK_SET) != 0) return entries;

    const std::uint64_t blockEnd = footer.indexOffset + footer.indexSize;
    while (currentFileOffset(file) < blockEnd) {
        SstIndexEntry entry;
        if (!readLengthPrefixedBytes(file, entry.lastKey)) break;
        if (!readUint64(file, entry.blockOffset))          break;
        if (!readUint64(file, entry.blockSize))            break;
        entries.push_back(std::move(entry));
    }
    return entries;
}

std::vector<std::pair<ByteVector, ByteVector>> SstSegment::readDataBlock(
    std::FILE* file, std::uint64_t blockOffset, std::uint64_t blockSize, Bytes searchKey) {

    std::vector<std::pair<ByteVector, ByteVector>> results;

    if (std::fseek(file, static_cast<long>(blockOffset), SEEK_SET) != 0) return results;

    std::vector<char> buffer(blockSize);
    if (std::fread(buffer.data(), 1, blockSize, file) != blockSize) return results;

    if (blockSize < 4) return results;

    std::uint32_t restartCount = 0;
    std::memcpy(&restartCount, buffer.data() + blockSize - 4, 4);

    const std::size_t restartTableSize = restartCount * 8 + 4;
    if (blockSize < restartTableSize) return results;
    const std::size_t recordDataEnd = blockSize - restartTableSize;

    std::vector<std::uint64_t> restartOffsets(restartCount);
    for (std::uint32_t i = 0; i < restartCount; ++i)
        std::memcpy(&restartOffsets[i], buffer.data() + recordDataEnd + i * 8, 8);

    auto readRecord = [&](std::size_t& position)
        -> std::optional<std::pair<ByteVector, ByteVector>> {
        if (position + 4 > recordDataEnd) return std::nullopt;
        std::uint32_t keyLength = 0;
        std::memcpy(&keyLength, buffer.data() + position, 4); position += 4;
        if (position + keyLength > recordDataEnd) return std::nullopt;
        ByteVector key(reinterpret_cast<const std::byte*>(buffer.data() + position),
                       reinterpret_cast<const std::byte*>(buffer.data() + position) + keyLength);
        position += keyLength;

        if (position + 4 > recordDataEnd) return std::nullopt;
        std::uint32_t valueLength = 0;
        std::memcpy(&valueLength, buffer.data() + position, 4); position += 4;
        if (position + valueLength > recordDataEnd) return std::nullopt;
        ByteVector value(reinterpret_cast<const std::byte*>(buffer.data() + position),
                         reinterpret_cast<const std::byte*>(buffer.data() + position) + valueLength);
        position += valueLength;
        return std::make_pair(std::move(key), std::move(value));
    };

    if (searchKey.empty()) {
        std::size_t position = 0;
        while (position < recordDataEnd) {
            auto record = readRecord(position);
            if (!record) break;
            results.push_back(std::move(*record));
        }
        return results;
    }

    auto keyAtRestartIndex = [&](std::uint32_t restartIndex) -> ByteVector {
        std::size_t position = static_cast<std::size_t>(restartOffsets[restartIndex]);
        if (position + 4 > recordDataEnd) return {};
        std::uint32_t keyLength = 0;
        std::memcpy(&keyLength, buffer.data() + position, 4);
        position += 4;
        if (position + keyLength > recordDataEnd) return {};
        return ByteVector(reinterpret_cast<const std::byte*>(buffer.data() + position),
                          reinterpret_cast<const std::byte*>(buffer.data() + position) + keyLength);
    };

    const ByteVector searchKeyVec(searchKey.begin(), searchKey.end());

    std::uint32_t low = 0, high = restartCount;
    while (low + 1 < high) {
        const std::uint32_t mid = low + (high - low) / 2;
        if (keyAtRestartIndex(mid) <= searchKeyVec) low = mid;
        else high = mid;
    }

    std::size_t position = static_cast<std::size_t>(restartOffsets[low]);
    while (position < recordDataEnd) {
        auto record = readRecord(position);
        if (!record) break;
        if (record->first == searchKeyVec) {
            results.push_back(std::move(*record));
            return results;
        }
        if (record->first > searchKeyVec) break;
    }
    return results;
}

// ---------------------------------------------------------------------------
// Lazy loaders
// ---------------------------------------------------------------------------

bool SstSegment::loadIndex() const {
    if (indexLoaded) return true;

    std::FILE* file = std::fopen(filePath.c_str(), "rb");
    if (!file) return false;

    SstFooter footer;
    if (!readFooter(file, footer)) { std::fclose(file); return false; }

    cachedFooter = footer;
    indexCache   = readIndexBlock(file, footer);
    std::fclose(file);
    indexLoaded = true;
    return true;
}

bool SstSegment::loadPrefixFilter() const {
    if (prefixFilterLoaded) return true;
    if (!loadIndex()) return false;

    std::FILE* file = std::fopen(filePath.c_str(), "rb");
    if (!file) return false;

    if (std::fseek(file, static_cast<long>(cachedFooter.metaindexOffset), SEEK_SET) != 0) {
        std::fclose(file);
        return false;
    }

    const std::uint64_t metaindexEnd    = cachedFooter.metaindexOffset + cachedFooter.metaindexSize;
    std::uint64_t       prefixOffset    = 0;
    std::uint64_t       prefixBlockSize = 0;
    bool                found           = false;

    // "prefix" as bytes for comparison
    static const ByteVector kPrefixKey = [] {
        const char* s = "prefix";
        return ByteVector(reinterpret_cast<const std::byte*>(s),
                          reinterpret_cast<const std::byte*>(s) + std::strlen(s));
    }();

    while (currentFileOffset(file) < metaindexEnd) {
        ByteVector    sectionName;
        std::uint64_t sectionOffset = 0;
        std::uint64_t sectionSize   = 0;
        if (!readLengthPrefixedBytes(file, sectionName) ||
            !readUint64(file, sectionOffset) ||
            !readUint64(file, sectionSize)) break;
        if (sectionName == kPrefixKey) {
            prefixOffset    = sectionOffset;
            prefixBlockSize = sectionSize;
            found           = true;
            break;
        }
    }

    if (!found || prefixBlockSize < 12) { std::fclose(file); return false; }

    if (std::fseek(file, static_cast<long>(prefixOffset), SEEK_SET) != 0) {
        std::fclose(file);
        return false;
    }

    std::uint32_t storedPrefixLength = 0;
    std::uint32_t hashCount          = 0;
    std::uint32_t bitCount           = 0;
    if (!readUint32(file, storedPrefixLength) ||
        !readUint32(file, hashCount)          ||
        !readUint32(file, bitCount)) {
        std::fclose(file);
        return false;
    }

    const std::size_t byteCount = (bitCount + 7) / 8;
    prefixFilterBits.assign(bitCount, false);
    prefixFilterHashCount = hashCount;

    for (std::size_t byteIndex = 0; byteIndex < byteCount; ++byteIndex) {
        std::uint8_t packedByte = 0;
        if (!readUint8(file, packedByte)) break;
        for (std::size_t bitPosition = 0; bitPosition < 8; ++bitPosition) {
            const std::size_t globalBitIndex = byteIndex * 8 + bitPosition;
            if (globalBitIndex < bitCount && (packedByte >> bitPosition) & 1)
                prefixFilterBits[globalBitIndex] = true;
        }
    }

    std::fclose(file);
    prefixFilterLoaded = true;
    return true;
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

std::optional<ByteVector> SstSegment::lookup(Bytes key) const {
    if (!bloom->mightContain(key)) return std::nullopt;
    if (!loadIndex()) return std::nullopt;

    const ByteVector keyVec(key.begin(), key.end());
    auto iterator = std::lower_bound(indexCache.begin(), indexCache.end(), keyVec,
                                     [](const SstIndexEntry& entry, const ByteVector& target) {
                                         return entry.lastKey < target;
                                     });
    if (iterator == indexCache.end()) return std::nullopt;

    std::FILE* file = std::fopen(filePath.c_str(), "rb");
    if (!file) return std::nullopt;

    auto records = readDataBlock(file, iterator->blockOffset, iterator->blockSize, key);
    std::fclose(file);

    if (records.empty()) return std::nullopt;
    return records.front().second.empty()
        ? std::nullopt
        : std::optional<ByteVector>{records.front().second};
}

std::vector<std::pair<ByteVector, ByteVector>> SstSegment::readAll() const {
    std::vector<std::pair<ByteVector, ByteVector>> output;
    if (!loadIndex()) return output;

    std::FILE* file = std::fopen(filePath.c_str(), "rb");
    if (!file) return output;

    for (const SstIndexEntry& entry : indexCache) {
        auto records = readDataBlock(file, entry.blockOffset, entry.blockSize, Bytes{});
        for (auto& record : records)
            output.push_back(std::move(record));
    }

    std::fclose(file);
    return output;
}

bool SstSegment::prefixMightExist(Bytes prefix) const {
    if (!loadPrefixFilter()) return true;
    if (prefix.size() < PREFIX_FILTER_LEN) return true;
    return prefixFilterMightContain(prefixFilterBits, prefixFilterHashCount,
                                    prefix.subspan(0, PREFIX_FILTER_LEN));
}

}  // namespace anchordb
