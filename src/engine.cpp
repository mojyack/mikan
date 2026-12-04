#include <filesystem>
#include <fstream>

#include "converter.hpp"
#include "engine.hpp"
#include "macros/unwrap.hpp"
#include "misc.hpp"
#include "util/charconv.hpp"
#include "util/split.hpp"

namespace {
auto split_strip(const std::string_view str, const std::string_view dlm = " ") -> std::vector<std::string_view> {
    auto vec = split(str, dlm);
    std::erase(vec, "");
    return vec;
}
} // namespace

namespace mikan::engine {
namespace {
auto build_raw_and_constraints(const WordChain& chain, const bool ignore_protection) -> std::pair<std::string, std::vector<FeatureConstriant>> {
    auto feature_constriants = std::vector<FeatureConstriant>();
    auto buffer              = std::string();
    for(const auto& word : chain) {
        const auto& raw = word.raw();
        if(!ignore_protection && word.protection != ProtectionLevel::None) {
            auto begin = buffer.size();
            auto end   = begin + raw.size();
            feature_constriants.emplace_back(FeatureConstriant{begin, end, &word});
        }
        buffer += raw;
    }
    return std::make_pair(buffer, feature_constriants);
}

auto load_text_dictionary(const char* const path, std::vector<UserEntry>& defs) -> bool {
    ensure(std::filesystem::is_regular_file(path), "not a file {}", path);
    auto source = std::fstream(path);
    auto line   = std::string();
    while(std::getline(source, line)) {
        const auto elms = split_strip(line, ",");
        if(elms.size() != 2) {
            WARN(R"(failed to parse line "{}" of file {})", line, path);
            continue;
        }
        defs.emplace_back(UserEntry{std::string(elms[0]), std::string(elms[1])});
    }
    return true;
}

} // namespace

auto Engine::parse_configuration_line(const std::string_view line) -> bool {
    if(line.empty() || line[0] == '#') {
        return true;
    }
    const auto elms = split_strip(line);
    ensure(elms.size() == 2);

    const auto key   = elms[0];
    const auto value = elms[1];

    if(key == "candidate_page_size") {
        unwrap(num, from_chars<int>(value));
        share.candidate_page_size = num;
    } else if(key == "auto_commit_threshold") {
        unwrap(num, from_chars<int>(value));
        share.auto_commit_threshold = num;
    } else if(key == "dictionary") {
        emplace_unique(user_dictionary_paths, get_user_config_dir() + "/" + std::string(value));
    } else if(key == "insert_space") {
        if(value == "on") {
            share.insert_space = InsertSpaceOptions::On;
        } else if(value == "off") {
            share.insert_space = InsertSpaceOptions::Off;
        } else if(value == "smart") {
            share.insert_space = InsertSpaceOptions::Smart;
        } else {
            bail("invalid insert_space value {}", value);
        }
    } else if(key == "jk_escape") {
        ensure(value == "on" || value == "off", "invalid jk_escape value {}", value);
        share.jk_escape = value == "on";
    } else if(key == "dictionaries") {
        share.dictionary_path = value;
    } else {
        bail("unknown config name {}", key);
    }
    return true;
}

auto Engine::load_configuration() -> bool {
    const auto user_config_dir = get_user_config_dir();
    ensure(std::filesystem::is_directory(user_config_dir) || std::filesystem::create_directories(user_config_dir));
    auto config = std::fstream(user_config_dir + "/mikan.conf");
    auto line   = std::string();
    while(std::getline(config, line)) {
        if(!parse_configuration_line(line)) {
            WARN("failed to process configuration {}", line);
        }
    }
    return true;
}

auto Engine::reload_user_dictionary() -> bool {
    auto entries = std::vector<UserEntry>();

    const auto defines_path = get_user_cache_dir() + "/defines.txt";
    if(std::filesystem::is_regular_file(defines_path)) {
        load_text_dictionary(defines_path.data(), entries);
    }
    for(const auto& dict : user_dictionary_paths) {
        load_text_dictionary(dict.data(), entries);
    }
    share.primary_vocabulary->user_entries = std::move(entries);
    return true;
}

auto Engine::convert_wordchain(const WordChain& source, const bool best_only, const bool ignore_protection) const -> WordChains {
    constexpr auto N_BEST_LIMIT = 30uz;

    auto result                   = WordChains();
    const auto [raw, constraints] = build_raw_and_constraints(source, ignore_protection);
    {
        auto cs = std::vector<Constraint>();
        for(const auto& c : constraints) {
            const auto& word = *c.word;
            cs.push_back({c.begin, c.end, word.protection == ProtectionLevel::PreserveTranslation ? std::optional<std::string_view>(word.feature()) : std::nullopt});
        }
        for(auto& path : convert(*share.primary_vocabulary, share.english_words, raw, cs, best_only ? 1 : N_BEST_LIMIT)) {
            auto& chain = result.emplace_back();
            for(auto& node : path) {
                auto& word = chain.emplace_back(Word::from_raw(std::string(node.raw)));
                word.candidates.emplace_back(std::move(node.surface));
                word.english = node.english;
            }
        }
    }
    if(ignore_protection) {
        return result;
    }

    // retrive protected wordchain
    for(auto& r : result) {
        auto total_bytes = 0uz;
        auto constraint  = constraints.cbegin();
        for(auto& word : r) {
            if(constraint == constraints.cend()) {
                break;
            }
            if(total_bytes == constraint->begin) {
                // this is a word from a protected one
                word.protection = constraint->word->protection;
                if(word.protection == ProtectionLevel::PreserveTranslation) {
                    word = *constraint->word;
                }
                constraint += 1;
            } else if(total_bytes > constraint->begin) {
                PANIC("protected word lost");
            }
            total_bytes += word.raw().size();
        }
    }

    return result;
}

auto Engine::append_key(WordChain& chain, const char key, const size_t auto_commit_threshold) const -> std::string {
    // if the last word is not modifiable, we have to append new one
    if(chain.empty() || chain.back().protection != ProtectionLevel::None) {
        chain.emplace_back(Word::from_raw(std::string(1, key)));
    } else {
        chain.back().raw() += key;
    }
    chain = convert_wordchain(chain, true)[0];

    // auto commit
    auto text = std::string();
    if(chain.size() < auto_commit_threshold || chain.size() < 2) {
        return text;
    }
    const auto commit_num = chain.size() - auto_commit_threshold + 1;
    auto       on_holds   = 0uz;
    for(auto i = 0uz; i <= commit_num; i += 1) {
        // the last keys may be an english word in progress, which looks like broken romaji words
        // ponytail: fixed key count, english words longer than this can be committed partially
        constexpr auto keep_keys = 16uz;
        auto           rest      = 0uz;
        for(auto j = on_holds + 1; j < chain.size(); j += 1) {
            rest += chain[j].raw().size();
        }
        if(rest < keep_keys) {
            break;
        }
        // we have to ensure that the following word's translations will remain the same without this word
        if(chain[on_holds].protection != ProtectionLevel::PreserveTranslation) {
            auto copy = convert_wordchain(std::vector<Word>(chain.begin() + on_holds + 1, chain.end()), true)[0];
            if(copy[0].feature() != chain[on_holds + 1].feature()) {
                // translation result will be changed
                // but maybe we can commit this word with next one
                on_holds += 1;
                continue;
            }
        }

        // commit words
        for(auto i = 0uz; i <= on_holds; i += 1) {
            text += chain[0].feature();
            chain.erase(chain.begin());
        }
        on_holds = 0;
    }
    return text;
}

auto Engine::add_convert_definition(const std::string_view raw, const std::string_view converted) -> bool {
    const auto cachedir = get_user_cache_dir();
    ensure(std::filesystem::is_directory(cachedir) || std::filesystem::create_directories(get_user_cache_dir()));
    const auto path = cachedir + "/defines.txt";

    {
        auto file = std::ofstream(path, std::ios_base::app);
        std::println(file, "{},{}", raw, converted);
    }

    ensure(reload_user_dictionary());
    return true;
}

auto Engine::remove_convert_definition(const std::string_view raw) -> bool {
    const auto path = get_user_cache_dir() + "/defines.txt";

    auto defs = std::vector<UserEntry>();
    ensure(load_text_dictionary(path.data(), defs));

    {
        auto file  = std::ofstream(path, std::ios_base::out);
        auto count = 0;
        for(const auto& def : defs) {
            if(def.reading == raw) {
                count += 1;
                continue;
            }
            std::println(file, "{},{}", def.reading, def.surface);
        }
        ensure(count > 0, "no definitions matched");
    }
    ensure(reload_user_dictionary());
    return true;
}

Engine::Engine(Share& share)
    : share(share) {
    ASSERT(load_configuration(), "failed to load configuration");
    for(const auto& entry : std::filesystem::directory_iterator(share.dictionary_path)) {
        const auto& path = entry.path();
        if(path.extension() != ".dic") {
            continue;
        }
        auto dic = std::make_unique<Dictionary>();
        if(!dic->open(path.c_str())) {
            WARN("failed to load dictionary {}", path.string());
            continue;
        }
        if(path.filename() == "system.dic") {
            share.primary_vocabulary = std::move(dic);
        } else {
            share.additional_vocabularies.push_back(std::move(dic));
        }
    }
    ASSERT(share.primary_vocabulary, "failed to find system dictionary");
    if(auto file = std::ifstream(share.dictionary_path + "/english.txt")) {
        auto line = std::string();
        while(std::getline(file, line)) {
            share.english_words.push_back(std::move(line));
        }
        std::ranges::sort(share.english_words);
    } else {
        WARN("failed to load english dictionary");
    }
    reload_user_dictionary();

    share.key_config.keys.resize(static_cast<size_t>(Actions::ActionsLimit));
    share.key_config[Actions::Backspace]         = {{FcitxKey_BackSpace}};
    share.key_config[Actions::ReinterpretNext]   = {{FcitxKey_M, fcitx::KeyState::Ctrl}};
    share.key_config[Actions::ReinterpretPrev]   = {{FcitxKey_M, fcitx::KeyState::Ctrl_Shift}};
    share.key_config[Actions::CandidateNext]     = {{FcitxKey_Down}, {FcitxKey_J, fcitx::KeyState::Ctrl}};
    share.key_config[Actions::CandidatePrev]     = {{FcitxKey_Up}, {FcitxKey_K, fcitx::KeyState::Ctrl}};
    share.key_config[Actions::CandidatePageNext] = {{FcitxKey_Left}};
    share.key_config[Actions::CandidatePagePrev] = {{FcitxKey_Right}};
    share.key_config[Actions::Commit]            = {{FcitxKey_Return}};
    share.key_config[Actions::WordNext]          = {{FcitxKey_Left}, {FcitxKey_L, fcitx::KeyState::Ctrl}};
    share.key_config[Actions::WordPrev]          = {{FcitxKey_Right}, {FcitxKey_H, fcitx::KeyState::Ctrl}};
    share.key_config[Actions::SplitWordLeft]     = {{FcitxKey_H, fcitx::KeyState::Alt}};
    share.key_config[Actions::SplitWordRight]    = {{FcitxKey_L, fcitx::KeyState::Alt}};
    share.key_config[Actions::MergeWordsLeft]    = {{FcitxKey_J, fcitx::KeyState::Alt}};
    share.key_config[Actions::MergeWordsRight]   = {{FcitxKey_K, fcitx::KeyState::Alt}};
    share.key_config[Actions::GiveToLeft]        = {{FcitxKey_J, fcitx::KeyState::Ctrl_Alt}};
    share.key_config[Actions::GiveToRight]       = {{FcitxKey_K, fcitx::KeyState::Ctrl_Alt}};
    share.key_config[Actions::TakeFromLeft]      = {{FcitxKey_H, fcitx::KeyState::Ctrl_Alt}};
    share.key_config[Actions::TakeFromRight]     = {{FcitxKey_L, fcitx::KeyState::Ctrl_Alt}};
    share.key_config[Actions::ConvertKatakana]   = {{FcitxKey_Q, fcitx::KeyState::Ctrl}};
    share.key_config[Actions::ConvertEnglish]    = {{FcitxKey_E, fcitx::KeyState::Ctrl}};
    share.key_config[Actions::EnterCommandMode]  = {{FcitxKey_slash}};
    share.key_config[Actions::ExitCommandMode]   = {{FcitxKey_Escape}};
}
} // namespace mikan::engine
