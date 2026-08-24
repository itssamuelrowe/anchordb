#include "bloom_filter/standard_bloom_filter.h"

#include <cmath>
#include <cstdint>
#include <string>

namespace anchordb {

StandardBloomFilter::StandardBloomFilter(std::size_t expectedElements, double falsePositiveRate) {
    const double naturalLog2 = std::log(2.0);
    const std::size_t bitCount =
        static_cast<std::size_t>(-static_cast<double>(expectedElements) *
                                 std::log(falsePositiveRate) / (naturalLog2 * naturalLog2));

    numberOfHashFunctions = static_cast<std::size_t>(
        static_cast<double>(bitCount) / static_cast<double>(expectedElements) * naturalLog2);
    numberOfHashFunctions = std::max(numberOfHashFunctions, std::size_t{1});

    bits.assign(bitCount, false);
}

StandardBloomFilter::StandardBloomFilter(std::size_t numberOfBits,
                                         std::size_t numberOfHashFunctionsParam)
    : bits(numberOfBits, false), numberOfHashFunctions(numberOfHashFunctionsParam) {}

void StandardBloomFilter::add(Bytes key) {
    for (std::size_t index = 0; index < numberOfHashFunctions; ++index)
        bits[hash(key, index) % bits.size()] = true;
}

bool StandardBloomFilter::mightContain(Bytes key) const {
    for (std::size_t index = 0; index < numberOfHashFunctions; ++index)
        if (!bits[hash(key, index) % bits.size()]) return false;
    return true;
}

void StandardBloomFilter::clear() {
    std::fill(bits.begin(), bits.end(), false);
}

std::size_t StandardBloomFilter::hash(Bytes key, std::size_t index) const {
    // FNV-1a over the raw bytes, then double-hash to simulate k hash functions.
    std::size_t primaryHash = std::size_t{14695981039346656037ULL};
    for (std::byte b : key) {
        primaryHash ^= static_cast<std::size_t>(b);
        primaryHash *= std::size_t{1099511628211ULL};
    }
    const std::size_t secondaryHash =
        primaryHash ^ (primaryHash >> 17) * std::size_t{0x9e3779b97f4a7c15ULL};
    return primaryHash + index * secondaryHash;
}

std::string StandardBloomFilter::hexDump() const {
    const std::size_t byteCount = (bits.size() + 7) / 8;
    std::string result;
    result.reserve(byteCount * 2);

    static constexpr char hexDigits[] = "0123456789ABCDEF";
    for (std::size_t byteIndex = 0; byteIndex < byteCount; ++byteIndex) {
        std::uint8_t byte = 0;
        for (std::size_t bitIndex = 0; bitIndex < 8; ++bitIndex) {
            const std::size_t globalBitIndex = byteIndex * 8 + bitIndex;
            if (globalBitIndex < bits.size() && bits[globalBitIndex])
                byte |= static_cast<std::uint8_t>(1u << bitIndex);
        }
        result += hexDigits[byte >> 4];
        result += hexDigits[byte & 0x0F];
    }
    return result;
}

}  // namespace anchordb
