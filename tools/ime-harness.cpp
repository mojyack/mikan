// mikan-ime-harness: type strokes through the engine like the input method does, without fcitx
// usage: mikan-ime-harness < STROKES
//   STROKES: lines of typed keys. spaces are a part of the text.
//   the engine reads $HOME/.config/mikan/mikan.conf and dictionaries as the input method does.
#include <iostream>
#include <print>

#include "../src/engine.hpp"

auto main() -> int {
    using namespace mikan;
    auto share  = Share();
    auto engine = engine::Engine(share);
    for(auto line = std::string(); std::getline(std::cin, line);) {
        auto chain     = WordChain();
        auto committed = std::string();
        for(const auto c : line) {
            if(c == ' ' && chain.empty()) {
                committed += c;
            } else {
                committed += engine.append_key(chain, c, share.auto_commit_threshold);
            }
        }
        for(const auto& word : chain) {
            committed += word.feature();
        }
        std::println("{}", committed);
    }
    return 0;
}
