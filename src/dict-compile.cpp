// mikan-dict-compile: build a binary dictionary from mozc style sources
// usage: mikan-dict-compile OUTPUT [-m CONNECTION] [-i ID_DEF] [-u LID,RID,COST] [-s ID] LEXICON...
//   CONNECTION: mozc connection_single_column.txt (first line N, then N*N costs)
//   ID_DEF:     mozc id.def. brackets and punctuations get the connection costs of BOS,
//               since mozc leaves the words following them almost untrained
//   LEXICON:    lines of "reading,lid,rid,cost,surface" (tab separated is also accepted)
//   -u:         context ids and cost of unknown words (default 10,10,8000)
//   -s:         context id of sahen nouns, english words also get this id
#include <cmath>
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

auto patch_boundaries(const char* const path, std::vector<int16_t>& matrix) -> bool {
    const auto n = size_t(std::sqrt(matrix.size()));
    ensure(n > 0, "-i requires -m");
    auto file = std::ifstream(path);
    ensure(file, "failed to open {}", path);
    auto id  = size_t();
    auto pos = std::string();
    while(file >> id >> pos) {
        if(pos.starts_with("記号,括弧開,") || pos.starts_with("記号,括弧閉,") || pos.starts_with("記号,句点,") || pos.starts_with("記号,読点,")) {
            ensure(id < n, "context id out of range {}", id);
            std::copy_n(matrix.begin(), n, matrix.begin() + id * n);
        }
    }
    return true;
}

auto run(const int argc, const char* const argv[]) -> bool {
    ensure(argc >= 3, "usage: {} OUTPUT [-m CONNECTION] [-i ID_DEF] [-u LID,RID,COST] [-s ID] LEXICON...", argv[0]);
    auto entries = std::vector<mikan::SourceEntry>();
    auto matrix  = std::vector<int16_t>();
    auto unk     = mikan::Entry{.lid = 10, .rid = 10, .cost = 8000};
    auto id_def  = (const char*)nullptr;
    auto sahen   = uint16_t(0);
    for(auto i = 2; i < argc; i += 1) {
        const auto arg = std::string_view(argv[i]);
        if(arg == "-m" && i + 1 < argc) {
            ensure(load_connection(argv[i += 1], matrix));
        } else if(arg == "-i" && i + 1 < argc) {
            id_def = argv[i += 1];
        } else if(arg == "-u" && i + 1 < argc) {
            const auto elms = split(argv[i += 1], ",");
            ensure(elms.size() == 3, "invalid -u argument");
            unwrap(lid, from_chars<uint16_t>(elms[0]));
            unwrap(rid, from_chars<uint16_t>(elms[1]));
            unwrap(cost, from_chars<int16_t>(elms[2]));
            unk = {.lid = lid, .rid = rid, .cost = cost};
        } else if(arg == "-s" && i + 1 < argc) {
            unwrap(id, from_chars<uint16_t>(argv[i += 1]));
            sahen = id;
        } else {
            ensure(load_lexicon(argv[i], entries));
        }
    }
    if(id_def != nullptr) {
        ensure(patch_boundaries(id_def, matrix));
    }
    ensure(mikan::write_dictionary(argv[1], std::move(entries), matrix, unk, sahen));
    return true;
}
} // namespace

auto main(const int argc, const char* const argv[]) -> int {
    return run(argc, argv) ? 0 : 1;
}
