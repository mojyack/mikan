#pragma once
#include <span>

#include "candidates.hpp"
#include "dictionary.hpp"

namespace mikan {
enum class ProtectionLevel {
    None,
    PreserveSeparation,
    PreserveTranslation,
};

struct Word : Candidates {
    // candidates[0]: always present, typed keys
    // candidates[1]: automatically converted text
    // candidates[2]...: per-word candidates
    std::vector<std::string> candidates;
    ProtectionLevel          protection = ProtectionLevel::None;
    bool                     english    = false; // automatically converted text is the typed keys

    auto get_data_size() const -> size_t override;
    auto get_labels() const -> std::vector<std::string> override;
    auto has_candidates() const -> bool;
    auto raw() -> std::string&;
    auto raw() const -> const std::string&;
    auto feature() -> std::string&;
    auto feature() const -> const std::string&;

    static auto from_dictionaries(std::span<const Dictionary* const> dicts, const Word& source, std::string_view reading) -> Word;
    static auto from_raw(std::string raw) -> Word;
};

using WordChain  = std::vector<Word>;
using WordChains = std::vector<WordChain>;

auto join_features(const WordChain& chain) -> std::string;
} // namespace mikan
