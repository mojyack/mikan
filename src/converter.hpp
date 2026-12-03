#pragma once
#include <optional>

#include "dictionary.hpp"

namespace mikan {
struct Constraint {
    size_t                          begin; // byte offset
    size_t                          end;
    std::optional<std::string_view> surface; // nullopt: any surface, only the separation is preserved
};

struct Node {
    std::string_view raw; // typed keys
    std::string      surface;
    bool             known;   // false: unknown word
    bool             english; // surface is the typed keys
};

using Path = std::vector<Node>;

// keys: typed keys, romaji and english words
// english: sorted lowercase english words
// returns up to n_best paths with distinct surfaces, best first
auto convert(const Dictionary& dic, std::span<const std::string> english, std::string_view keys, std::span<const Constraint> constraints, size_t n_best) -> std::vector<Path>;
} // namespace mikan
