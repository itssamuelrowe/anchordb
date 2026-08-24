#include "sst/sst_merger.h"

#include <map>

namespace anchordb {

SstMerger::SstMerger(std::vector<std::shared_ptr<SstSegment>> inputSegments,
                     std::shared_ptr<SstSegment> outputSegment)
    : inputs(std::move(inputSegments)), output(std::move(outputSegment)) {}

bool SstMerger::merge() {
    std::map<ByteVector, ByteVector> merged;
    for (const auto& segment : inputs)
        for (auto& [key, value] : segment->readAll())
            merged[key] = std::move(value);

    std::vector<std::pair<ByteVector, ByteVector>> outputEntries;
    outputEntries.reserve(merged.size());
    for (auto& [key, value] : merged)
        if (!value.empty())
            outputEntries.emplace_back(key, std::move(value));

    return output->write(outputEntries);
}

}  // namespace anchordb
