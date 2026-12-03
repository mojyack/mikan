#pragma once
#include <optional>
#include <string>
#include <string_view>

namespace mikan {
struct RomajiUnit {
    size_t      length; // number of keys consumed
    const char* kana;
};

// parse a romaji unit at the beginning of keys
auto parse_romaji_unit(std::string_view keys) -> std::optional<RomajiUnit>;
// keys which are not romaji are kept as is
// next: keys following the keys, which affect the conversion of the last keys
auto keys_to_kana(std::string_view keys, std::string_view next = {}) -> std::string;
// length of the first unit of keys, keys which are not romaji are single key units
auto unit_length(std::string_view keys) -> size_t;
// length of the last unit of keys
auto last_unit_length(std::string_view keys) -> size_t;
} // namespace mikan
