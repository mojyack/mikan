#include <algorithm>

#include "misc.hpp"
#include "word.hpp"

namespace mikan {
auto Word::get_data_size() const -> size_t {
    if(candidates.size() > 2) {
        return candidates.size() - 2;
    } else {
        return 1;
    }
}

auto Word::get_labels() const -> std::vector<std::string> {
    if(candidates.size() > 2) {
        auto labels = std::vector<std::string>();
        for(auto i = candidates.begin() + 2; i < candidates.end(); i += 1) {
            labels.emplace_back(*i);
        }
        return labels;
    } else {
        return {feature()};
    }
}

auto Word::has_candidates() const -> bool {
    return candidates.size() > 2;
}

auto Word::feature() -> std::string& {
    if(candidates.size() > 2) {
        return candidates[index + 2];
    } else if(candidates.size() > 1) {
        return candidates[1];
    } else {
        return candidates[0];
    }
}

auto Word::raw() -> std::string& {
    return candidates[0];
}
auto Word::raw() const -> const std::string& {
    return candidates[0];
}

auto Word::feature() const -> const std::string& {
    return ((Word*)this)->feature();
}

auto Word::from_raw(std::string raw) -> Word {
    auto word       = Word();
    word.candidates = {std::move(raw)};
    return word;
}

auto Word::from_dictionaries(const std::span<const Dictionary* const> dicts, const Word& source) -> Word {
    auto ret = Word();
    ret.candidates.emplace_back(source.candidates[0]);
    if(source.candidates.size() > 1) {
        ret.candidates.emplace_back(source.candidates[1]);
    }

    const auto& raw     = source.candidates[0];
    auto        entries = std::vector<Entry>();
    for(const auto dict : dicts) {
        entries.clear();
        dict->lookup(raw, entries);
        // same order as a sentence consisting of only this word
        const auto cost = [dict](const Entry& e) { return dict->connection(0, e.lid) + e.cost + dict->connection(e.rid, 0); };
        std::ranges::stable_sort(entries, {}, cost);
        for(const auto& e : entries) {
            emplace_unique(ret.candidates, std::string(e.surface));
        }
    }

    return ret;
}
} // namespace mikan
