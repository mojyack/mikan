#include <cstring>

#include "romaji-table.hpp"
#include "romaji.hpp"

namespace mikan {
auto parse_romaji_unit(const std::string_view keys) -> std::optional<RomajiUnit> {
    // the shortest match, same as typing keys one by one
    auto found = (const RomajiKana*)nullptr;
    for(const auto& e : romaji_table) {
        if(keys.starts_with(e.romaji) && (found == nullptr || e.romaji.size() < found->romaji.size())) {
            found = &e;
        }
    }
    if(found != nullptr) {
        // separate sokuon from the following kana, to allow word boundaries between them
        if(std::string_view(found->kana).starts_with("っ") && found->romaji.size() >= 2 && found->romaji[0] == found->romaji[1]) {
            return RomajiUnit{1, "っ"};
        }
        return RomajiUnit{found->romaji.size() - (found->refill != nullptr ? std::strlen(found->refill) : 0), found->kana};
    }
    // lone n not followed by a letter
    if(keys.starts_with('n') && (keys.size() == 1 || !std::isalpha(keys[1]))) {
        return RomajiUnit{1, "ん"};
    }
    return std::nullopt;
}

auto keys_to_kana(const std::string_view keys, const std::string_view next) -> std::string {
    const auto all = std::string(keys) + std::string(next.substr(0, 4));
    auto       ret = std::string();
    for(auto pos = 0uz; pos < keys.size();) {
        if(const auto unit = parse_romaji_unit(std::string_view(all).substr(pos)); unit && pos + unit->length <= keys.size()) {
            ret += unit->kana;
            pos += unit->length;
        } else {
            ret += keys[pos];
            pos += 1;
        }
    }
    return ret;
}

auto unit_length(const std::string_view keys) -> size_t {
    const auto unit = parse_romaji_unit(keys);
    return unit ? unit->length : 1;
}

auto last_unit_length(std::string_view keys) -> size_t {
    auto last = 0uz;
    while(!keys.empty()) {
        last = unit_length(keys);
        keys = keys.substr(last);
    }
    return last;
}
} // namespace mikan
