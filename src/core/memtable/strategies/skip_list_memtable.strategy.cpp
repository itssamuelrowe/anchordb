#include "memtable/strategies/skip_list_memtable.strategy.h"

namespace anchordb {

SkipListMemtableStrategy::SkipListMemtableStrategy()
    : head(std::make_unique<Node>(ByteVector{}, ByteVector{})),
      level(1),
      bytes(0),
      randomEngine(std::random_device{}()) {}

int SkipListMemtableStrategy::randomLevel() {
    std::uniform_real_distribution<double> distribution(0.0, 1.0);
    int newLevel = 1;
    while (distribution(randomEngine) < kProbability && newLevel < kMaxLevel)
        ++newLevel;
    return newLevel;
}

void SkipListMemtableStrategy::put(Bytes key, Bytes value) {
    std::array<Node*, kMaxLevel> update{};
    update.fill(head.get());

    Node* current = head.get();
    for (int currentLevel = level - 1; currentLevel >= 0; --currentLevel) {
        while (current->forward[currentLevel] &&
               current->forward[currentLevel]->key < ByteVector(key.begin(), key.end()))
            current = current->forward[currentLevel];
        update[currentLevel] = current;
    }

    Node* next = update[0]->forward[0];
    if (next && next->key == ByteVector(key.begin(), key.end())) {
        bytes -= next->value.size();
        next->value   = ByteVector(value.begin(), value.end());
        next->deleted = false;
        bytes += next->value.size();
        return;
    }

    const int newLevel = randomLevel();
    if (newLevel > level) {
        for (int currentLevel = level; currentLevel < newLevel; ++currentLevel)
            update[currentLevel] = head.get();
        level = newLevel;
    }

    auto* newNode = new Node(ByteVector(key.begin(), key.end()),
                             ByteVector(value.begin(), value.end()));
    for (int currentLevel = 0; currentLevel < newLevel; ++currentLevel) {
        newNode->forward[currentLevel]              = update[currentLevel]->forward[currentLevel];
        update[currentLevel]->forward[currentLevel] = newNode;
    }
    bytes += key.size() + value.size();
}

std::optional<ByteVector> SkipListMemtableStrategy::get(Bytes key) const {
    const ByteVector keyVec(key.begin(), key.end());
    const Node* current = head.get();
    for (int currentLevel = level - 1; currentLevel >= 0; --currentLevel)
        while (current->forward[currentLevel] && current->forward[currentLevel]->key < keyVec)
            current = current->forward[currentLevel];

    const Node* target = current->forward[0];
    if (target && target->key == keyVec && !target->deleted)
        return target->value;
    return std::nullopt;
}

void SkipListMemtableStrategy::remove(Bytes key) {
    const ByteVector keyVec(key.begin(), key.end());
    Node* current = head.get();
    for (int currentLevel = level - 1; currentLevel >= 0; --currentLevel)
        while (current->forward[currentLevel] && current->forward[currentLevel]->key < keyVec)
            current = current->forward[currentLevel];

    Node* target = current->forward[0];
    if (target && target->key == keyVec && !target->deleted) {
        target->deleted = true;
        bytes -= target->key.size() + target->value.size();
    }
}

std::size_t SkipListMemtableStrategy::sizeBytes() const {
    return bytes;
}

std::unique_ptr<MemtableStrategy::Iterator> SkipListMemtableStrategy::makeIterator() const {
    struct SkipListIterator : Iterator {
        explicit SkipListIterator(const Node* startNode) : current(startNode) {
            while (current && current->deleted)
                current = current->forward[0];
        }
        bool valid() const override { return current != nullptr; }
        void next() override {
            current = current->forward[0];
            while (current && current->deleted)
                current = current->forward[0];
        }
        Bytes key() const override { return Bytes(current->key); }
        Bytes value() const override { return Bytes(current->value); }
        const Node* current;
    };

    return std::make_unique<SkipListIterator>(head->forward[0]);
}

}  // namespace anchordb
