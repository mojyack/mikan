#include "context.hpp"
#include "candidate-list.hpp"
#include "macros/assert.hpp"
#include "misc.hpp"
#include "romaji-table.hpp"
#include "romaji.hpp"

namespace mikan {
namespace {
auto get_candidate_list_base(fcitx::InputContext& context) -> CandidateListBase* {
    const auto sp = context.inputPanel().candidateList();
    if(!sp) {
        return nullptr;
    }

    return static_cast<CandidateListBase*>(sp.get());
}

auto is_candidate_list_for(fcitx::InputContext& context, const Candidates* const candidates) -> bool {
    const auto base = get_candidate_list_base(context);
    if(base == nullptr) {
        return false;
    }
    return base->get_candidates() == candidates;
}

auto cursor_in_chars(const WordChain& chain, const size_t cursor) -> size_t {
    auto count = 0uz;
    for(auto i = 0uz; i < cursor; i += 1) {
        count += u8tou32(chain[i].raw()).size();
    }
    return count;
}

auto cursor_in_words(const WordChain& chain, const size_t char_cursor) -> size_t {
    auto cursor = 0uz;
    auto count  = 0uz;
    for(auto& word : chain) {
        count += u8tou32(word.raw()).size();
        if(count > char_cursor) {
            return cursor;
        }
        cursor += 1;
    }
    PANIC("invalid word chain");
}

auto word_kana(const WordChain& chain, const size_t index) -> std::string {
    return keys_to_kana(chain[index].raw(), index + 1 < chain.size() ? std::string_view(chain[index + 1].raw()) : std::string_view());
}

// length of the keys to move when splitting words
auto head_keys_length(const Word& word) -> size_t {
    return word.english ? 1 : unit_length(word.raw());
}

auto tail_keys_length(const Word& word) -> size_t {
    return word.english ? 1 : last_unit_length(word.raw());
}
} // namespace

auto Context::get_current_chain() -> WordChain& {
    ASSERT(!chains.empty());
    return chains[chains.index];
}

auto Context::get_current_chain() const -> const WordChain& {
    return ((Context*)this)->get_current_chain();
}

auto Context::commit_wordchain() -> void {
    const auto text = join_features(get_current_chain());
    chains.clear();
    context.commitString(text);
}

auto Context::build_preedit_text() const -> fcitx::Text {
    auto preedit = fcitx::Text();
    if(chains.empty()) {
        return preedit;
    }
    auto& chain = get_current_chain();

    const auto is_current_last = cursor == chain.size() - 1;
    const auto has_branches    = chains.get_data_size() >= 2;
    for(auto i = 0u; i < chain.size(); i += 1) {
        const auto& word = chain[i];

        auto       text         = word.feature();
        const auto insert_space = share.insert_space == InsertSpaceOptions::On || (share.insert_space == InsertSpaceOptions::Smart && (!is_current_last || has_branches));
        if(i == cursor && insert_space) {
            text = "[" + text + "]";
        }
        preedit.append(text, fcitx::TextFormatFlag::Underline);
        // add space between words
        if(insert_space) {
            preedit.append("|");
        }
        if(i == cursor) {
            preedit.setCursor(preedit.textLength());
        }
    }
    return preedit;
}

auto Context::build_keys_text() const -> std::string {
    if(chains.empty()) {
        return {};
    }
    const auto& chain = get_current_chain();

    auto text = std::string();
    for(auto i = 0uz; i < chain.size(); i += 1) {
        text += chain[i].raw();
        const auto last = i + 2 == chain.size();
        if(share.insert_space != InsertSpaceOptions::Off && !last) {
            text += " ";
        }
    }
    return text;
}

auto Context::apply_candidates() -> void {
    const auto base = get_candidate_list_base(context);
    if(base == nullptr || base->get_kind() == CandidateListKind::KanaDisplay) {
        return;
    }
    context.inputPanel().setCandidateList(nullptr);
    context.updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
}

auto Context::append_key(const char key) -> void {
    if(chains.empty()) {
        chains.reset({WordChain()});
    } else {
        chains.reset({get_current_chain()});
    }
    auto&      chain = get_current_chain();
    const auto text  = engine.append_key(chain, key, share.auto_commit_threshold);
    cursor           = chain.size() - 1;
    if(!text.empty()) {
        context.commitString(text);
        apply_candidates();
    }
}

auto Context::remove_last_key() -> void {
    chains.reset({get_current_chain()});
    auto& chain = get_current_chain();

    // delete a key from the word
    auto& word = chain.back();
    word.raw().pop_back();
    word.protection = ProtectionLevel::None;
    if(word.raw().empty()) {
        chain.pop_back();
    }

    chain = engine.convert_wordchain(chain, true)[0];
    if(chain.empty()) {
        chains.clear();
    } else {
        cursor = chain.size() - 1;
    }
}

auto Context::reconvert_keeping_cursor(WordChain& chain) -> void {
    const auto char_cursor = cursor_in_chars(chain, cursor);
    chain                  = engine.convert_wordchain(chain, true)[0];
    cursor                 = cursor_in_words(chain, char_cursor);
    apply_candidates();
}

auto Context::handle_edit_key(const fcitx::KeyEvent& event) -> bool {
    using enum Actions;
    const auto& keys = share.key_config;

    // handle candidates
    if(const auto action = keys.match({CandidateNext, CandidatePrev, CandidatePageNext, CandidatePagePrev}, event);
       action && (context.inputPanel().candidateList() || action == CandidateNext)) {
        chains.reset({get_current_chain()});
        auto& chain = get_current_chain();

        // get candidate list
        auto& word = chain[cursor];
        if(!word.has_candidates()) {
            auto dics = std::vector<const Dictionary*>{share.primary_vocabulary.get()};
            for(auto& dic : share.additional_vocabularies) {
                dics.emplace_back(dic.get());
            }

            const auto kana     = word_kana(chain, cursor);
            auto       new_word = Word::from_dictionaries(dics, word, kana);
            auto&      cands    = new_word.candidates;
            if(cands.size() < 2) {
                // the word does not have candidates,
                // but we want to display candidate list anyway.
                cands.emplace_back(cands[0]);
            }

            // insert current feature to top
            cands.insert(cands.begin() + 2, word.feature());
            // then hiragana
            if(kana != word.feature()) {
                cands.insert(cands.begin() + 3, kana);
            }
            // typed keys at last
            if(std::find(cands.begin() + 2, cands.end(), word.raw()) == cands.end()) {
                cands.emplace_back(word.raw());
            }
            new_word.protection = ProtectionLevel::PreserveTranslation;
            word                = std::move(new_word);
        }

        if(!is_candidate_list_for(context, &word)) {
            context.inputPanel().setCandidateList(std::make_unique<CandidateList>(&word, share.candidate_page_size));
        }
        auto candidate_list = context.inputPanel().candidateList().get();

        // move candidate list index
        switch(*action) {
        case CandidateNext:
            candidate_list->toCursorMovable()->nextCandidate();
            break;
        case CandidatePrev:
            candidate_list->toCursorMovable()->prevCandidate();
            break;
        case CandidatePageNext:
            candidate_list->toPageable()->prev();
            break;
        default:
            candidate_list->toPageable()->next();
            break;
        }
        context.updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
        return true;
    }

    // handle delete
    if(keys.match(Backspace, event)) {
        remove_last_key();
        apply_candidates();
        return true;
    }

    // handle reinterpret wordchain
    if(const auto action = keys.match({ReinterpretNext, ReinterpretPrev}, event)) {
        if(chains.get_data_size() < 2) {
            chains.reset(engine.convert_wordchain(get_current_chain(), false));
        }
        if(!is_candidate_list_for(context, &chains)) {
            context.inputPanel().setCandidateList(std::make_unique<CandidateList>(&chains, share.candidate_page_size));
        }
        auto candidate_list = context.inputPanel().candidateList().get();
        if(action == ReinterpretNext) {
            candidate_list->toCursorMovable()->nextCandidate();
        } else {
            candidate_list->toCursorMovable()->prevCandidate();
        }
        context.updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
        auto& chain = get_current_chain();
        for(auto& word : chain) {
            word.protection = ProtectionLevel::PreserveTranslation;
        }
        cursor = chain.size() - 1;
        return true;
    }

    // handle commit wordchain
    if(keys.match(Commit, event)) {
        commit_wordchain();
        apply_candidates();
        return true;
    }

    // the rest of the actions edit the current chain
    const auto action = keys.match({WordNext, WordPrev, SplitWordLeft, SplitWordRight, MergeWordsLeft, MergeWordsRight, TakeFromLeft, TakeFromRight, GiveToLeft, GiveToRight, ConvertKatakana, ConvertEnglish}, event);
    if(!action) {
        return false;
    }
    chains.reset({get_current_chain()});
    auto& chain = get_current_chain();
    auto& word  = chain[cursor];

    switch(*action) {
    case WordNext:
    case WordPrev: {
        const auto new_cursor = int(cursor) + (action == WordNext ? 1 : -1);
        if(new_cursor >= int(chain.size()) || new_cursor < 0) {
            return true;
        }
        cursor = new_cursor;
        apply_candidates();
    } break;
    case SplitWordLeft:
    case SplitWordRight: {
        const auto left      = action == SplitWordLeft;
        const auto raw       = word.raw();
        const auto split_pos = left ? head_keys_length(word) : raw.size() - tail_keys_length(word);
        if(split_pos == 0 || split_pos >= raw.size()) {
            // cannot split this anymore
            return true;
        }

        auto& b = *chain.insert(chain.begin() + cursor + 1, Word());
        auto& a = chain[cursor]; // must be this order
        if(left) {
            cursor += 1;
        }

        // split 'a' into two and protect them
        a            = Word::from_raw(raw.substr(0, split_pos));
        b            = Word::from_raw(raw.substr(split_pos));
        a.protection = ProtectionLevel::PreserveSeparation;
        b.protection = ProtectionLevel::PreserveSeparation;
        reconvert_keeping_cursor(chain);
    } break;
    case MergeWordsLeft:
    case MergeWordsRight: {
        const auto left        = action == MergeWordsLeft;
        const auto merge_index = int(cursor) + (left ? -1 : 1);
        if(merge_index >= int(chain.size()) || merge_index < 0) {
            return true;
        }

        auto& a = word.raw();
        auto& b = chain[merge_index].raw();
        // merge them
        a               = left ? b + a : a + b;
        word.protection = ProtectionLevel::PreserveSeparation;
        if(left) {
            cursor -= 1;
        }

        // remove merged word
        chain.erase(chain.begin() + merge_index);
        reconvert_keeping_cursor(chain);
    } break;
    case TakeFromLeft:
    case TakeFromRight:
    case GiveToLeft:
    case GiveToRight: {
        const auto target_index = int(cursor) + (action == TakeFromLeft || action == GiveToLeft ? -1 : 1);
        const auto take         = action == TakeFromLeft || action == TakeFromRight;
        if(target_index >= int(chain.size()) || target_index < 0) {
            return true;
        }

        auto& target = chain[target_index];
        auto& giver  = take ? target : word;
        auto& taker  = take ? word : target;
        // whether the keys move from the head of the giver
        const auto head = action == TakeFromRight || action == GiveToLeft;
        const auto size = head ? head_keys_length(giver) : tail_keys_length(giver);
        if(size >= giver.raw().size()) {
            return true;
        }
        if(head) {
            taker.raw() += giver.raw().substr(0, size);
            giver.raw().erase(0, size);
        } else {
            taker.raw().insert(0, giver.raw().substr(giver.raw().size() - size));
            giver.raw().resize(giver.raw().size() - size);
        }
        word.protection   = ProtectionLevel::PreserveSeparation;
        target.protection = ProtectionLevel::PreserveSeparation;
        reconvert_keeping_cursor(chain);
    } break;
    default: { // ConvertKatakana, ConvertEnglish
        const auto english = action == ConvertEnglish;
        auto       text    = word.raw();
        if(!english) {
            auto katakana32 = std::u32string();
            for(const auto c : u8tou32(word_kana(chain, cursor))) {
                const auto p = hiragana_katakana_table.find(c);
                katakana32 += p != hiragana_katakana_table.end() ? p->second : c;
            }
            text = u32tou8(katakana32);
        }
        word.candidates.resize(2);
        word.candidates[1] = std::move(text);
        word.protection    = ProtectionLevel::PreserveTranslation;
        word.english       = english;
        apply_candidates();
    } break;
    }
    return true;
}

auto Context::handle_key_event_normal(fcitx::KeyEvent& event) -> void {
    auto accept = true;
    if(chains.empty() && share.key_config.match(Actions::EnterCommandMode, event)) {
        // do not enter to command mode while typing
        command_mode_context.emplace();
        handle_key_event_command(event);
        return;
    } else if(!chains.empty() && handle_edit_key(event)) {
        // handled
    } else if(const auto c8 = press_event_to_single_char(event); c8 && std::isprint(*c8) && !(*c8 == ' ' && chains.empty())) {
        // "jk": commit preedit, leave ime and send escape to the client (for vim users mapping "jk" to <esc>)
        if(share.jk_escape && *c8 == 'k' && !chains.empty() && get_current_chain().back().raw().ends_with('j')) {
            remove_last_key();
            if(!chains.empty()) {
                commit_wordchain();
            }
            share.instance->deactivate(); // operates on the focused context, which is this one
            context.forwardKey(fcitx::Key(FcitxKey_Escape), false);
            context.forwardKey(fcitx::Key(FcitxKey_Escape), true);
            event.filterAndAccept();
            return;
        }
        apply_candidates();
        append_key(*c8);
    } else {
        accept = false;
    }

    if(accept) {
        event.filterAndAccept();
        context.inputPanel().setClientPreedit(build_preedit_text());
        context.updatePreedit();
    } else if(!chains.empty()) {
        event.filterAndAccept();
    }

    if(chains.empty()) {
        context.inputPanel().setCandidateList(nullptr);
        context.updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
    } else {
        const auto base = get_candidate_list_base(context);
        if(base == nullptr) {
            context.inputPanel().setCandidateList(std::make_unique<KanaDisplay>(nullptr, build_keys_text()));
            context.updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
        } else if(base->get_kind() == CandidateListKind::KanaDisplay) {
            static_cast<KanaDisplay*>(base)->update_text(build_keys_text());
            context.updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
        }
    }
}

auto Context::handle_deactivate_normal() -> void {
    apply_candidates();
    context.inputPanel().reset();
    context.updatePreedit();
    context.updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
    if(!chains.empty()) {
        commit_wordchain();
    }
}

auto Context::handle_key_event(fcitx::KeyEvent& event) -> void {
    return command_mode_context ? handle_key_event_command(event) : handle_key_event_normal(event);
}

auto Context::handle_activate() -> void {
    context.setCapabilityFlags(context.capabilityFlags() |= fcitx::CapabilityFlag::ClientUnfocusCommit);
}

auto Context::handle_deactivate() -> void {
    return command_mode_context ? handle_deactivate_command() : handle_deactivate_normal();
}

Context::Context(fcitx::InputContext& context, engine::Engine& engine, Share& share)
    : context(context),
      engine(engine),
      share(share) {}
} // namespace mikan
