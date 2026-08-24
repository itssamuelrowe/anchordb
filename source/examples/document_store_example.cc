#include "document_store/document_store.h"

#include <cstdio>
#include <cstdlib>
#include <string>

using docstore::AggregationPipeline;
using docstore::DocumentStore;
using docstore::DocumentStoreConfig;
using docstore::Json;
using docstore::Query;
using docstore::Update;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static std::string paddedInt(int value, int width) {
    std::string s = std::to_string(value);
    while (static_cast<int>(s.size()) < width) s = "0" + s;
    return s;
}

static void printDoc(const Json& doc) {
    std::printf("  %s\n", doc.dump().c_str());
}

static void printDocs(const std::vector<Json>& docs) {
    if (docs.empty()) { std::puts("  (none)"); return; }
    for (const auto& doc : docs) printDoc(doc);
}

// ---------------------------------------------------------------------------
// Sections
// ---------------------------------------------------------------------------

static void sectionWriteOperators(DocumentStore& store) {
    std::puts("\n=== Write operators ===");

    // REQ-W-01 insertOrReplace
    store.insertOrReplace({{"_id", "user:001"}, {"name", "Alice"}, {"age", 30}, {"score", 100.0}});
    store.insertOrReplace({{"_id", "user:002"}, {"name", "Bob"},   {"age", 25}, {"score", 80.0}});
    store.insertOrReplace({{"_id", "user:003"}, {"name", "Carol"}, {"age", 35}, {"score", 90.0}});
    store.insertOrReplace({{"_id", "user:004"}, {"name", "Dave"},  {"age", 28}, {"score", 70.0}});
    store.insertOrReplace({{"_id", "user:005"}, {"name", "Eve"},   {"age", 22}, {"score", 95.0}});
    std::puts("  inserted 5 users");

    // REQ-W-01 $set — merge fields
    store.set("user:001", {{"email", "alice@example.com"}, {"verified", true}});
    std::printf("  $set user:001 -> %s\n", store.findById("user:001")->dump().c_str());

    // REQ-W-02 $unset
    store.unset("user:001", {"verified"});
    std::printf("  $unset verified -> %s\n", store.findById("user:001")->dump().c_str());

    // REQ-W-03 $setOnInsert — no-op because user:001 exists
    store.setOnInsert("user:001", {{"name", "SHOULD_NOT_APPEAR"}});
    std::printf("  $setOnInsert (existing) -> name=%s\n",
                store.findById("user:001")->value("name", std::string{}).c_str());

    // REQ-W-03 $setOnInsert — creates user:006
    store.setOnInsert("user:006", {{"name", "Frank"}, {"age", 40}, {"score", 60.0}});
    std::printf("  $setOnInsert (new) -> %s\n", store.findById("user:006")->dump().c_str());

    // REQ-W-04 $rename
    store.rename("user:002", "name", "fullName");
    std::printf("  $rename name->fullName -> %s\n", store.findById("user:002")->dump().c_str());
    store.rename("user:002", "fullName", "name");  // restore

    // REQ-W-05 $inc / $mul
    store.inc("user:001", "score", 10.0);
    std::printf("  $inc score +10 -> score=%s\n",
                store.findById("user:001")->value("score", Json{}).dump().c_str());

    store.mul("user:001", "score", 0.5);
    std::printf("  $mul score *0.5 -> score=%s\n",
                store.findById("user:001")->value("score", Json{}).dump().c_str());

    // REQ-W-06 $min / $max
    store.min("user:003", "score", Json(50.0));
    std::printf("  $min score 50 (was 90) -> score=%s\n",
                store.findById("user:003")->value("score", Json{}).dump().c_str());

    store.max("user:003", "score", Json(200.0));
    std::printf("  $max score 200 (was 50) -> score=%s\n",
                store.findById("user:003")->value("score", Json{}).dump().c_str());

    // REQ-W-07 $currentDate
    store.currentDate("user:001", "updatedAt");
    std::printf("  $currentDate updatedAt -> %s\n",
                store.findById("user:001")->value("updatedAt", std::string{}).c_str());

    // applyUpdate — combine multiple operators
    auto update = Update::combine({
        Update::set({{"status", "active"}}),
        Update::inc({{"score", 5.0}}),
    });
    store.applyUpdate("user:004", update);
    std::printf("  applyUpdate (set+inc) -> %s\n", store.findById("user:004")->dump().c_str());
}

static void sectionComparisonOnId(DocumentStore& store) {
    std::puts("\n=== Comparison operators on _id ===");

    // REQ-C-01 $eq
    std::puts("  $eq _id=user:002:");
    printDocs(store.find(Query::eq("_id", "user:002")));

    // REQ-C-02 $gte / $lte range
    std::puts("  $gte user:002 $lte user:004:");
    printDocs(store.find(Query::and_({
        Query::gte("_id", "user:002"),
        Query::lte("_id", "user:004"),
    })));

    // REQ-C-02 $lt
    std::puts("  $lt user:003:");
    printDocs(store.find(Query::lt("_id", "user:003")));

    // REQ-C-02 $gt
    std::puts("  $gt user:004:");
    printDocs(store.find(Query::gt("_id", "user:004")));

    // REQ-C-03 $in on _id
    std::puts("  $in [user:001, user:005]:");
    printDocs(store.find(Query::in("_id", {"user:001", "user:005"})));

    // REQ-C-04 $ne on _id (full scan)
    std::puts("  $ne user:001 (full scan):");
    printDocs(store.find(Query::ne("_id", "user:001")));
}

static void sectionFieldLevelComparisons(DocumentStore& store) {
    std::puts("\n=== Field-level comparisons (full scan) ===");

    // REQ-C-05 $gt on non-_id field
    std::puts("  age $gt 28:");
    printDocs(store.find(Query::gt("age", 28)));

    // REQ-C-06 $in on non-_id field
    std::puts("  name $in [Alice, Eve]:");
    printDocs(store.find(Query::in("name", {"Alice", "Eve"})));

    // REQ-C-06 $nin on non-_id field
    std::puts("  name $nin [Alice, Bob, Carol]:");
    printDocs(store.find(Query::nin("name", {"Alice", "Bob", "Carol"})));
}

static void sectionLogicalOperators(DocumentStore& store) {
    std::puts("\n=== Logical operators ===");

    // REQ-L-01 $and
    std::puts("  $and [age $gte 25, score $gte 80]:");
    printDocs(store.find(Query::and_({
        Query::gte("age", 25),
        Query::gte("score", 80.0),
    })));

    // REQ-L-02 $or
    std::puts("  $or [age $lt 25, score $gt 150]:");
    printDocs(store.find(Query::or_({
        Query::lt("age", 25),
        Query::gt("score", 150.0),
    })));

    // REQ-L-03 $nor
    std::puts("  $nor [age $lt 25, name $eq Bob]:");
    printDocs(store.find(Query::nor({
        Query::lt("age", 25),
        Query::eq("name", "Bob"),
    })));

    // REQ-L-04 $not
    std::puts("  $not (age $gt 28):");
    printDocs(store.find(Query::not_(Query::gt("age", 28))));
}

static void sectionElementOperators(DocumentStore& store) {
    std::puts("\n=== Element operators ===");

    // REQ-E-01 $exists: true
    std::puts("  email $exists true:");
    printDocs(store.find(Query::exists("email")));

    // REQ-E-02 $exists: false
    std::puts("  email $exists false:");
    printDocs(store.find(Query::exists("email", false)));

    // REQ-E-03 $type
    std::puts("  score $type number:");
    printDocs(store.find(Query::type("score", "number")));
}

static void sectionAggregation(DocumentStore& store) {
    std::puts("\n=== Aggregation pipeline ===");

    // Insert a larger dataset for aggregation
    const std::vector<std::string> depts = {"eng", "eng", "eng", "mkt", "mkt", "hr"};
    const std::vector<double>      salaries = {120, 95, 110, 80, 75, 60};
    for (int i = 0; i < 6; ++i) {
        store.insertOrReplace({
            {"_id",    "emp:" + paddedInt(i + 1, 3)},
            {"dept",   depts[i]},
            {"salary", salaries[i]},
        });
    }

    // REQ-A-01 $count
    std::puts("  $count all employees:");
    printDocs(store.aggregate(
        Query::and_({Query::gte("_id", "emp:"), Query::lt("_id", "emp;")}),
        AggregationPipeline{}.count("total")));

    // REQ-A-02 $group $sum
    std::puts("  $group by dept, $sum salary:");
    printDocs(store.aggregate(
        Query::and_({Query::gte("_id", "emp:"), Query::lt("_id", "emp;")}),
        AggregationPipeline{}.group("dept", "sum", "salary")));

    // REQ-A-02 $group $avg
    std::puts("  $group by dept, $avg salary:");
    printDocs(store.aggregate(
        Query::and_({Query::gte("_id", "emp:"), Query::lt("_id", "emp;")}),
        AggregationPipeline{}.group("dept", "avg", "salary")));

    // REQ-A-03 $sort on non-_id field
    std::puts("  all employees $sort salary desc:");
    printDocs(store.aggregate(
        Query::and_({Query::gte("_id", "emp:"), Query::lt("_id", "emp;")}),
        AggregationPipeline{}.sort("salary", false)));

    // REQ-A-04 $skip + $limit
    std::puts("  all employees $sort salary desc, $skip 1, $limit 2:");
    printDocs(store.aggregate(
        Query::and_({Query::gte("_id", "emp:"), Query::lt("_id", "emp;")}),
        AggregationPipeline{}.sort("salary", false).skip(1).limit(2)));

    // REQ-A-05 $project include
    std::puts("  all employees $project {dept, salary}:");
    printDocs(store.aggregate(
        Query::and_({Query::gte("_id", "emp:"), Query::lt("_id", "emp;")}),
        AggregationPipeline{}.project({"dept", "salary"})));
}

static void sectionDeletion(DocumentStore& store) {
    std::puts("\n=== Deletion ===");

    // REQ-D-01 deleteOne
    store.deleteOne("user:006");
    std::printf("  deleteOne user:006 -> %s\n",
                store.findById("user:006") ? "still exists" : "deleted");

    // REQ-D-01 deleteMany
    const std::size_t deleted = store.deleteMany(Query::lt("age", 26));
    std::printf("  deleteMany age $lt 26 -> %zu deleted\n", deleted);
}

// ---------------------------------------------------------------------------
// Entry point
// ---------------------------------------------------------------------------

int main() {
    DocumentStoreConfig config;
    config.dataDir        = "/tmp/anchordb_example";
    config.walFile        = "wal.log";
    config.segmentSizeBytes = 4 * 1024;  // small segments to exercise flushing

    // Clean up any leftover files from a previous run.
    std::system("rm -rf /tmp/anchordb_example && mkdir -p /tmp/anchordb_example");

    DocumentStore store(config);

    sectionWriteOperators(store);
    sectionComparisonOnId(store);
    sectionFieldLevelComparisons(store);
    sectionLogicalOperators(store);
    sectionElementOperators(store);
    sectionAggregation(store);
    sectionDeletion(store);

    std::puts("\ndone.");
    return EXIT_SUCCESS;
}
