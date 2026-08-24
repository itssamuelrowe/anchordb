#include "document_store/document_store.h"

#include "serializers/json_serializer.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <iomanip>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

namespace docstore {

// ---------------------------------------------------------------------------
// Query factory methods
// ---------------------------------------------------------------------------

Query makeLeaf(Query::Op op, std::string field, Json value) {
    return Query(Query::Node{op, std::move(field), std::move(value), {}});
}

Query makeLogical(Query::Op op, std::vector<Query> children) {
    return Query(Query::Node{op, {}, {}, std::move(children)});
}

Query Query::eq(std::string f, Json v) {
    return makeLeaf(Op::Eq, std::move(f), std::move(v));
}
Query Query::ne(std::string f, Json v) {
    return makeLeaf(Op::Ne, std::move(f), std::move(v));
}
Query Query::lt(std::string f, Json v) {
    return makeLeaf(Op::Lt, std::move(f), std::move(v));
}
Query Query::lte(std::string f, Json v) {
    return makeLeaf(Op::Lte, std::move(f), std::move(v));
}
Query Query::gt(std::string f, Json v) {
    return makeLeaf(Op::Gt, std::move(f), std::move(v));
}
Query Query::gte(std::string f, Json v) {
    return makeLeaf(Op::Gte, std::move(f), std::move(v));
}

Query Query::in(std::string f, std::vector<Json> values) {
    return Query(Query::Node{Op::In, std::move(f), Json(std::move(values)), {}});
}

Query Query::nin(std::string f, std::vector<Json> values) {
    return Query(Query::Node{Op::Nin, std::move(f), Json(std::move(values)), {}});
}

Query Query::exists(std::string f, bool shouldExist) {
    return Query(Query::Node{Op::Exists, std::move(f), Json(shouldExist), {}});
}

Query Query::type(std::string f, std::string typeName) {
    return Query(Query::Node{Op::Type, std::move(f), Json(std::move(typeName)), {}});
}

Query Query::and_(std::vector<Query> children) {
    return makeLogical(Op::And, std::move(children));
}

Query Query::or_(std::vector<Query> children) {
    return makeLogical(Op::Or, std::move(children));
}

Query Query::nor(std::vector<Query> children) {
    return makeLogical(Op::Nor, std::move(children));
}

Query Query::not_(Query child) {
    return makeLogical(Op::Not, {std::move(child)});
}

// ---------------------------------------------------------------------------
// Update factory methods
// ---------------------------------------------------------------------------

Update Update::set(Json fields) {
    return Update({{Op::Kind::Set, std::move(fields)}});
}
Update Update::unset(std::vector<std::string> fields) {
    Json obj = Json::object();
    for (auto& f : fields) {
        obj[f] = true;
    }
    return Update({{Op::Kind::Unset, std::move(obj)}});
}
Update Update::setOnInsert(Json fields) {
    return Update({{Op::Kind::SetOnInsert, std::move(fields)}});
}
Update Update::rename(Json fieldMap) {
    return Update({{Op::Kind::Rename, std::move(fieldMap)}});
}
Update Update::inc(Json fields) {
    return Update({{Op::Kind::Inc, std::move(fields)}});
}
Update Update::mul(Json fields) {
    return Update({{Op::Kind::Mul, std::move(fields)}});
}
Update Update::min(Json fields) {
    return Update({{Op::Kind::Min, std::move(fields)}});
}
Update Update::max(Json fields) {
    return Update({{Op::Kind::Max, std::move(fields)}});
}
Update Update::currentDate(std::vector<std::string> fields) {
    Json obj = Json::object();
    for (auto& f : fields) {
        obj[f] = true;
    }
    return Update({{Op::Kind::CurrentDate, std::move(obj)}});
}
Update Update::combine(std::vector<Update> updates) {
    std::vector<Op> ops;
    for (auto& u : updates) {
        for (auto& op : u.ops_) {
            ops.push_back(op);
        }
    }
    return Update(std::move(ops));
}

// ---------------------------------------------------------------------------
// AggregationPipeline stage builders
// ---------------------------------------------------------------------------

AggregationPipeline& AggregationPipeline::count(std::string outputField) {
    Stage s;
    s.kind  = Stage::Kind::Count;
    s.field = std::move(outputField);
    stages_.push_back(std::move(s));
    return *this;
}
AggregationPipeline& AggregationPipeline::group(std::string groupByField, std::string accumulator,
                                                std::string accumulatorField) {
    Stage s;
    s.kind             = Stage::Kind::Group;
    s.groupByField     = std::move(groupByField);
    s.accumulator      = std::move(accumulator);
    s.accumulatorField = std::move(accumulatorField);
    stages_.push_back(std::move(s));
    return *this;
}
AggregationPipeline& AggregationPipeline::sort(std::string field, bool ascending) {
    Stage s;
    s.kind      = Stage::Kind::Sort;
    s.field     = std::move(field);
    s.ascending = ascending;
    stages_.push_back(std::move(s));
    return *this;
}
AggregationPipeline& AggregationPipeline::limit(std::size_t n) {
    Stage s;
    s.kind = Stage::Kind::Limit;
    s.n    = n;
    stages_.push_back(std::move(s));
    return *this;
}
AggregationPipeline& AggregationPipeline::skip(std::size_t n) {
    Stage s;
    s.kind = Stage::Kind::Skip;
    s.n    = n;
    stages_.push_back(std::move(s));
    return *this;
}
AggregationPipeline& AggregationPipeline::project(std::vector<std::string> fields, bool exclude) {
    Stage s;
    s.kind          = Stage::Kind::Project;
    s.includeFields = std::move(fields);
    s.excludeMode   = exclude;
    stages_.push_back(std::move(s));
    return *this;
}

// ---------------------------------------------------------------------------
// DocumentStore — construction
// ---------------------------------------------------------------------------

const std::string DocumentStore::kMaxKey(8, '\xFF');

DocumentStore::DocumentStore(DocumentStoreConfig config) {
    const std::string walPath = config.dataDir + "/" + config.walFile;

    anchordb::LsmEngineConfig engineConfig;
    engineConfig.segmentSizeBytes = config.segmentSizeBytes;
    engineConfig.dataDir          = config.dataDir;
    engineConfig.memtableFactory  = [] {
        return std::make_unique<anchordb::SkipListMemtableStrategy>();
    };

    const std::size_t bloomElements = config.bloomExpectedElements;
    const double bloomFpr           = config.bloomFalsePositiveRate;
    engineConfig.bloomFactory       = [bloomElements, bloomFpr] {
        return std::make_shared<anchordb::StandardBloomFilter>(bloomElements, bloomFpr);
    };

    auto logStrategy = std::make_shared<anchordb::FileLogWriterStrategy>(walPath);
    auto wal         = std::make_shared<anchordb::FileWalStrategy>(logStrategy, walPath);

    engine_ = std::make_unique<anchordb::ThreadSafeLSMTreeStorageEngine>(std::move(engineConfig),
                                                                         std::move(wal));

    serializer_ =
        config.serializerFactory ? config.serializerFactory() : std::make_unique<JsonSerializer>();
}

// ---------------------------------------------------------------------------
// Byte conversion helpers
// ---------------------------------------------------------------------------

anchordb::Bytes DocumentStore::idToBytes(const std::string& id) {
    return anchordb::Bytes(reinterpret_cast<const std::byte*>(id.data()), id.size());
}

std::string DocumentStore::bytesToId(anchordb::Bytes b) {
    return std::string(reinterpret_cast<const char*>(b.data()), b.size());
}

std::vector<std::byte> DocumentStore::serialise(const Json& doc) const {
    return serializer_->serialize(doc);
}

Json DocumentStore::deserialise(anchordb::Bytes b) const {
    return serializer_->deserialize(b.data(), b.size());
}

// ---------------------------------------------------------------------------
// Predicate evaluation
// ---------------------------------------------------------------------------

static std::string jsonTypeName(const Json& v) {
    switch (v.type()) {
        case Json::value_t::null:
            return "null";
        case Json::value_t::boolean:
            return "bool";
        case Json::value_t::number_integer:
        case Json::value_t::number_unsigned:
        case Json::value_t::number_float:
            return "number";
        case Json::value_t::string:
            return "string";
        case Json::value_t::array:
            return "array";
        case Json::value_t::object:
            return "object";
        default:
            return "unknown";
    }
}

// Resolve a dot-notation field path from a document.
static const Json* resolveField(const Json& doc, const std::string& field) {
    const Json* cur = &doc;
    std::istringstream ss(field);
    std::string part;
    while (std::getline(ss, part, '.')) {
        if (!cur->is_object() || !cur->contains(part)) {
            return nullptr;
        }
        cur = &(*cur)[part];
    }
    return cur;
}

bool DocumentStore::matches(const Json& doc, const Query& query) {
    const auto& n = query.node();
    switch (n.op) {
        case Query::Op::Eq: {
            if (n.field == "_id") {
                return doc.value("_id", Json{}) == n.value;
            }
            const Json* v = resolveField(doc, n.field);
            return v && *v == n.value;
        }
        case Query::Op::Ne: {
            const Json* v = resolveField(doc, n.field);
            return !v || *v != n.value;
        }
        case Query::Op::Lt: {
            const Json* v = resolveField(doc, n.field);
            return v && *v < n.value;
        }
        case Query::Op::Lte: {
            const Json* v = resolveField(doc, n.field);
            return v && *v <= n.value;
        }
        case Query::Op::Gt: {
            const Json* v = resolveField(doc, n.field);
            return v && *v > n.value;
        }
        case Query::Op::Gte: {
            const Json* v = resolveField(doc, n.field);
            return v && *v >= n.value;
        }
        case Query::Op::In: {
            const Json* v = resolveField(doc, n.field);
            if (!v) {
                return false;
            }
            for (const auto& elem : n.value) {
                if (*v == elem) {
                    return true;
                }
            }
            return false;
        }
        case Query::Op::Nin: {
            const Json* v = resolveField(doc, n.field);
            if (!v) {
                return true;
            }
            for (const auto& elem : n.value) {
                if (*v == elem) {
                    return false;
                }
            }
            return true;
        }
        case Query::Op::Exists: {
            bool shouldExist = n.value.get<bool>();
            bool exists      = resolveField(doc, n.field) != nullptr;
            return exists == shouldExist;
        }
        case Query::Op::Type: {
            const Json* v = resolveField(doc, n.field);
            if (!v) {
                return false;
            }
            return jsonTypeName(*v) == n.value.get<std::string>();
        }
        case Query::Op::And: {
            for (const auto& child : n.children) {
                if (!matches(doc, child)) {
                    return false;
                }
            }
            return true;
        }
        case Query::Op::Or: {
            for (const auto& child : n.children) {
                if (matches(doc, child)) {
                    return true;
                }
            }
            return false;
        }
        case Query::Op::Nor: {
            for (const auto& child : n.children) {
                if (matches(doc, child)) {
                    return false;
                }
            }
            return true;
        }
        case Query::Op::Not:
            return !matches(doc, n.children.front());
    }
    return false;
}

// ---------------------------------------------------------------------------
// Scan helpers
// ---------------------------------------------------------------------------

std::vector<Json> DocumentStore::scan(const std::string& startId, const std::string& endId,
                                      const std::function<bool(const Json&)>& predicate) const {
    std::vector<Json> results;
    engine_->range(idToBytes(startId), idToBytes(endId),
                   [&](anchordb::Bytes /*key*/, anchordb::Bytes value) {
                       if (value.empty()) {
                           return;  // REQ-N-03: skip tombstones
                       }
                       Json doc = deserialise(value);
                       if (predicate(doc)) {
                           results.push_back(std::move(doc));
                       }
                   });
    return results;
}

std::vector<Json> DocumentStore::fullScan(const std::function<bool(const Json&)>& predicate) const {
    return scan("", kMaxKey, predicate);
}

// ---------------------------------------------------------------------------
// Key-range extraction from a Query (REQ-C-02)
//
// Returns {startId, endId, excludeStart, excludeEnd} when the query (or a
// sub-expression) constrains _id with range operators.  Returns nullopt when
// no _id range can be extracted (caller must fall back to a full scan).
// ---------------------------------------------------------------------------

struct IdRange {
    std::string start;
    std::string end;
    bool excludeStart{false};
    bool excludeEnd{false};
};

static std::optional<IdRange> extractIdRange(const Query& query) {
    const auto& n = query.node();
    if (n.field != "_id") {
        return std::nullopt;
    }
    if (!n.value.is_string()) {
        return std::nullopt;
    }
    const std::string val = n.value.get<std::string>();

    switch (n.op) {
        case Query::Op::Eq:
            return IdRange{val, val, false, false};
        case Query::Op::Lt:
            return IdRange{"", val, false, true};
        case Query::Op::Lte:
            return IdRange{"", val, false, false};
        case Query::Op::Gt:
            return IdRange{val, DocumentStore::kMaxKey, true, false};
        case Query::Op::Gte:
            return IdRange{val, DocumentStore::kMaxKey, false, false};
        default:
            return std::nullopt;
    }
}

// Intersect two ranges (both inclusive after exclude flags are applied).
static std::optional<IdRange> intersectRanges(const IdRange& a, const IdRange& b) {
    std::string start = a.start > b.start ? a.start : b.start;
    std::string end   = a.end < b.end ? a.end : b.end;
    if (start > end) {
        return std::nullopt;
    }
    bool exStart = (start == a.start) ? a.excludeStart : b.excludeStart;
    bool exEnd   = (end == a.end) ? a.excludeEnd : b.excludeEnd;
    return IdRange{start, end, exStart, exEnd};
}

// ---------------------------------------------------------------------------
// find() — query execution
// ---------------------------------------------------------------------------

std::vector<Json> DocumentStore::find(const Query& query) const {
    const auto& n = query.node();

    // --- REQ-C-01: exact _id lookup ---
    if (n.op == Query::Op::Eq && n.field == "_id" && n.value.is_string()) {
        auto result = findById(n.value.get<std::string>());
        if (result) {
            return {*result};
        }
        return {};
    }

    // --- REQ-C-03: $in on _id ---
    if (n.op == Query::Op::In && n.field == "_id") {
        std::vector<Json> results;
        for (const auto& elem : n.value) {
            if (!elem.is_string()) {
                continue;
            }
            auto doc = findById(elem.get<std::string>());
            if (doc) {
                results.push_back(*doc);
            }
        }
        return results;
    }

    // --- REQ-C-02: range operators on _id ---
    if (auto range = extractIdRange(query)) {
        const bool exStart = range->excludeStart;
        const bool exEnd   = range->excludeEnd;
        return scan(range->start, range->end, [&](const Json& doc) {
            const std::string id = doc.value("_id", std::string{});
            if (exStart && id == range->start) {
                return false;
            }
            if (exEnd && id == range->end) {
                return false;
            }
            return true;
        });
    }

    // --- REQ-L-01: $and — try to intersect _id ranges ---
    if (n.op == Query::Op::And) {
        std::optional<IdRange> combined;
        for (const auto& child : n.children) {
            auto r = extractIdRange(child);
            if (!r) {
                combined = std::nullopt;
                break;
            }
            combined = combined ? intersectRanges(*combined, *r) : r;
            if (!combined) {
                return {};
            }
        }
        if (combined) {
            const bool exStart = combined->excludeStart;
            const bool exEnd   = combined->excludeEnd;
            return scan(combined->start, combined->end, [&](const Json& doc) {
                const std::string id = doc.value("_id", std::string{});
                if (exStart && id == combined->start) {
                    return false;
                }
                if (exEnd && id == combined->end) {
                    return false;
                }
                return matches(doc, query);
            });
        }
        return fullScan([&](const Json& doc) { return matches(doc, query); });
    }

    // --- REQ-L-02: $or — union of sub-results ---
    if (n.op == Query::Op::Or) {
        std::unordered_map<std::string, Json> seen;
        for (const auto& child : n.children) {
            for (auto& doc : find(child)) {
                const std::string id = doc.value("_id", std::string{});
                seen.emplace(id, std::move(doc));
            }
        }
        std::vector<Json> results;
        results.reserve(seen.size());
        for (auto& [id, doc] : seen) {
            results.push_back(std::move(doc));
        }
        return results;
    }

    // --- REQ-L-03/04, REQ-C-04/05/06, REQ-E-03: full scan ---
    return fullScan([&](const Json& doc) { return matches(doc, query); });
}

std::vector<Json> DocumentStore::find(const Query& query,
                                      const AggregationPipeline& pipeline) const {
    return applyPipeline(find(query), pipeline);
}

// ---------------------------------------------------------------------------
// findById
// ---------------------------------------------------------------------------

std::optional<Json> DocumentStore::findById(const std::string& id) const {
    auto result = engine_->read(idToBytes(id));
    if (!result || result->empty()) {
        return std::nullopt;
    }
    return deserialise(anchordb::Bytes(*result));
}

// ---------------------------------------------------------------------------
// Write operators
// ---------------------------------------------------------------------------

bool DocumentStore::insertOrReplace(Json doc) {
    if (!doc.contains("_id")) {
        return false;
    }
    const std::string id = doc["_id"].get<std::string>();
    auto buf             = serialise(doc);
    return engine_->write(idToBytes(id), anchordb::Bytes(buf));
}

bool DocumentStore::readModifyWrite(const std::string& id,
                                    const std::function<void(Json&)>& modify) {
    auto existing = findById(id);
    Json doc      = existing ? *existing : Json::object();
    if (!existing) {
        doc["_id"] = id;
    }
    modify(doc);
    auto buf = serialise(doc);
    return engine_->write(idToBytes(id), anchordb::Bytes(buf));
}

bool DocumentStore::set(const std::string& id, Json fields) {
    return readModifyWrite(id, [&](Json& doc) {
        for (auto& [k, v] : fields.items()) {
            doc[k] = v;
        }
    });
}

bool DocumentStore::unset(const std::string& id, const std::vector<std::string>& fields) {
    auto existing = findById(id);
    if (!existing) {
        return true;  // no-op
    }
    Json doc = *existing;
    for (const auto& f : fields) {
        doc.erase(f);
    }
    auto buf = serialise(doc);
    return engine_->write(idToBytes(id), anchordb::Bytes(buf));
}

bool DocumentStore::setOnInsert(const std::string& id, Json fields) {
    if (findById(id)) {
        return true;  // already exists — no-op
    }
    Json doc   = fields;
    doc["_id"] = id;
    auto buf   = serialise(doc);
    return engine_->write(idToBytes(id), anchordb::Bytes(buf));
}

bool DocumentStore::rename(const std::string& id, const std::string& oldField,
                           const std::string& newField) {
    auto existing = findById(id);
    if (!existing) {
        return true;
    }
    Json doc = *existing;
    if (doc.contains(oldField)) {
        doc[newField] = doc[oldField];
        doc.erase(oldField);
    }
    auto buf = serialise(doc);
    return engine_->write(idToBytes(id), anchordb::Bytes(buf));
}

bool DocumentStore::inc(const std::string& id, const std::string& field, double delta) {
    return readModifyWrite(id, [&](Json& doc) {
        double current = doc.value(field, 0.0);
        doc[field]     = current + delta;
    });
}

bool DocumentStore::mul(const std::string& id, const std::string& field, double factor) {
    return readModifyWrite(id, [&](Json& doc) {
        double current = doc.value(field, 0.0);
        doc[field]     = current * factor;
    });
}

bool DocumentStore::min(const std::string& id, const std::string& field, Json value) {
    return readModifyWrite(id, [&](Json& doc) {
        if (!doc.contains(field) || value < doc[field]) {
            doc[field] = value;
        }
    });
}

bool DocumentStore::max(const std::string& id, const std::string& field, Json value) {
    return readModifyWrite(id, [&](Json& doc) {
        if (!doc.contains(field) || value > doc[field]) {
            doc[field] = value;
        }
    });
}

bool DocumentStore::currentDate(const std::string& id, const std::string& field) {
    const auto now      = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::ostringstream ss;
    ss << std::put_time(std::gmtime(&t), "%Y-%m-%dT%H:%M:%SZ");
    return readModifyWrite(id, [&](Json& doc) { doc[field] = ss.str(); });
}

bool DocumentStore::applyUpdate(const std::string& id, const Update& update) {
    // Check existence once up front for SetOnInsert.
    const bool exists = findById(id).has_value();

    return readModifyWrite(id, [&](Json& doc) {
        for (const auto& op : update.ops()) {
            switch (op.kind) {
                case Update::Op::Kind::Set:
                    for (auto& [k, v] : op.fields.items()) {
                        doc[k] = v;
                    }
                    break;
                case Update::Op::Kind::Unset:
                    for (auto& [k, v] : op.fields.items()) {
                        doc.erase(k);
                    }
                    break;
                case Update::Op::Kind::SetOnInsert:
                    if (!exists) {
                        for (auto& [k, v] : op.fields.items()) {
                            doc[k] = v;
                        }
                    }
                    break;
                case Update::Op::Kind::Rename:
                    for (auto& [oldF, newF] : op.fields.items()) {
                        if (doc.contains(oldF)) {
                            doc[newF.get<std::string>()] = doc[oldF];
                            doc.erase(oldF);
                        }
                    }
                    break;
                case Update::Op::Kind::Inc:
                    for (auto& [k, v] : op.fields.items()) {
                        doc[k] = doc.value(k, 0.0) + v.get<double>();
                    }
                    break;
                case Update::Op::Kind::Mul:
                    for (auto& [k, v] : op.fields.items()) {
                        doc[k] = doc.value(k, 0.0) * v.get<double>();
                    }
                    break;
                case Update::Op::Kind::Min:
                    for (auto& [k, v] : op.fields.items()) {
                        if (!doc.contains(k) || v < doc[k]) {
                            doc[k] = v;
                        }
                    }
                    break;
                case Update::Op::Kind::Max:
                    for (auto& [k, v] : op.fields.items()) {
                        if (!doc.contains(k) || v > doc[k]) {
                            doc[k] = v;
                        }
                    }
                    break;
                case Update::Op::Kind::CurrentDate: {
                    const auto now      = std::chrono::system_clock::now();
                    const std::time_t t = std::chrono::system_clock::to_time_t(now);
                    std::ostringstream ss;
                    ss << std::put_time(std::gmtime(&t), "%Y-%m-%dT%H:%M:%SZ");
                    for (auto& [k, v] : op.fields.items()) {
                        doc[k] = ss.str();
                    }
                    break;
                }
            }
        }
    });
}

// ---------------------------------------------------------------------------
// Deletion
// ---------------------------------------------------------------------------

bool DocumentStore::deleteOne(const std::string& id) {
    return engine_->remove(idToBytes(id));
}

std::size_t DocumentStore::deleteMany(const Query& query) {
    auto docs         = find(query);
    std::size_t count = 0;
    for (const auto& doc : docs) {
        const std::string id = doc.value("_id", std::string{});
        if (!id.empty() && engine_->remove(idToBytes(id))) {
            ++count;
        }
    }
    return count;
}

// ---------------------------------------------------------------------------
// Aggregation pipeline execution
// ---------------------------------------------------------------------------

std::vector<Json> DocumentStore::applyPipeline(std::vector<Json> docs,
                                               const AggregationPipeline& pipeline) {
    for (const auto& stage : pipeline.stages()) {
        switch (stage.kind) {
            case AggregationPipeline::Stage::Kind::Count: {
                Json result         = Json::object();
                result[stage.field] = docs.size();
                docs                = {result};
                break;
            }

            case AggregationPipeline::Stage::Kind::Group: {
                std::unordered_map<std::string, std::vector<double>> groups;
                for (const auto& doc : docs) {
                    const std::string key = doc.value(stage.groupByField, std::string{"null"});
                    double val            = 0.0;
                    if (doc.contains(stage.accumulatorField) &&
                        doc[stage.accumulatorField].is_number()) {
                        val = doc[stage.accumulatorField].get<double>();
                    }
                    groups[key].push_back(val);
                }
                docs.clear();
                for (auto& [key, vals] : groups) {
                    Json out   = Json::object();
                    out["_id"] = key;
                    if (stage.accumulator == "sum") {
                        out[stage.accumulator] = std::accumulate(vals.begin(), vals.end(), 0.0);
                    } else if (stage.accumulator == "avg") {
                        out[stage.accumulator] =
                            vals.empty()
                                ? 0.0
                                : std::accumulate(vals.begin(), vals.end(), 0.0) / vals.size();
                    } else if (stage.accumulator == "min") {
                        out[stage.accumulator] = *std::min_element(vals.begin(), vals.end());
                    } else if (stage.accumulator == "max") {
                        out[stage.accumulator] = *std::max_element(vals.begin(), vals.end());
                    }
                    docs.push_back(std::move(out));
                }
                break;
            }

            case AggregationPipeline::Stage::Kind::Sort: {
                const std::string& f = stage.field;
                const bool asc       = stage.ascending;
                std::stable_sort(docs.begin(), docs.end(), [&](const Json& a, const Json& b) {
                    const Json va = a.value(f, Json{});
                    const Json vb = b.value(f, Json{});
                    return asc ? va < vb : va > vb;
                });
                break;
            }

            case AggregationPipeline::Stage::Kind::Skip:
                if (stage.n >= docs.size()) {
                    docs.clear();
                } else {
                    docs.erase(docs.begin(), docs.begin() + static_cast<std::ptrdiff_t>(stage.n));
                }
                break;

            case AggregationPipeline::Stage::Kind::Limit:
                if (stage.n < docs.size()) {
                    docs.resize(stage.n);
                }
                break;

            case AggregationPipeline::Stage::Kind::Project: {
                for (auto& doc : docs) {
                    if (stage.excludeMode) {
                        for (const auto& f : stage.includeFields) {
                            doc.erase(f);
                        }
                    } else {
                        Json projected = Json::object();
                        for (const auto& f : stage.includeFields) {
                            if (doc.contains(f)) {
                                projected[f] = doc[f];
                            }
                        }
                        doc = std::move(projected);
                    }
                }
                break;
            }
        }
    }
    return docs;
}

std::vector<Json> DocumentStore::aggregate(const Query& query,
                                           const AggregationPipeline& pipeline) const {
    return applyPipeline(find(query), pipeline);
}

void DocumentStore::compact() {
    engine_->compact();
}

}  // namespace docstore
