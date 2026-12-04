#include <cstdlib>
#include <filesystem>
#include <print>

#include <unistd.h>

#include "../src/converter.hpp"
#include "../src/romaji.hpp"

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
    const auto english = std::vector<std::string>{"ai", "linux", "post", "puss", "sash"};
    auto       r       = convert(dic, english, "kanji", {}, 3);
    CHECK(r.size() == 3);
    CHECK(join(r[0]) == "漢字|");
    CHECK(join(r[1]) == "感じ|");
    CHECK(join(r[2]) == "缶|字|");

    // unknown word, trailing n
    r = convert(dic, english, "xkan", {}, 1);
    CHECK(r.size() == 1 && join(r[0]) == "x|缶|" && !r[0][0].known && r[0][1].known);

    // separation constraint
    auto c = std::vector<Constraint>{{0, std::string_view("kan").size(), std::nullopt}};
    r      = convert(dic, english, "kanji", c, 1);
    CHECK(join(r[0]) == "缶|字|");

    // translation constraint
    c = {{0, std::string_view("kanji").size(), "感じ"}};
    r = convert(dic, english, "kanji", c, 5);
    CHECK(r.size() == 1 && join(r[0]) == "感じ|");

    // translation constraint not in the dictionary
    c = {{0, std::string_view("ka").size(), "カ"}};
    r = convert(dic, english, "kanji", c, 1);
    CHECK(join(r[0]) == "カ|ん|字|" && r[0][0].known && !r[0][1].known);

    // english words
    r = convert(dic, english, "Linuxkanji", {}, 1);
    CHECK(join(r[0]) == "Linux|漢字|" && r[0][0].english && !r[0][1].english);
    r = convert(dic, english, "AIkanji", {}, 1);
    CHECK(join(r[0]) == "AI|漢字|");
    r = convert(dic, english, "postkanji", {}, 1);
    CHECK(join(r[0]) == "post|漢字|");
    // lowercase words must end at romaji unit boundaries
    r = convert(dic, english, "pussya", {}, 1);
    CHECK(!r[0][0].english);
    // short lowercase words are not english
    r = convert(dic, english, "aikanji", {}, 1);
    CHECK(join(r[0]) == "あい|漢字|" || join(r[0]) == "あ|い|漢字|");
    // unknown capitalized word, space
    r = convert(dic, english, "Sashiko kanji", {}, 1);
    CHECK(join(r[0]) == "Sashiko| |漢字|" && r[0][1].english);
    // hyphen between english words is literal
    r = convert(dic, english, "AI-Linux", {}, 1);
    CHECK(join(r[0]) == "AI|-|Linux|");
    r = convert(dic, english, "AI-kan", {}, 1);
    CHECK(join(r[0]) != "AI|-|缶|");
    r = convert(dic, english, "AI-4", {}, 1);
    CHECK(join(r[0]) == "AI|-|4|");
    // english constraint
    c = {{0, std::string_view("kan").size(), "kan"}};
    r = convert(dic, english, "kanji", c, 1);
    CHECK(join(r[0]) == "kan|字|" && r[0][0].english);

    // romaji
    CHECK(keys_to_kana("kanji") == "かんじ");
    CHECK(keys_to_kana("katta") == "かった");
    CHECK(keys_to_kana("kat") == "かt");
    CHECK(keys_to_kana("kat", "ta") == "かっ");
    CHECK(keys_to_kana("kan") == "かん");
    CHECK(keys_to_kana("kan", "na") == "かn");
    CHECK(keys_to_kana("nyu-su,") == "にゅーす、");
    CHECK(keys_to_kana("pusshu") == "ぷっしゅ" && keys_to_kana("macchi") == "まっち");
    CHECK(unit_length("tta") == 1 && unit_length("kya") == 3 && unit_length("nk") == 1 && unit_length("st") == 1);
    CHECK(last_unit_length("kanji") == 2);

    // user entry
    dic.user_entries.push_back({"かんじ", "幹事"});
    r = convert(dic, english, "kanji", {}, 1);
    CHECK(join(r[0]) == "幹事|");

    std::println("ok");
    return 0;
}
