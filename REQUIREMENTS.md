# MongoDB Operator Layer — Requirements

A query layer that exposes a subset of MongoDB-compatible operators on top of
the AnchorDB LSM-tree storage engine.  Values are stored as serialised JSON
documents.  The document `_id` field is the engine key.

---

## Constraints imposed by the storage engine

| Property | Detail |
|---|---|
| Key type | Arbitrary byte sequence; lexicographic ordering |
| Value type | Opaque byte sequence (JSON document serialised by the query layer) |
| Indexed dimension | Key only — no secondary indexes |
| Supported primitives | `write`, `read`, `update`, `remove`, `range(start, end)` |
| Prefix hint | `SstSegment::prefixMightExist` prunes SST segments before a scan |
| Concurrency | `ThreadSafeLSMTreeStorageEngine` — shared reads, exclusive writes |
| Durability | WAL (PUT / DEL opcodes) + SST flush + compaction |
| Compression | Pluggable `CompressionStrategy`; `None`, `Snappy`, `Zstd` built-in |

Any operator that requires field-level indexing, aggregation state, or
document structure beyond what the engine exposes must be implemented entirely
in the query layer (read-modify-write or full-scan).

---

## 1. Write operators

### REQ-W-01 `$set`
Map to `engine.write(id, serialise(doc))` or `engine.update(id, serialise(doc))`.
Merge the supplied fields into the existing document before writing.

### REQ-W-02 `$unset`
Read the document, remove the named fields, write back.
If the document does not exist the operation is a no-op.

### REQ-W-03 `$setOnInsert`
Check `engine.read(id)`.  Apply fields only when the result is `nullopt`
(i.e. the document does not yet exist), then call `engine.write`.

### REQ-W-04 `$rename`
Read the document, copy `oldField` to `newField`, delete `oldField`, write back.

### REQ-W-05 `$inc` / `$mul`
Read the document, apply the arithmetic to the target numeric field, write back.
The operation is not atomic at the engine level; callers must hold the
exclusive lock provided by `ThreadSafeLSMTreeStorageEngine`.

### REQ-W-06 `$min` / `$max`
Read the document, replace the field only if the new value is less than / greater
than the stored value, write back.

### REQ-W-07 `$currentDate`
Set the target field to the current UTC timestamp before calling `engine.write`.

---

## 2. Comparison operators (key-space)

These operators are efficient because they map directly to engine primitives.

### REQ-C-01 `$eq`
Map to `engine.read(id)`.  Returns the document or nothing.

### REQ-C-02 `$lt` / `$lte` / `$gt` / `$gte` (on `_id`)
Map to `engine.range(start, end, visitor)`.
- `{_id: {$lt: x}}` → `range("", x)`, exclude `x` in the visitor.
- `{_id: {$gt: x}}` → `range(x, MAX_KEY)`, exclude `x` in the visitor.
- `{_id: {$gte: x, $lte: y}}` → `range(x, y)`.

### REQ-C-03 `$in` (on `_id`)
Issue one `engine.read` per element in the array.  Collect non-null results.

### REQ-C-04 `$ne` / `$nin` (on `_id`)
Full scan via `range("", MAX_KEY)`, filter in the visitor.
Mark as **O(n)** in documentation.

---

## 3. Comparison operators (field-level, scan-based)

These require deserialising every document in the candidate set.  They are
always O(n) unless the caller narrows the key range first.

### REQ-C-05 `$eq` / `$ne` / `$lt` / `$lte` / `$gt` / `$gte` on non-`_id` fields
Full scan + in-memory predicate evaluation.

### REQ-C-06 `$in` / `$nin` on non-`_id` fields
Full scan + membership test against the supplied array.

---

## 4. Logical operators

### REQ-L-01 `$and`
Evaluate each sub-expression independently, intersect the result sets.
When all sub-expressions constrain `_id` ranges, intersect the ranges before
issuing any engine call to avoid redundant I/O.

### REQ-L-02 `$or`
Evaluate each sub-expression independently, union the result sets.
Deduplicate by `_id`.

### REQ-L-03 `$nor`
Compute the union of all sub-expression matches, then return documents
whose `_id` is not in that set (requires a full scan for the complement).

### REQ-L-04 `$not`
Invert the predicate of a single sub-expression.  Requires a full scan when
the sub-expression does not constrain `_id`.

---

## 5. Element operators

### REQ-E-01 `$exists: true`
`engine.read(id) != nullopt`.

### REQ-E-02 `$exists: false`
`engine.read(id) == nullopt`.

### REQ-E-03 `$type`
Deserialise the document, inspect the JSON type of the target field.
Full scan when applied without an `_id` constraint.

---

## 6. String / prefix operators

The SST prefix filter (`SstSegment::prefixMightExist`, `PREFIX_FILTER_LEN = 6`)
prunes segments before a scan, making prefix queries cheaper than arbitrary
field scans.

### REQ-S-01 `$regex` anchored at start (`/^prefix/`)
Call `prefixMightExist(prefix)` on each segment to skip non-matching segments,
then `range(prefix, prefix + MAX_SUFFIX)` to bound the scan.

### REQ-S-02 `$regex` unanchored
Full scan; the prefix filter cannot help.  Mark as **O(n)**.

---

## 7. Deletion

### REQ-D-01 `deleteOne` / `deleteMany`
Map to `engine.remove(id)` for each matched document.
`deleteOne` stops after the first match.

---

## 8. Aggregation (application-layer only)

No aggregation pipeline exists in the engine.  These must be implemented
entirely in the query layer over a full scan.

### REQ-A-01 `$count`
Increment a counter in the `range` visitor.

### REQ-A-02 `$group` with `$sum` / `$avg` / `$min` / `$max`
Accumulate values in a hash map keyed by the group-by field during a full scan.

### REQ-A-03 `$sort` on non-`_id` fields
Collect all matching documents into a vector, sort in memory.
`$sort` on `_id` is free — `range` already returns keys in ascending order.

### REQ-A-04 `$limit` / `$skip`
Apply as a counter in the `range` visitor.  `$limit` stops the visitor early.

### REQ-A-05 `$project`
Strip or include fields from each deserialised document before returning.

---

## 9. Operators explicitly out of scope

The following operators cannot be implemented without capabilities the engine
does not provide.  They are out of scope for this layer.

| Operator | Reason |
|---|---|
| `$lookup` | No join; no cross-collection scan |
| `$text` | No inverted index |
| `$near` / `$geoWithin` | No spatial index |
| `$push` / `$pop` / `$addToSet` / `$pull` | No native array mutation (read-modify-write is possible but not atomic without external locking) |
| `$elemMatch` | Requires array-aware field index |
| `$indexStats` / `$hint` | Single key-ordered index only |
| `$facet` | Requires multiple concurrent aggregation pipelines |
| `$graphLookup` | No graph traversal |

---

## 10. Non-functional requirements

### REQ-N-01 Thread safety
All query-layer operations that issue more than one engine call (read-modify-write,
multi-key `$in`, range + filter) must acquire the exclusive lock exposed by
`ThreadSafeLSMTreeStorageEngine` for the duration of the compound operation.

### REQ-N-02 Key encoding
`_id` values must be encoded such that lexicographic byte order matches the
natural sort order of the application's ID type (e.g. zero-padded integers,
ISO-8601 timestamps, UUIDs in canonical form).

### REQ-N-03 Tombstone transparency
The query layer must never surface a key whose engine value is an empty byte
sequence (tombstone).  `engine.read` already returns `nullopt` for tombstones;
the `range` visitor must apply the same check.

### REQ-N-04 Compaction
Periodic `engine.compact()` must be called from a background thread or
maintenance window to reclaim space from superseded values and tombstones.
The query layer must not issue reads or writes while compaction holds the
exclusive lock.

### REQ-N-05 WAL recovery
On startup the engine replays the WAL automatically.  The query layer has no
additional recovery responsibility.

### REQ-N-06 Compression
The query layer must pass a `CompressionStrategy` to `LsmEngineConfig::bloomFactory`
and `SstSegment` construction.  `NoCompressionStrategy` is the default;
`Snappy` or `Zstd` may be selected via configuration.
