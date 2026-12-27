# RERev Wardrobe

For Resident Evil Revelations (PC Steam). Change each character's costume and costume mods from an in-game panel, without overwriting game files. You can also recolor parts of the original costumes, repaint their textures and adjust the women's body shape, and save these choices as presets.

[한국어](README.md)

## Requirements

- Resident Evil Revelations, Steam PC version (current Steam build)
- A 32-bit ASI loader in the game folder. If you use FusionFix, you already have one. Otherwise see [Installing an ASI loader](#installing-an-asi-loader).

## Installing an ASI loader

Skip this if the game folder (the folder with `rerev.exe`) already has `winmm.dll`.

1. Open the Ultimate ASI Loader releases page: https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases
2. From the latest release, download **`Ultimate-ASI-Loader.zip`** (the 32-bit one, without `_x64`).
3. Copy `dinput8.dll` from the archive into the game folder and rename it to **`winmm.dll`**.

## Installation

1. Close the game.
2. In your Steam library, right-click Resident Evil Revelations and choose **Manage → Browse local files** to open the game folder.
3. Extract the `scripts` and `Wardrobe` folders from the archive into the game folder. When asked to merge folders, choose **Yes**. `RERev.Wardrobe.asi` must end up in the `scripts` folder.
4. Start the game.

## Usage

Press **F8** in game to open and close the panel. To use another key, change `PanelKey` under `[Keys]` in `scripts\RERev.Wardrobe.ini` (`F1`–`F24` or a single letter or digit) and restart the game.

The panel is in Korean or English, following the Windows language. **Language** on the **Settings** tab changes it.

**Wardrobe tab**

- Pick a character and a costume, then a variant from the **Mod** list. `original` is the game's own costume; the others are mods you added. `(shuffle)` picks `original` or one of the mods at random each time the game loads that costume (when there is at least one mod). Untick a variant in the list to leave it out of the shuffle. After adding or changing mods while the game runs, press **Rescan**.
- On the character select screen, the **-** and **=** keys pick the previous and the next mod without opening the panel. Change them with `PreviousModKey` and `NextModKey` under `[Keys]` in `scripts\RERev.Wardrobe.ini`, or turn one off with `off` (applied when the game restarts).
- **Preset**: saves and restores the costume's mod, body shape, parts and repaint together. Type a name and press **Save as** to make one. **Random** applies one of your presets, and `(shuffle)` picks another each time the game loads the costume. **Export** and **Import** pass presets through the clipboard. Presets are kept in `Wardrobe\_presets`, and are also offered on the same character's other costumes that can wear their mod.
- The character select screen model changes right away. During gameplay, the costume changes when the game loads it again (the next stage or scene load).
- **Body shape** (Jill, Jessica and Rachael): sliders for bust, waist, hips, thighs and calves. Clothes follow the body. The model changes as you move a slider, on the character select screen and during gameplay. The shape is kept for the costume, whatever mod it wears; **Reset** returns the original body. Far from 100%, loose clothes or gear may pass through the body when moving.
- **Parts**: change the color and opacity of each part of an original costume (`original`: clothes, gear, hair and so on). With `original` selected, expand **skin** to adjust the exposed skin too. Right-click a name to reset it.
- **Repaint**: paint a texture of the current costume in any color, white included. Colors are remembered separately for each mod. **tint** mode multiplies the texture's colors instead. Textures handled by Parts on an original costume are not repainted.

Parts and Repaint show right away. Your choices are saved in `scripts\RERev.Wardrobe.ini`.

**Settings tab**: the language, the panel key, version and log file, and the cache. Archives that Wardrobe composes are kept in `Wardrobe\_cache`. When the folder grows past the limit (`LimitMB` under `[Cache]`, 4096 MB by default, 0 for no limit), the least recently used files are deleted first. Two minutes after your last change, older copies made for earlier body shapes are deleted too; the last one before the current is kept. **Clear cache** deletes every file the game is not using right now; they are made again when needed.

### Wearing a mod on another costume

A costume mod also appears in the Mod lists of the same character's other costumes as `<mod name> (<costume name>)`. For example, a mod for Jill's Diver (1010) is listed on Beach (1110), Scuba Gear (1210) and Pirate (1310) as `<mod name> (Diver)`. The chosen costume keeps its motions and game data; only the model and textures come from the mod. Only mods whose skeleton matches both costumes are listed.

## Adding costume mods

Costume mods go into the Wardrobe folder instead of overwriting game files, so you can switch each one on and off from the panel.

1. Download a costume mod and **extract** it with 7-Zip or Windows (right-click → Extract). `.zip`, `.7z` and `.rar` files cannot be read as they are.
2. Move the extracted folder as it is into `Wardrobe\_mods` in the game folder (create the folder if it is missing). Example: `Wardrobe\_mods\My Costume Mod\…`. Even if the mod's instructions say to copy it into `nativePC`, do not rearrange its files or copy them into the game folder.
3. Start the game, press **F8**, pick the character and costume the mod changes, and select the mod in the **Mod** list. It is listed by folder name; a mod with several options is listed once per option. If the mod includes files for the character select screen, they are used too.

If a mod does not appear in the list:

- It was not extracted, or its folder is not directly inside `Wardrobe\_mods`.
- It is not a costume mod (a DLL/ASI tool, or a game-wide sound or texture pack). Install it as its own instructions say.
- Game-wide packs that change many costumes at once (9 or more) are not added.
- If you changed files inside a mod folder while the game was running, press **Rescan** in the panel.

Alternatively, put a mod's `.arc` file into a folder you create:

```
Wardrobe\<character>\<costume number>\<mod name>\pl<costume number>.arc
```

Example: `Wardrobe\jill\1010\My Mod\pl1010.arc`. Keep the `.arc` file name as it is in the mod; the panel shows the mod folder's name. Character and costume folder names:

| Character | Costume numbers |
|---|---|
| `chris` | `1000`, `1100`, `1200`, `1300`, `1400` |
| `jill` | `1010`, `1110`, `1210`, `1310` |
| `parker` | `1020`, `1120`, `1220`, `1420` |
| `jessica` | `1030`, `1130`, `1230`, `1330` |
| `keith` | `1040`, `1140`, `1240` |
| `quint` | `1050`, `1150`, `1250` |
| `obrian` | `1060` |
| `raymond` | `1070` |
| `morgan` | `1080` |
| `norman` | `1090` |
| `rachael` | `10a0` |
| `hunk` | `10b0` |

The `_parts` folders hold the Parts data; do not delete them.

## Known limitations

- Parts is available only for the game's original costumes. Costume mods are not split into parts, so Repaint paints the whole chosen texture in one color.
- When presets are shuffled, colors change at once but the mod's model changes the next time the costume loads.
- If the game executable is not the expected version, the instant select screen update and costume reload turn off, and a changed costume shows the next time the game loads it.

## Uninstall

Close the game and delete `RERev.Wardrobe.asi`, `RERev.Wardrobe.ini`, `RERev.Wardrobe.log` and `RERev.Wardrobe.log.prev` from the `scripts` folder. If you do not need your mods and presets any more, also delete the `Wardrobe` folder in the game folder. The game's own files are never changed.

## Reporting problems

Reports go to the **Bugs** tab of this mod's Nexus Mods page.

1. Play until the problem happens, then close the game.
2. Before starting the game again, zip these files from the `scripts` folder, upload the zip somewhere like Google Drive and put the share link in your report (the log is rewritten each time the game starts):
   - `RERev.Wardrobe.log`
   - `RERev.Wardrobe.ini`
3. Describe what you saw, the character, costume and mod you picked, and any other mods you use. Screenshots help.

The files contain only game and mod data (settings, an activity log and file paths).

## Building

On macOS or Linux you need Python 3, a host C++ compiler and the MinGW-w64 i686 compilers (`i686-w64-mingw32-gcc`, `i686-w64-mingw32-g++`). Dear ImGui and MinHook are in the `vendor` folder.

```sh
python3 build.py
```

This runs the host tests, then builds `dist/RERev.Wardrobe.asi`. The Parts data is made from the game's archives:

```sh
uv run --with pillow --with numpy python tools/rerev_parts.py "<game folder>/nativePC/archive/game/chara/pl" <output folder>
```

See `LICENSE` and `THIRD_PARTY_LICENSES.txt` for licenses.
