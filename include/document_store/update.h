#pragma once

#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace docstore {

using Json = nlohmann::json;

// ---------------------------------------------------------------------------
// Update — describes a set of field-level mutations to apply to a document.
//
// Build with the static factory methods, e.g.:
//
//   Update::set({{"name", "Alice"}, {"age", 30}})
//   Update::inc({{"score", 5}})
//   Update::unset({"tempField"})
// ---------------------------------------------------------------------------

class Update {
public:
    struct Op {
        enum class Kind {
            Set, Unset, SetOnInsert,
            Rename,
            Inc, Mul,
            Min, Max,
            CurrentDate,
        };

        Kind        kind;
        Json        fields;  // object: {field: value} or {field: newName} or {field: true}
    };

    static Update set          (Json fields);
    static Update unset        (std::vector<std::string> fields);
    static Update setOnInsert  (Json fields);
    static Update rename       (Json fieldMap);   // {"oldName": "newName", ...}
    static Update inc          (Json fields);
    static Update mul          (Json fields);
    static Update min          (Json fields);
    static Update max          (Json fields);
    static Update currentDate  (std::vector<std::string> fields);

    // Combine multiple operators into one update (applied in order).
    static Update combine(std::vector<Update> updates);

    const std::vector<Op>& ops() const { return ops_; }

private:
    explicit Update(std::vector<Op> ops) : ops_(std::move(ops)) {}
    std::vector<Op> ops_;
};

}  // namespace docstore
