#pragma once

#include <cstddef>
#include <vector>

#include <nlohmann/json.hpp>

namespace docstore {

using Json = nlohmann::json;

class SerializerStrategy {
public:
    virtual ~SerializerStrategy() = default;

    virtual std::vector<std::byte> serialize(const Json& doc) const   = 0;
    virtual Json                   deserialize(const std::byte* data,
                                               std::size_t size) const = 0;

    /** File extension used when the serializer writes to disk (e.g. ".json"). */
    virtual const char* extension() const = 0;
};

}  // namespace docstore
