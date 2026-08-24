#pragma once

#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace docstore {

using Json = nlohmann::json;

// ---------------------------------------------------------------------------
// AggregationPipeline — a sequence of stages applied after the initial scan.
//
// Build by chaining stage methods, e.g.:
//
//   AggregationPipeline{}
//       .match(Query::gt("age", 18))
//       .sort("name")
//       .skip(10)
//       .limit(5)
//       .project({"name", "email"})
// ---------------------------------------------------------------------------

class Query;  // forward declaration

class AggregationPipeline {
public:
    struct Stage {
        enum class Kind {
            Count,
            Group,
            Sort,
            Limit,
            Skip,
            Project,
        };

        Kind                     kind;
        std::string              field;          // sort field, count output field
        bool                     ascending{true};
        std::size_t              n{0};           // limit / skip count
        std::vector<std::string> includeFields;  // project include list
        bool                     excludeMode{false}; // project exclude mode
        // Group accumulator
        std::string              groupByField;
        std::string              accumulator;    // "sum","avg","min","max"
        std::string              accumulatorField;
    };

    // $count — store the total document count in `outputField`.
    AggregationPipeline& count(std::string outputField = "count");

    // $group — group by `groupByField`, accumulate `accumulatorField`.
    // accumulator: "sum" | "avg" | "min" | "max"
    AggregationPipeline& group(std::string groupByField,
                               std::string accumulator,
                               std::string accumulatorField);

    // $sort — sort by `field`. Pass "_id" for free engine-order sort.
    AggregationPipeline& sort(std::string field, bool ascending = true);

    // $limit / $skip
    AggregationPipeline& limit(std::size_t n);
    AggregationPipeline& skip (std::size_t n);

    // $project — include or exclude named fields.
    AggregationPipeline& project(std::vector<std::string> fields, bool exclude = false);

    const std::vector<Stage>& stages() const { return stages_; }

private:
    std::vector<Stage> stages_;
};

}  // namespace docstore
