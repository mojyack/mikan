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
# unknown words, including english words, are common nouns
NOUN_ID=$(grep -m1 ' 名詞,一般,\*,\*,\*,\*,\*$' $MOZC_DIC/id.def | cut -d' ' -f1)
SAHEN_ID=$(grep -m1 ' 名詞,サ変接続,\*,\*,\*,\*,\*$' $MOZC_DIC/id.def | cut -d' ' -f1)
${MIKAN_DICT_COMPILE:-../build/mikan-dict-compile} dic/system.dic -m $MOZC_DIC/connection_single_column.txt -i $MOZC_DIC/id.def -u $NOUN_ID,$NOUN_ID,8000 -s $SAHEN_ID $MOZC_DIC/dictionary*.txt source/system/emoji.csv

# english words, from the words package
grep -xE '[A-Za-z]+' /usr/share/dict/words | tr A-Z a-z | sort -u > dic/english.txt
