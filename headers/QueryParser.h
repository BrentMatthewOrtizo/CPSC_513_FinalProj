#pragma once

#include "Query.h"

#include <stdexcept>
#include <string_view>

namespace pokedb {

class QueryParseError : public std::runtime_error {
public:
    QueryParseError(std::size_t offset, const std::string& reason);

    [[nodiscard]] std::size_t offset() const noexcept { return offset_; }

private:
    std::size_t offset_;
};

class QueryParser {
public:
    [[nodiscard]] static Query parse(std::string_view command);
};

} // namespace pokedb
