#include "sst/sst_merger.h"

#include <map>

namespace anchordb {

SstMerger::SstMerger(std::vector<std::shared_ptr<SstSegment>> inputSegments,
                     std::shared_ptr<SstSegment> outputSegment)
    : inputs(std::move(inputSegments)), output(std::move(outputSegment)) {}

bool SstMerger::merge() {
    // Sort-merge: read all input segments oldest-to-newest into a map so that
    // newer values overwrite older ones for the same key.
    std::map<std::string, std::string> merged;
    for (const auto& segment : inputs) {
        for (auto& [key, value] : segment->readAll()) {
            merged[key] = std::move(value);
        }
    }

    // Build the output entry list, dropping tombstones entirely. Since there
    // are no older segments left after compaction, a tombstone has no further
    // purpose and can be discarded.
    std::vector<std::pair<std::string, std::string>> outputEntries;
    outputEntries.reserve(merged.size());
    for (auto& [key, value] : merged) {
        if (!value.empty()) {
            outputEntries.emplace_back(key, std::move(value));
        }
    }

    return output->write(outputEntries);
}

}  // namespace anchordb
