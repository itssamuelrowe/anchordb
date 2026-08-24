#include "sst/segment_navigator.h"

#include <map>

namespace anchordb {

SegmentNavigator::SegmentNavigator(std::vector<std::shared_ptr<SstSegment>> sstSegments)
    : segments(std::move(sstSegments)) {}

std::optional<ByteVector> SegmentNavigator::lookup(Bytes key) const {
    for (auto iterator = segments.rbegin(); iterator != segments.rend(); ++iterator) {
        auto result = (*iterator)->lookup(key);
        if (result.has_value())
            return result->empty() ? std::nullopt : result;
    }
    return std::nullopt;
}

void SegmentNavigator::range(
    Bytes startKey, Bytes endKey,
    const std::function<void(Bytes, Bytes)>& visitor) const {

    const ByteVector startVec(startKey.begin(), startKey.end());
    const ByteVector endVec(endKey.begin(), endKey.end());

    std::map<ByteVector, ByteVector> merged;
    for (const auto& segment : segments) {
        if (!segment->prefixMightExist(startKey)) continue;
        for (auto& [key, value] : segment->readAll())
            merged[key] = std::move(value);
    }

    for (auto it = merged.lower_bound(startVec);
         it != merged.end() && it->first <= endVec; ++it) {
        if (!it->second.empty())
            visitor(Bytes(it->first), Bytes(it->second));
    }
}

}  // namespace anchordb
