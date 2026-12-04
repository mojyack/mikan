#include <algorithm>
#include <deque>
#include <limits>
#include <queue>
#include <unordered_set>

#include "converter.hpp"
#include "romaji.hpp"

namespace mikan {
namespace {
// ponytail: hand tuned costs against mozc dictionary, check changes with tools/ime-harness.cpp
constexpr auto english_cost         = 6000;  // lowercase english word
constexpr auto english_upper_cost   = 1000;  // english word containing uppercase letters
constexpr auto english_unknown_cost = 1000;  // capitalized word not in the english dictionary, per key
constexpr auto english_space_bonus  = 3000;  // english word following space
constexpr auto hyphen_penalty       = 10000; // literal hyphen not between english words
constexpr auto english_min_length   = 4uz;   // shorter lowercase words are too ambiguous with romaji
constexpr auto max_word_units       = 32;
constexpr auto max_english_length   = 32uz;

enum class Kind : uint8_t {
    Japanese,
    English,
    Space,
    Hyphen, // literal hyphen, connects english words and digits like "Wi-Fi", "GPT-4"
    Digit,  // node beginning with a digit
    Other,
};

struct LatticeNode {
    size_t begin;
    size_t end;
    Entry  entry;
    bool   known;
    Kind   kind;
    int    best; // minimum cost from BOS to the end of this node
};

struct State {
    size_t node;
    int    cost; // cost from the beginning of this node to EOS
    size_t parent;
};

auto has_upper(const std::string_view str) -> bool {
    return std::ranges::any_of(str, [](const char c) { return std::isupper(c); });
}

auto extra_cost(const Kind prev, const Kind next) -> int {
    if(prev == Kind::Hyphen) {
        return next == Kind::English || next == Kind::Digit ? -english_space_bonus : hyphen_penalty;
    }
    if(next == Kind::Hyphen) {
        return prev == Kind::English || prev == Kind::Digit ? 0 : hyphen_penalty;
    }
    return prev == Kind::Space && next == Kind::English ? -english_space_bonus : 0;
}
} // namespace

auto convert(const Dictionary& dic, const std::span<const std::string> english, const std::string_view keys, const std::span<const Constraint> constraints, const size_t n_best) -> std::vector<Path> {
    const auto len = keys.size();

    // positions where no node may begin or end
    auto inside = std::vector<bool>(len + 1, false);
    // positions where a constrained node must begin
    auto forced = std::vector<const Constraint*>(len + 1, nullptr);
    for(const auto& c : constraints) {
        forced[c.begin] = &c;
        for(auto i = c.begin + 1; i < c.end; i += 1) {
            inside[i] = true;
        }
    }
    // whether a node over [begin, end) does not break constraints
    const auto can_span = [&](const size_t begin, const size_t end) {
        for(auto i = begin + 1; i < end; i += 1) {
            if(forced[i] != nullptr) {
                return false;
            }
        }
        return !inside[end];
    };
    const auto is_english_word = [&](const std::string_view span) {
        auto lower = std::string(span);
        std::ranges::transform(lower, lower.begin(), [](const char c) { return std::tolower(c); });
        return std::ranges::binary_search(english, lower);
    };

    // forward viterbi
    auto texts = std::deque<std::string>();                                  // storage of generated readings and surfaces
    auto nodes = std::vector<LatticeNode>{{0, 0, {}, true, Kind::Other, 0}}; // BOS
    auto ends  = std::vector<std::vector<size_t>>(len + 1);                  // nodes ending at the position
    ends[0].push_back(0);
    const auto add_node = [&](const size_t begin, const size_t end, const Entry& entry, const bool known, Kind kind) {
        if(kind != Kind::English && begin < end && std::isdigit(keys[begin])) {
            kind = Kind::Digit;
        }
        auto best = std::numeric_limits<int>::max();
        for(const auto prev : ends[begin]) {
            const auto& p = nodes[prev];
            best          = std::min(best, p.best + dic.connection(p.entry.rid, entry.lid) + entry.cost + extra_cost(p.kind, kind));
        }
        nodes.push_back({begin, end, entry, known, kind, best});
        return nodes.size() - 1;
    };
    const auto add_english = [&](const size_t begin, const size_t end, const int cost) {
        auto e    = dic.unknown();
        e.reading = e.surface = keys.substr(begin, end - begin);
        e.cost                = cost;
        ends[end].push_back(add_node(begin, end, e, true, Kind::English));
    };
    // known english words may be sahen nouns, like "postする"
    const auto add_english_word = [&](const size_t begin, const size_t end) {
        const auto cost = has_upper(keys.substr(begin, end - begin)) ? english_upper_cost : english_cost;
        add_english(begin, end, cost);
        if(const auto id = dic.sahen_id(); id != 0) {
            auto e = dic.unknown();
            e.lid = e.rid = id;
            e.reading = e.surface = keys.substr(begin, end - begin);
            e.cost                = cost;
            ends[end].push_back(add_node(begin, end, e, true, Kind::English));
        }
    };

    auto entries = std::vector<Entry>();
    for(auto pos = 0uz; pos < len; pos += 1) {
        if(inside[pos] || ends[pos].empty()) {
            continue;
        }
        if(const auto c = forced[pos]) {
            const auto  span    = keys.substr(pos, c->end - pos);
            const auto& reading = texts.emplace_back(keys_to_kana(span, keys.substr(c->end)));
            auto        found   = false;
            entries.clear();
            dic.lookup(reading, entries);
            for(const auto& e : entries) {
                if(!c->surface || e.surface == *c->surface) {
                    ends[c->end].push_back(add_node(pos, c->end, e, true, Kind::Japanese));
                    found = true;
                }
            }
            if((!c->surface || *c->surface == span) && is_english_word(span)) {
                add_english_word(pos, c->end);
                found = true;
            }
            if(!found) {
                auto e    = dic.unknown();
                e.reading = reading;
                e.surface = c->surface.value_or(reading);
                e.cost    = 0;
                ends[c->end].push_back(add_node(pos, c->end, e, c->surface.has_value(), c->surface == span ? Kind::English : Kind::Other));
            }
            continue;
        }

        auto found = false;

        // japanese words
        auto  end  = pos;
        auto& kana = texts.emplace_back();
        for(auto n = 0; n < max_word_units; n += 1) {
            const auto unit = parse_romaji_unit(keys.substr(end));
            if(!unit || !can_span(pos, end + unit->length)) {
                break;
            }
            end += unit->length;
            kana += unit->kana;
            entries.clear();
            dic.lookup(kana, entries);
            for(const auto& e : entries) {
                ends[end].push_back(add_node(pos, end, e, true, Kind::Japanese));
                found = true;
            }
        }

        // english words
        // lowercase words must not end in the middle of a romaji unit, like "puss|hu"
        auto unit_ends = std::vector<bool>(max_english_length + 1, false);
        auto parsed    = 0uz; // length of keys parsed as romaji
        while(parsed < max_english_length) {
            const auto unit = parse_romaji_unit(keys.substr(pos + parsed));
            if(!unit) {
                break;
            }
            parsed += unit->length;
            if(parsed <= max_english_length) {
                unit_ends[parsed] = true;
            }
        }
        for(auto end = pos + 1; end <= len && end - pos <= max_english_length && std::isalpha(keys[end - 1]) && can_span(pos, end); end += 1) {
            const auto span    = keys.substr(pos, end - pos);
            const auto upper   = has_upper(span);
            const auto aligned = upper || span.size() > parsed || unit_ends[span.size()];
            if((upper || span.size() >= english_min_length) && aligned && is_english_word(span)) {
                add_english_word(pos, end);
                found = true;
            } else if(std::isupper(keys[pos])) {
                // capitalized unknown word
                add_english(pos, end, english_unknown_cost * int(span.size()));
                found = true;
            }
        }

        if(keys[pos] == '-' && can_span(pos, pos + 1)) {
            auto e    = dic.unknown();
            e.reading = e.surface = keys.substr(pos, 1);
            e.cost                = 0;
            ends[pos + 1].push_back(add_node(pos, pos + 1, e, true, Kind::Hyphen));
        }

        if(!found) {
            // a romaji unit or a key
            auto       end  = pos + unit_length(keys.substr(pos));
            const auto kind = keys[pos] == ' ' ? Kind::Space : Kind::Other;
            if(!can_span(pos, end)) {
                end = pos + 1;
            }
            const auto& text = texts.emplace_back(keys_to_kana(keys.substr(pos, end - pos), keys.substr(end)));
            auto        e    = dic.unknown();
            e.reading = e.surface = text;
            ends[end].push_back(add_node(pos, end, e, false, kind));
        }
    }
    const auto eos = add_node(len, len, {}, true, Kind::Other);

    // backward A* for n-best
    // ponytail: state count is capped instead of pruning, raise the cap if candidates run short on long inputs
    constexpr auto max_states = 200000uz;

    using QueueItem = std::pair<int, size_t>; // total cost, state index
    auto queue      = std::priority_queue<QueueItem, std::vector<QueueItem>, std::greater<>>();
    auto states     = std::vector<State>{{eos, 0, 0}};
    auto found      = std::unordered_set<std::string>();
    auto result     = std::vector<Path>();
    queue.push({nodes[eos].best, 0});
    while(!queue.empty() && result.size() < n_best && states.size() < max_states) {
        const auto index = queue.top().second;
        queue.pop();
        const auto state = states[index];
        if(state.node == 0) {
            auto path = Path();
            auto key  = std::string();
            for(auto i = state.parent; states[i].node != eos; i = states[i].parent) {
                const auto& node = nodes[states[i].node];
                path.push_back({keys.substr(node.begin, node.end - node.begin), std::string(node.entry.surface), node.known, node.kind == Kind::English || node.kind == Kind::Space || node.kind == Kind::Hyphen});
                key += node.entry.surface;
            }
            if(found.insert(std::move(key)).second) {
                result.push_back(std::move(path));
            }
            continue;
        }
        const auto& node = nodes[state.node];
        for(const auto prev : ends[node.begin]) {
            const auto& p    = nodes[prev];
            const auto  cost = state.cost + dic.connection(p.entry.rid, node.entry.lid) + node.entry.cost + extra_cost(p.kind, node.kind);
            states.push_back({prev, cost, index});
            queue.push({p.best + cost, states.size() - 1});
        }
    }
    return result;
}
} // namespace mikan
