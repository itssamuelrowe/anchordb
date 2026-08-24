#pragma once

#include "document_store/aggregation.h"
#include "document_store/query.h"
#include "document_store/serializer.strategy.h"
#include "document_store/update.h"

#include "bloom_filter/standard_bloom_filter.h"
#include "engine/thread_safe_lsm_tree_storage_engine.h"
#include "log_writer/strategies/file_log_writer.strategy.h"
#include "memtable/strategies/skip_list_memtable.strategy.h"
#include "sst/strategies/no_compression.strategy.h"
#include "wal/strategies/file_wal.strategy.h"

#include <nlohmann/json.hpp>

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace docstore {

// ---------------------------------------------------------------------------
// DocumentStoreConfig
// ---------------------------------------------------------------------------

struct DocumentStoreConfig {
    /** Directory where SST segment files and the WAL are written. */
    std::string dataDir = ".";

    /** WAL file name (relative to dataDir). */
    std::string walFile = "wal.log";

    /** Memtable flush threshold in bytes. */
    std::size_t segmentSizeBytes = 64 * 1024 * 1024;  // 64 MiB

    /** Bloom filter false-positive rate. */
    double bloomFalsePositiveRate = 0.01;

    /** Expected number of elements per bloom filter. */
    std::size_t bloomExpectedElements = 100'000;

    /**
     * Compression strategy factory.  Defaults to NoCompressionStrategy.
     * Replace with a Snappy or Zstd factory to enable compression.
     */
    std::function<std::shared_ptr<anchordb::CompressionStrategy>()> compressionFactory;

    /**
     * Serializer strategy factory.  Defaults to JsonSerializer.
     * Replace with a BsonSerializer factory to store documents as BSON.
     */
    std::function<std::unique_ptr<SerializerStrategy>()> serializerFactory;
};

// ---------------------------------------------------------------------------
// DocumentStore
// ---------------------------------------------------------------------------

/**
 * A MongoDB-compatible query layer on top of the AnchorDB LSM-tree engine.
 *
 * Documents are JSON objects.  The `_id` field is the engine key; all other
 * fields are stored in the serialised JSON value.
 *
 * Key ordering is lexicographic over the UTF-8 bytes of the `_id` string.
 * Callers must encode `_id` values so that lexicographic order matches the
 * intended sort order (zero-padded integers, ISO-8601 timestamps, etc.).
 */
class DocumentStore {
public:
    explicit DocumentStore(DocumentStoreConfig config);

    // -----------------------------------------------------------------------
    // Write operators
    // -----------------------------------------------------------------------

    /** REQ-W-01: Insert or replace a document.  `doc` must contain `_id`. */
    bool insertOrReplace(Json doc);

    /**
     * REQ-W-01: Merge `fields` into the document identified by `id`.
     * Creates the document if it does not exist.
     */
    bool set(const std::string& id, Json fields);

    /** REQ-W-02: Remove named fields from the document. No-op if absent. */
    bool unset(const std::string& id, const std::vector<std::string>& fields);

    /** REQ-W-03: Apply `fields` only when the document does not yet exist. */
    bool setOnInsert(const std::string& id, Json fields);

    /** REQ-W-04: Rename `oldField` to `newField` inside the document. */
    bool rename(const std::string& id, const std::string& oldField,
                const std::string& newField);

    /** REQ-W-05: Add `delta` to a numeric field (creates field if absent). */
    bool inc(const std::string& id, const std::string& field, double delta);

    /** REQ-W-05: Multiply a numeric field by `factor`. */
    bool mul(const std::string& id, const std::string& field, double factor);

    /** REQ-W-06: Replace field only if `value` < stored value. */
    bool min(const std::string& id, const std::string& field, Json value);

    /** REQ-W-06: Replace field only if `value` > stored value. */
    bool max(const std::string& id, const std::string& field, Json value);

    /** REQ-W-07: Set field to current UTC timestamp (ISO-8601 string). */
    bool currentDate(const std::string& id, const std::string& field);

    /**
     * Apply a structured `Update` object to the document identified by `id`.
     * All operators in the update are applied in order.
     */
    bool applyUpdate(const std::string& id, const Update& update);

    // -----------------------------------------------------------------------
    // Read operators
    // -----------------------------------------------------------------------

    /** REQ-C-01: Find a document by exact `_id`. */
    std::optional<Json> findById(const std::string& id) const;

    /**
     * Find all documents matching `query`.
     *
     * When the query constrains `_id` with range operators the engine's
     * `range` primitive is used directly.  All other predicates require a
     * full scan.
     */
    std::vector<Json> find(const Query& query) const;

    /** Convenience overload: find with an aggregation pipeline applied. */
    std::vector<Json> find(const Query& query,
                           const AggregationPipeline& pipeline) const;

    // -----------------------------------------------------------------------
    // Deletion
    // -----------------------------------------------------------------------

    /** REQ-D-01: Delete the document with the given `_id`. */
    bool deleteOne(const std::string& id);

    /**
     * REQ-D-01: Delete all documents matching `query`.
     * Returns the number of documents deleted.
     */
    std::size_t deleteMany(const Query& query);

    // -----------------------------------------------------------------------
    // Aggregation
    // -----------------------------------------------------------------------

    /**
     * Execute an aggregation pipeline over all documents matching `query`.
     * Returns the pipeline result set.
     */
    std::vector<Json> aggregate(const Query& query,
                                const AggregationPipeline& pipeline) const;

    // -----------------------------------------------------------------------
    // Maintenance
    // -----------------------------------------------------------------------

    /** Compact all SST segments into one. */
    void compact();

private:
    // Encode/decode between std::string id and anchordb::Bytes.
    static anchordb::Bytes   idToBytes(const std::string& id);
    static std::string       bytesToId(anchordb::Bytes b);
    static anchordb::Bytes   docToBytes(const Json& doc);
    static anchordb::Bytes   vecToBytes(const std::vector<std::byte>& v);

    std::vector<std::byte> serialise(const Json& doc) const;
    Json                   deserialise(anchordb::Bytes b) const;

    // Evaluate a Query predicate against a single document.
    static bool matches(const Json& doc, const Query& query);

    // Collect all documents in [startId, endId] that satisfy predicate.
    std::vector<Json> scan(const std::string& startId,
                           const std::string& endId,
                           const std::function<bool(const Json&)>& predicate) const;

    // Full collection scan (all documents).
    std::vector<Json> fullScan(const std::function<bool(const Json&)>& predicate) const;

    // Apply aggregation pipeline stages to a result set.
    static std::vector<Json> applyPipeline(std::vector<Json> docs,
                                           const AggregationPipeline& pipeline);

    // Read-modify-write helper: load doc, apply fn, write back.
    // Returns false if the document does not exist.
    bool readModifyWrite(const std::string& id,
                         const std::function<void(Json&)>& modify);

    std::unique_ptr<anchordb::ThreadSafeLSMTreeStorageEngine> engine_;
    std::unique_ptr<SerializerStrategy>                        serializer_;

public:
    // The maximum key used as the upper bound for open-ended range scans.
    // 0xFF repeated — sorts after all printable UTF-8 strings.
    static const std::string kMaxKey;
};

}  // namespace docstore
