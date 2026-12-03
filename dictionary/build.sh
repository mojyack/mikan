#!/bin/bash
set -e
cd "$(dirname "$0")"

# update mozc repository.
if [ ! -d mozc ]; then
    git clone --filter=blob:none --no-checkout https://github.com/google/mozc
    cd mozc
    git config pull.rebase false
    git sparse-checkout init --cone
    git sparse-checkout set src/data/dictionary_oss
    git sparse-checkout add src/data/emoji/emoji_data.tsv
    git checkout
else
    cd mozc
    git pull
fi
cd ..

# convert mozc emoji
mkdir -p source/system
python ./convert-mozc-emoji.py

# build
MOZC_DIC=mozc/src/data/dictionary_oss
mkdir -p dic
${MIKAN_DICT_COMPILE:-../build/mikan-dict-compile} dic/system.dic -m $MOZC_DIC/connection_single_column.txt -i $MOZC_DIC/id.def $MOZC_DIC/dictionary*.txt source/system/emoji.csv
