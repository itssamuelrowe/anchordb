#include "sst/segment_navigator.h"

#include <map>

namespace anchordb {

SegmentNavigator::SegmentNavigator(std::vector<std::shared_ptr<SstSegment>> sstSegments)
    : segments(std::move(sstSegments)) {}

std::optional<std::string> SegmentNavigator::lookup(const std::string& key) const {
    // Walk from newest to oldest. The first segment that has a record for
    // `key` wins. An empty value means the key was deleted (tombstone).
    for (auto iterator = segments.rbegin(); iterator != segments.rend(); ++iterator) {
        auto result = (*iterator)->lookup(key);
        if (result.has_value()) {
            return result->empty() ? std::nullopt : result;
        }
    }
    return std::nullopt;
}

void SegmentNavigator::range(
    const std::string& startKey, const std::string& endKey,
    const std::function<void(const std::string&, const std::string&)>& visitor) const {
    // Merge all segments into a single map, applying the same newest-wins rule
    // used by `lookup`. Segments are iterated oldest-to-newest so that later
    // entries naturally overwrite earlier ones in the map.
    // The prefix filter is checked first: if the segment definitely contains
    // no keys with the startKey prefix, skip it entirely.
    std::map<std::string, std::string> merged;
    for (const auto& segment : segments) {
        if (!segment->prefixMightExist(startKey)) continue;
        for (auto& [key, value] : segment->readAll()) {
            merged[key] = std::move(value);
        }
    }

    // Visit every live key in the requested range.
    for (auto iterator = merged.lower_bound(startKey);
         iterator != merged.end() && iterator->first <= endKey; ++iterator) {
        if (!iterator->second.empty()) {
            visitor(iterator->first, iterator->second);
        }
    }
}

}  // namespace anchordb
