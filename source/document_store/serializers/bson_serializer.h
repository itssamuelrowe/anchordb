#pragma once

#include "document_store/serializer.strategy.h"

namespace docstore {

/**
 * BSON serializer backed by nlohmann::json's built-in BSON codec.
 *
 * nlohmann::json::to_bson / from_bson require the root value to be an object,
 * which is always the case for documents stored in DocumentStore.
 */
class BsonSerializer final : public SerializerStrategy {
public:
    std::vector<std::byte> serialize(const Json& doc) const override {
        const auto raw = Json::to_bson(doc);
        std::vector<std::byte> buf(raw.size());
        for (std::size_t i = 0; i < raw.size(); ++i)
            buf[i] = static_cast<std::byte>(raw[i]);
        return buf;
    }

    Json deserialize(const std::byte* data, std::size_t size) const override {
        std::vector<std::uint8_t> raw(size);
        for (std::size_t i = 0; i < size; ++i)
            raw[i] = static_cast<std::uint8_t>(data[i]);
        return Json::from_bson(raw);
    }

    const char* extension() const override { return ".bson"; }
};

}  // namespace docstore
