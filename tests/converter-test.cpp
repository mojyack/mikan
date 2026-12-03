#include <cstdlib>
#include <filesystem>
#include <print>

#include <unistd.h>

#include "../src/converter.hpp"

namespace {
auto join(const mikan::Path& path) -> std::string {
    auto ret = std::string();
    for(const auto& node : path) {
        ret += node.surface;
        ret += "|";
    }
    return ret;
}

auto check(const bool cond, const char* const expr, const int line) -> void {
    if(!cond) {
        std::println(stderr, "line {}: check failed: {}", line, expr);
        std::exit(1);
    }
}
#define CHECK(cond) check(cond, #cond, __LINE__)
} // namespace

auto main() -> int {
    using namespace mikan;
    const auto path = (std::filesystem::temp_directory_path() / std::format("mikan-test-{}.dic", getpid())).string();

    // ids: 0=BOS/EOS, 1=word
    const auto matrix  = std::vector<int16_t>{0, 0, 0, 10};
    auto       entries = std::vector<SourceEntry>{
        {"かんじ", "漢字", 1, 1, 80},
        {"かんじ", "感じ", 1, 1, 90},
        {"かん", "缶", 1, 1, 50},
        {"か", "化", 1, 1, 100},
        {"じ", "字", 1, 1, 100},
    };
    CHECK(write_dictionary(path.data(), entries, matrix, Entry{.lid = 1, .rid = 1, .cost = 8000}));
    auto dic = Dictionary();
    CHECK(dic.open(path.data()));
    std::filesystem::remove(path);

    // lookup
    auto found = std::vector<Entry>();
    dic.lookup("かんじ", found);
    CHECK(found.size() == 2);

    // best path and n-best order
    auto r = convert(dic, "かんじ", {}, 3);
    CHECK(r.size() == 3);
    CHECK(join(r[0]) == "漢字|");
    CHECK(join(r[1]) == "感じ|");
    CHECK(join(r[2]) == "缶|字|");

    // unknown word
    r = convert(dic, "xかん", {}, 1);
    CHECK(r.size() == 1 && join(r[0]) == "x|缶|" && !r[0][0].known && r[0][1].known);

    // separation constraint
    auto c = std::vector<Constraint>{{0, std::string_view("かん").size(), std::nullopt}};
    r      = convert(dic, "かんじ", c, 1);
    CHECK(join(r[0]) == "缶|字|");

    // translation constraint
    c = {{0, std::string_view("かんじ").size(), "感じ"}};
    r = convert(dic, "かんじ", c, 5);
    CHECK(r.size() == 1 && join(r[0]) == "感じ|");

    // translation constraint not in the dictionary
    c = {{0, std::string_view("か").size(), "カ"}};
    r = convert(dic, "かんじ", c, 1);
    CHECK(join(r[0]) == "カ|ん|字|" && r[0][0].known && !r[0][1].known);

    // user entry
    dic.user_entries.push_back({"かんじ", "幹事"});
    r = convert(dic, "かんじ", {}, 1);
    CHECK(join(r[0]) == "幹事|");

    std::println("ok");
    return 0;
}
