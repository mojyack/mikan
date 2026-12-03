// mikan-dict-compile: build a binary dictionary from mozc style sources
// usage: mikan-dict-compile OUTPUT [-m CONNECTION] [-u LID,RID,COST] LEXICON...
//   CONNECTION: mozc connection_single_column.txt (first line N, then N*N costs)
//   LEXICON:    lines of "reading,lid,rid,cost,surface" (tab separated is also accepted)
//   -u:         context ids and cost of unknown words (default 10,10,8000)
#include <fstream>
#include <print>

#include "dictionary.hpp"
#include "macros/unwrap.hpp"
#include "util/charconv.hpp"
#include "util/split.hpp"

namespace {
auto load_lexicon(const char* const path, std::vector<mikan::SourceEntry>& entries) -> bool {
    auto file = std::ifstream(path);
    ensure(file, "failed to open {}", path);
    auto line = std::string();
    while(std::getline(file, line)) {
        if(line.empty()) {
            continue;
        }
        const auto dlm = line.find('\t') != line.npos ? "\t" : ",";
        // surface is the rest of the line, so it may contain the delimiter
        auto elms = std::vector<std::string_view>();
        auto rest = std::string_view(line);
        for(auto i = 0; i < 4; i += 1) {
            const auto p = rest.find(dlm);
            ensure(p != rest.npos, "malformed line {} in {}", line, path);
            elms.push_back(rest.substr(0, p));
            rest = rest.substr(p + 1);
        }
        unwrap(lid, from_chars<uint16_t>(elms[1]), "malformed line {} in {}", line, path);
        unwrap(rid, from_chars<uint16_t>(elms[2]), "malformed line {} in {}", line, path);
        unwrap(cost, from_chars<int16_t>(elms[3]), "malformed line {} in {}", line, path);
        if(elms[0].empty() || rest.empty()) {
            continue;
        }
        entries.push_back({std::string(elms[0]), std::string(rest), lid, rid, cost});
    }
    return true;
}

auto load_connection(const char* const path, std::vector<int16_t>& matrix) -> bool {
    auto file = std::ifstream(path);
    ensure(file, "failed to open {}", path);
    auto n = size_t();
    ensure(file >> n, "malformed connection file {}", path);
    matrix.resize(n * n);
    for(auto& v : matrix) {
        ensure(file >> v, "malformed connection file {}", path);
    }
    return true;
}

auto run(const int argc, const char* const argv[]) -> bool {
    ensure(argc >= 3, "usage: {} OUTPUT [-m CONNECTION] [-u LID,RID,COST] LEXICON...", argv[0]);
    auto entries = std::vector<mikan::SourceEntry>();
    auto matrix  = std::vector<int16_t>();
    auto unk     = mikan::Entry{.lid = 10, .rid = 10, .cost = 8000};
    for(auto i = 2; i < argc; i += 1) {
        const auto arg = std::string_view(argv[i]);
        if(arg == "-m" && i + 1 < argc) {
            ensure(load_connection(argv[i += 1], matrix));
        } else if(arg == "-u" && i + 1 < argc) {
            const auto elms = split(argv[i += 1], ",");
            ensure(elms.size() == 3, "invalid -u argument");
            unwrap(lid, from_chars<uint16_t>(elms[0]));
            unwrap(rid, from_chars<uint16_t>(elms[1]));
            unwrap(cost, from_chars<int16_t>(elms[2]));
            unk = {.lid = lid, .rid = rid, .cost = cost};
        } else {
            ensure(load_lexicon(argv[i], entries));
        }
    }
    ensure(mikan::write_dictionary(argv[1], std::move(entries), matrix, unk));
    return true;
}
} // namespace

auto main(const int argc, const char* const argv[]) -> int {
    return run(argc, argv) ? 0 : 1;
}
