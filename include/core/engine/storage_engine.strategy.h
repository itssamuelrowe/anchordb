#pragma once

#include "bytes.h"

#include <functional>
#include <optional>

/**
 * Pure interface for a key/value storage engine.  Keys and values are raw
 * byte sequences.  Implementations are free to choose any storage layout
 * (LSM-tree, B-tree, hash table, etc.) as long as they honour the semantics
 * described here.
 *
 * All methods are synchronous and single-threaded unless the implementation
 * documents otherwise.
 */

namespace anchordb {

struct StorageEngine {
    virtual ~StorageEngine() = default;

    /**
     * Inserts `value` under `id`.  If `id` already exists its value is
     * replaced.  Returns `true` on success.
     */
    virtual bool write(Bytes id, Bytes value) = 0;

    /**
     * Returns the value stored under `id`, or `std::nullopt` if the key does
     * not exist or was deleted.
     */
    virtual std::optional<ByteVector> read(Bytes id) const = 0;

    /**
     * Replaces the value stored under `id`.  Semantically identical to
     * `write`; provided as a distinct method so callers can express intent.
     * Returns `false` if `id` does not exist.
     */
    virtual bool update(Bytes id, Bytes value) = 0;

    /**
     * Marks `id` as deleted.  Subsequent `read` calls for this key return
     * `std::nullopt`.  Returns `true` on success.
     */
    virtual bool remove(Bytes id) = 0;

    /**
     * Calls `visitor` for every live key in [`startId`, `endId`] (both
     * inclusive) in ascending key order.  Deleted keys are not visited.
     */
    virtual void range(Bytes startId, Bytes endId,
                       const std::function<void(Bytes id, Bytes value)>& visitor) const = 0;
};

}  // namespace anchordb
