# AnchorDB

A lightweight C++17 database utility library providing the core building blocks of an LSM-tree storage engine.

## Components

| Component | Header | Description |
|-----------|--------|-------------|
| `LogWriter` | `include/log_writer.h` | Append-only log with a pluggable write strategy |
| `Memtable` | `include/memtable.h` | In-memory KV store with capacity notifications |
| `BloomFilter` | `include/bloom_filter.h` | Probabilistic membership filter |
| Skip List | `include/skip_list_strategy.h` | Memtable strategy — probabilistic balanced structure |
| Red-Black Tree | `include/red_black_tree_strategy.h` | Memtable strategy — guaranteed O(log n) |
| Trie | `include/trie_strategy.h` | Memtable strategy — optimal for shared-prefix keys |

---

## Building

```bash
cmake -S . -B build
cmake --build build
```

The library is built as a static archive (`libanchordb.a`). Link it into your project with:

```cmake
add_subdirectory(anchordb)
target_link_libraries(your_target PRIVATE anchordbcore)
```

---

## Development setup

Install the git pre-commit hook to automatically format staged files with
`clang-format` before every commit:

```bash
cp scripts/hooks/pre-commit .git/hooks/pre-commit
chmod +x .git/hooks/pre-commit
```

Requires `clang-format` to be on your `PATH`. The hook is a no-op if it is not
found, so it will never block a commit on a machine without it installed.

---

## Log Writer

`LogWriter` frames each record with a 4-byte little-endian length prefix and delegates the actual I/O to a `WriteStrategy` — any callable matching `bool(const char*, std::size_t)`.

### Writing to a file

```cpp
#include "log_writer.h"
#include <cstdio>

// Open a file and wrap fwrite as the write strategy.
FILE* f = std::fopen("wal.log", "ab");
anchordb::LogWriter writer([f](const char* data, std::size_t len) {
    return std::fwrite(data, 1, len, f) == len;
});

writer.append("key1:value1");
writer.append("key2:value2");

std::fclose(f);
```

### Writing to an in-memory buffer (testing)

```cpp
std::vector<char> buf;
anchordb::LogWriter writer([&buf](const char* data, std::size_t len) {
    buf.insert(buf.end(), data, data + len);
    return true;
});

writer.append("hello");
```

---

## Memtable

`Memtable` wraps a `MemtableStrategy` and fires an `on_full` callback when the accumulated byte size reaches `max_bytes`. Three strategies are provided out of the box.

### Choosing a strategy

| Strategy | Best for |
|----------|----------|
| `SkipListStrategy` | General-purpose; good cache locality during iteration |
| `RedBlackTreeStrategy` | Workloads that require guaranteed worst-case latency |
| `TrieStrategy` | Keys with long shared prefixes (paths, namespaced keys) |

### Basic usage

```cpp
#include "memtable.h"
#include "skip_list_strategy.h"

constexpr std::size_t kMaxBytes = 4 * 1024 * 1024; // 4 MiB

anchordb::Memtable memtable(
    std::make_unique<anchordb::SkipListStrategy>(),
    kMaxBytes,
    [](const anchordb::Memtable& full) {
        // Flush `full` to disk here, then reset the memtable.
        std::puts("Memtable full — flushing to SSTable.");
    }
);

memtable.put("user:1", "Alice");
memtable.put("user:2", "Bob");

auto val = memtable.get("user:1"); // returns std::optional<std::string>{"Alice"}
memtable.remove("user:2");
```

### Iterating in sorted order

```cpp
auto it = memtable.get_iterator();
for (; it->valid(); it->next()) {
    std::cout << it->key() << " -> " << it->value() << '\n';
}
```

### Swapping strategies

```cpp
// Use a red-black tree instead — same API, no other changes needed.
anchordb::Memtable memtable(
    std::make_unique<anchordb::RedBlackTreeStrategy>(),
    kMaxBytes, on_full
);

// Or a trie for URL-prefixed keys.
anchordb::Memtable memtable(
    std::make_unique<anchordb::TrieStrategy>(),
    kMaxBytes, on_full
);
```

---

## Bloom Filter

`BloomFilter` answers "is this key probably in the set?" with no false negatives and a configurable false-positive rate.

### Automatic parameter sizing

```cpp
#include "bloom_filter.h"

// Sized for 1 000 000 elements at a 1 % false-positive rate.
anchordb::BloomFilter filter(1'000'000, 0.01);

filter.insert("user:1");
filter.insert("user:2");

filter.contains("user:1"); // true  (definitely present)
filter.contains("user:9"); // false (definitely absent) or true (false positive ~1 %)
```

### Manual parameter control

```cpp
// 8192 bits, 4 hash functions.
anchordb::BloomFilter filter(8192, 4);
```

### Typical LSM-tree usage pattern

```cpp
// Before a potentially expensive SSTable lookup, check the bloom filter.
if (!bloom.contains(key)) {
    return std::nullopt; // Key is definitely not in this SSTable — skip the I/O.
}
return sstable.lookup(key);
```

---

## Implementing a custom strategy

Subclass `anchordb::MemtableStrategy` and implement the six virtual methods:

```cpp
#include "memtable.h"

class MyStrategy : public anchordb::MemtableStrategy {
public:
    void put(std::string_view key, std::string_view value) override { /* ... */ }
    std::optional<std::string> get(std::string_view key) const override { /* ... */ }
    void remove(std::string_view key) override { /* ... */ }
    std::size_t size_bytes() const override { /* ... */ }
    std::unique_ptr<Iterator> make_iterator() const override { /* ... */ }
};
```

Pass it to `Memtable` the same way as the built-in strategies.

---

## License

MIT
