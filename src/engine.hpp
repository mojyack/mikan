#pragma once
#include "share.hpp"
#include "word.hpp"

namespace mikan::engine {
struct FeatureConstriant {
    size_t      begin;
    size_t      end;
    const Word* word;
};

class Engine {
  private:
    Share&                   share;
    std::vector<std::string> user_dictionary_paths;

    auto parse_configuration_line(std::string_view line) -> bool;
    auto load_configuration() -> bool;

  public:
    auto reload_user_dictionary() -> bool;
    auto convert_wordchain(const WordChain& source, bool best_only, bool ignore_protection = false) const -> WordChains;
    // append a typed key to the chain and convert it
    // stable words at the head are removed and returned when the chain is longer than auto_commit_threshold
    auto append_key(WordChain& chain, char key, size_t auto_commit_threshold) const -> std::string;
    auto add_convert_definition(std::string_view raw, std::string_view converted) -> bool;
    auto remove_convert_definition(std::string_view raw) -> bool;

    Engine(Share& share);
};
} // namespace mikan::engine
