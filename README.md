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
```
./dictionary/build.sh
cp -r dictionary/dic /usr/share/mikan-im
```
## Dictionary format
mikan loads `system.dic` in the dictionary directory as the system dictionary,
and other `*.dic` files as additional vocabularies for word candidates.  
`mikan-dict-compile OUTPUT [-m CONNECTION] [-i ID_DEF] [-u LID,RID,COST] LEXICON...` builds a dictionary from mozc style sources:
- `LEXICON`: lines of `reading,lid,rid,cost,surface` (tab separated is also accepted)
- `CONNECTION`: mozc `connection_single_column.txt` (optional for additional vocabularies)
- `ID_DEF`: mozc `id.def`, makes brackets and punctuations act as sentence boundaries (recommended for the system dictionary)
- `-u`: context ids and cost of unknown words (default `10,10,8000`)

# Configurations
Copy `docs/mikan.conf` to `$HOME/.config/mikan.conf` and modify it.  

# Keybinds
mikan uses vim-inspired keybinds.
- Ctrl+H/L: Select previous/next word
- Ctrl+J/K: Select previous/next word conversion candidate
- Alt+H/L: Split first/last one character from current word
- Alt+J/K: Merge previous/next and current word
- Ctrl+Alt+H/J: Take/Give one character from/to previous word
- Ctrl+Alt+L/K: Take/Give one character from/to next word
- Space: Start conversion of the whole sentence and select the next sentence candidate
- Shift+Space: Select previous sentence candidate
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
