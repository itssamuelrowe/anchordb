#pragma once

#include <nlohmann/json.hpp>
#include <string>
#include <variant>
#include <vector>

namespace docstore {

using Json = nlohmann::json;

// ---------------------------------------------------------------------------
// Query — filter expression tree
//
// Build with the static factory methods, e.g.:
//
//   Query::eq("_id", "user:001")
//   Query::and_({ Query::gte("_id", "a"), Query::lte("_id", "z") })
//   Query::gt("age", 30)
// ---------------------------------------------------------------------------

class Query {
public:
    enum class Op {
        // Comparison
        Eq, Ne, Lt, Lte, Gt, Gte,
        // Membership
        In, Nin,
        // Element
        Exists,
        Type,
        // Logical
        And, Or, Nor, Not,
    };

    struct Node {
        Op                   op;
        std::string          field;   // empty for logical ops
        Json                 value;   // operand (scalar, array, or type string)
        std::vector<Query>   children; // for And/Or/Nor/Not
    };

    // --- Comparison ---
    static Query eq (std::string field, Json value);
    static Query ne (std::string field, Json value);
    static Query lt (std::string field, Json value);
    static Query lte(std::string field, Json value);
    static Query gt (std::string field, Json value);
    static Query gte(std::string field, Json value);

    // --- Membership ---
    static Query in (std::string field, std::vector<Json> values);
    static Query nin(std::string field, std::vector<Json> values);

    // --- Element ---
    static Query exists(std::string field, bool shouldExist = true);
    static Query type  (std::string field, std::string typeName);

    // --- Logical ---
    static Query and_(std::vector<Query> children);
    static Query or_ (std::vector<Query> children);
    static Query nor (std::vector<Query> children);
    static Query not_(Query child);

    const Node& node() const { return node_; }

private:
    explicit Query(Node n) : node_(std::move(n)) {}
    Node node_;

    friend Query makeLeaf(Op op, std::string field, Json value);
    friend Query makeLogical(Op op, std::vector<Query> children);
};

}  // namespace docstore
