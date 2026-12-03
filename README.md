# mikan
A japanese input method engine

https://github.com/user-attachments/assets/49903b53-235e-475b-a2fc-8cd7ce664628

# Dependencies
- fcitx 5
- [submod](https://github.com/mojyack/submod) (to fetch source dependencies listed in `submodules.txt`)
# Install
If you are using Arch Linux, just install `fcitx5-mikan-git` from AUR. It includes the dictionary.
## Build mikan
```
git clone https://github.com/mojyack/mikan.git
cd mikan
submod clone
meson setup -Dprefix=/usr -Dlibdir=lib/fcitx5 -Dbuildtype=release build
ninja -C build install
```

## Build dictionary
After building mikan, `dictionary/build.sh` fetches mozc sources and builds `dictionary/dic/system.dic` with `build/mikan-dict-compile` (override with `MIKAN_DICT_COMPILE`).
It also generates `dictionary/dic/english.txt` from `/usr/share/dict/words` (`words` package on Arch Linux).
```
./dictionary/build.sh
cp -r dictionary/dic /usr/share/mikan-im
```
## Testing conversion
`build/mikan-ime-harness` types each line of stdin through the engine like the input method does (without fcitx) and prints the committed text.
It uses the same configuration and dictionaries as the input method.
```
echo 'kinoukattaMacBookdePythonwotukatta' | build/mikan-ime-harness
```
## Dictionary format
mikan loads `system.dic` in the dictionary directory as the system dictionary,
and other `*.dic` files as additional vocabularies for word candidates.  
`english.txt` in the dictionary directory is a list of lowercase english words, one per line.  
`mikan-dict-compile OUTPUT [-m CONNECTION] [-i ID_DEF] [-u LID,RID,COST] [-s ID] LEXICON...` builds a dictionary from mozc style sources:
- `LEXICON`: lines of `reading,lid,rid,cost,surface` (tab separated is also accepted)
- `CONNECTION`: mozc `connection_single_column.txt` (optional for additional vocabularies)
- `ID_DEF`: mozc `id.def`, makes brackets and punctuations act as sentence boundaries (recommended for the system dictionary)
- `-u`: context ids and cost of unknown words (default `10,10,8000`)
- `-s`: context id of sahen nouns, english words are also treated as them (e.g. `postした`)

# Configurations
Copy `docs/mikan.conf` to `$HOME/.config/mikan.conf` and modify it.  

# English words
English words can be typed directly, mixed with romaji.  
Words containing uppercase letters are always english (e.g. `Google`, `AI`). Capitalized words not in the english dictionary are also accepted.
Lowercase words in the english dictionary (4 or more letters) become english when they fit better than japanese.  
Spaces are always inserted as is (half-width).

# Keybinds
mikan uses vim-inspired keybinds.
- Ctrl+H/L: Select previous/next word
- Ctrl+J/K: Select previous/next word conversion candidate
- Alt+H/L: Split first/last one character from current word
- Alt+J/K: Merge previous/next and current word
- Ctrl+Alt+H/J: Take/Give one character from/to previous word
- Ctrl+Alt+L/K: Take/Give one character from/to next word
- Ctrl+Q: Convert current word to katakana
- Ctrl+E: Convert current word back to the typed keys (english)
- Ctrl+M: Start conversion of the whole sentence and select the next sentence candidate
- Ctrl+Shift+M: Select previous sentence candidate
- Space: Insert a half-width space
- Return: Commit sentence
- Slash: Enter to command mode

# Command mode
Start typing with slash('/') to enter to the command mode.

https://github.com/user-attachments/assets/a9df228e-c886-4379-8466-027f7803cf8d

## /def
Add a new word to a custom dictionary.    
Usage:  
1. Copy the converted word to the clipboard.
2. Type /def(Space)
3. Type the original word then Return.
Registered words are saved in `$HOME/.cache/mikan/defines.txt`
## /undef
Opposite of `/def`.  
Remove an input word from a custom dictionary.  
## /reload
Reload user dictionaries.
