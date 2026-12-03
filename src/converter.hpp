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
    std::string_view raw;
    std::string_view surface;
    bool             known; // false: unknown word, surface == raw
};

using Path = std::vector<Node>;

// returns up to n_best paths with distinct surfaces, best first
auto convert(const Dictionary& dic, std::string_view raw, std::span<const Constraint> constraints, size_t n_best) -> std::vector<Path>;
} // namespace mikan
