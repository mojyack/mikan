#pragma once
#include <fcitx/instance.h>

#include "configuration.hpp"
#include "dictionary.hpp"

namespace mikan {
enum class InsertSpaceOptions {
    None,
    On,
    Off,
    Smart,
};

struct Share {
    fcitx::Instance*                         instance                = nullptr;
    fcitx::AddonInstance*                    clipboard               = nullptr;
    size_t                                   auto_commit_threshold   = 8;
    std::string                              dictionary_path         = "/usr/share/mikan-im/dic";
    int                                      candidate_page_size     = 10;
    InsertSpaceOptions                       insert_space            = InsertSpaceOptions::Smart;
    bool                                     jk_escape               = false;
    std::vector<std::unique_ptr<Dictionary>> additional_vocabularies = {};
    std::unique_ptr<Dictionary>              primary_vocabulary      = {};
    std::vector<std::string>                 english_words           = {}; // sorted, lowercase
    KeyConfig                                key_config              = {};
};
} // namespace mikan
