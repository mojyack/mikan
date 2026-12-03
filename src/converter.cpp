#include <limits>
#include <queue>
#include <unordered_set>

#include "converter.hpp"

namespace mikan {
namespace {
struct LatticeNode {
    size_t begin;
    size_t end;
    Entry  entry;
    bool   known;
    int    best; // minimum cost from BOS to the end of this node
};

struct State {
    size_t node;
    int    cost; // cost from the beginning of this node to EOS
    size_t parent;
};

auto char_length(const char c) -> size_t {
    const auto u = uint8_t(c);
    return u < 0x80 ? 1 : u < 0xE0 ? 2
                      : u < 0xF0   ? 3
                                   : 4;
}
} // namespace

auto convert(const Dictionary& dic, const std::string_view raw, const std::span<const Constraint> constraints, const size_t n_best) -> std::vector<Path> {
    const auto len = raw.size();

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

    // forward viterbi
    auto nodes = std::vector<LatticeNode>{{0, 0, {}, true, 0}}; // BOS
    auto ends  = std::vector<std::vector<size_t>>(len + 1);     // nodes ending at the position
    ends[0].push_back(0);
    const auto add_node = [&](const size_t begin, const size_t end, const Entry& entry, const bool known) -> size_t {
        auto best = std::numeric_limits<int>::max();
        for(const auto prev : ends[begin]) {
            best = std::min(best, nodes[prev].best + dic.connection(nodes[prev].entry.rid, entry.lid) + entry.cost);
        }
        nodes.push_back({begin, end, entry, known, best});
        return nodes.size() - 1;
    };

    auto entries = std::vector<Entry>();
    for(auto pos = 0uz; pos < len; pos += char_length(raw[pos])) {
        if(inside[pos] || ends[pos].empty()) {
            continue;
        }
        if(const auto c = forced[pos]) {
            const auto reading = raw.substr(pos, c->end - pos);
            auto       found   = false;
            entries.clear();
            dic.lookup(reading, entries);
            for(const auto& e : entries) {
                if(!c->surface || e.surface == *c->surface) {
                    ends[c->end].push_back(add_node(pos, c->end, e, true));
                    found = true;
                }
            }
            if(!found) {
                auto e    = dic.unknown();
                e.reading = reading;
                e.surface = c->surface.value_or(reading);
                e.cost    = 0;
                ends[c->end].push_back(add_node(pos, c->end, e, c->surface.has_value()));
            }
            continue;
        }

        auto found = false;
        for(auto end = pos; end < len;) {
            if(end != pos && forced[end]) {
                break; // do not swallow constrained nodes
            }
            end = std::min(len, end + char_length(raw[end]));
            entries.clear();
            dic.lookup(raw.substr(pos, end - pos), entries);
            for(const auto& e : entries) {
                ends[end].push_back(add_node(pos, end, e, true));
                found = true;
            }
        }
        if(!found) {
            const auto end = std::min(len, pos + char_length(raw[pos]));
            auto       e   = dic.unknown();
            e.reading = e.surface = raw.substr(pos, end - pos);
            ends[end].push_back(add_node(pos, end, e, false));
        }
    }
    const auto eos = add_node(len, len, {}, true);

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
                path.push_back({raw.substr(node.begin, node.end - node.begin), node.entry.surface, node.known});
                key += node.entry.surface;
            }
            if(found.insert(std::move(key)).second) {
                result.push_back(std::move(path));
            }
            continue;
        }
        const auto& node = nodes[state.node];
        for(const auto prev : ends[node.begin]) {
            const auto cost = state.cost + dic.connection(nodes[prev].entry.rid, node.entry.lid) + node.entry.cost;
            states.push_back({prev, cost, index});
            queue.push({nodes[prev].best + cost, states.size() - 1});
        }
    }
    return result;
}
} // namespace mikan
