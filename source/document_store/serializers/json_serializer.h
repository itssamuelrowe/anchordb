#pragma once

#include "document_store/serializer.strategy.h"

#include <cstring>

namespace docstore {

class JsonSerializer final : public SerializerStrategy {
public:
    std::vector<std::byte> serialize(const Json& doc) const override {
        const std::string s = doc.dump();
        std::vector<std::byte> buf(s.size());
        std::memcpy(buf.data(), s.data(), s.size());
        return buf;
    }

    Json deserialize(const std::byte* data, std::size_t size) const override {
        return Json::parse(reinterpret_cast<const char*>(data),
                           reinterpret_cast<const char*>(data) + size);
    }

    const char* extension() const override { return ".json"; }
};

}  // namespace docstore
