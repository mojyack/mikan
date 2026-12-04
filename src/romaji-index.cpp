#include "romaji-index.hpp"

namespace mikan {
auto RomajiIndex::search_by_nth_chara(const char chara, const size_t n, const RomajiKana** const exact) const -> std::vector<size_t> {
    auto r = std::vector<size_t>();
    for(auto i = 0uz; i < std::size(romaji_table); i += 1) {
        const auto& romaji = romaji_table[i].romaji;
        // the first character searches the whole table, others narrow the cache
        if((n != 0 && !std::ranges::contains(cache, i)) || romaji.size() <= n || romaji[n] != chara) {
            continue;
        }
        if(romaji.size() == n + 1) {
            *exact = &romaji_table[i];
            return r;
        }
        r.emplace_back(i);
    }
    return r;
}

auto RomajiIndex::filter(const std::string_view to_kana) -> FilterResult {
    if(to_kana.empty()) {
        return FilterResult::create<InvalidParam>();
    }

    const auto use_cache = !cache_source.empty() && to_kana.size() == cache_source.size() + 1 && to_kana.starts_with(cache_source);

    auto exact = (const RomajiKana*)nullptr;
    for(auto i = use_cache ? to_kana.size() - 1 : 0; i < to_kana.size(); i += 1) {
        cache = search_by_nth_chara(to_kana[i], i, &exact);
        if(exact != nullptr) {
            goto end;
        }
    }
    if(cache.size() == 0) {
        return FilterResult::create<EmptyCache>();
    }
    if(cache.size() == 1) {
        exact = &romaji_table[cache[0]];
    }
end:
    if(exact != nullptr) {
        cache_source.clear();
        return FilterResult::create<ExactOne>(exact);
    } else {
        cache_source = to_kana;
        return FilterResult::create<MultiResult>();
    }
}
} // namespace mikan
