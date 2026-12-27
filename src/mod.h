// What the Wardrobe core (wardrobe.h's files), stockings.cpp, figures.cpp, tints.cpp, parts.cpp and presets.cpp share.
#pragma once
#include <windows.h>
#include <d3d9.h>
#include <string>
#include <vector>
#include "arc.h"
#include "costumes.h"

extern char iniPath[MAX_PATH];
void log_line(const char *line);
bool read_file(const std::string &path, std::vector<uint8_t> &out);
bool read_part(const std::string &path, size_t offset, size_t size, std::vector<uint8_t> &out); // `size` bytes from `offset`
// Live textures (live_textures.cpp; read_file and read_part are redirect.cpp's). Render thread, during Present.
extern LONG panel;
bool live_ready();
bool put_texture(const std::string &path, const TexInfo &t, const uint8_t *file);
IDirect3DTexture9 *game_texture(const std::string &path); // what the game shows for a texture name now, or null
// Writes one whole mip level (DXT1 or DXT5 blocks, `size` bytes) of a live texture that has that level's size and format.
bool put_level(const std::string &path, int level, uint32_t format, int width, int height, const uint8_t *data, size_t size);
// A texture whose live content is a generated file put over it (a stocking's maps), not its archive's: the file, or
// empty (the archive's again), and how many times either was set (parts.cpp paints over the file, again after each).
void set_texture_source(const std::string &path, const std::string &file);
std::string texture_source(const std::string &path, unsigned *serial = nullptr);
// Whether a live texture is there to be written: loaded and not flagged as the loader's (put_texture leaves those alone too).
bool texture_ready(const std::string &path);
// A live texture's colour scale (four floats): reads it into `get` and, if `set` is given, replaces it.
bool texture_scale(const std::string &path, const float *set, float *get);
// The texture file as the costume's archive in the game's memory holds it: the look before anything was put over it.
bool loaded_texture(const Costume &co, const std::string &path, std::vector<uint8_t> &tex);

// Figures (figures.cpp): figure archives that carry a costume's model follow the costume's selected variant.
void figures_init(const std::string &gameArchives, const std::string &costumeRoot); // once, before the redirect
// For such a figure archive: true, and `target` is the file to open (empty: the game's own). `direct` is the
// redirect a variant folder gives for it, if any. sourceKey/sourceFile identify transferred costume resources.
bool figures_redirect(const std::string &key, const std::string &requested, const std::string &direct, std::string &target, std::string &sourceKey, std::string &sourceFile);
void figures_draw(const Character &ch); // rows in the panel's table
bool figures_light(const std::string &key, const std::string &requested, std::string &target); // a figure archive at the panel's light level
void figures_draw_light();
void figures_frame(); // every Present: the shown figure's lights follow the panel (figures.cpp live light units)
bool figures_lights_live(); // its lights are bound to live units: no Apply needed
void figures_tab(const std::string &costumeRoot, const std::vector<Character> &tree); // the panel's Figure tab
bool figures_take_jump(std::string &character, std::string &costume); // the Figure tab asked the Wardrobe tab to show this costume
void figures_presets_frame(const std::string &costumeRoot, const std::vector<Character> &tree); // every Present: figure presets on and off
bool figure_reload_viewing(); // figure_reload.cpp: a figure viewer shows a figure now
std::string figures_shown(); // figures.cpp: the shown figure ("figNN"), or empty
bool figure_shows(const std::string &figure, const std::string &character, const std::string &costume); // figure wears that costume
std::string game_main_model(const std::string &key); // figures.cpp: the main model's path in the game's archive `key` (render thread)
// scenes.cpp: the path the costume's texture has in the character's Plain archive while Plain wears that costume, or
// empty (render thread): the live parts and tints of the costume go there too.
std::string plain_alias(const std::string &character, const std::string &costume, const std::string &texture);
// scenes.cpp: Plain's own cutscene face map while Plain wears the costume (plain_scene_face), or empty.
std::string plain_scene_alias(const std::string &character, const std::string &costume, const std::string &texture);
std::string redirect_target(const std::string &key); // redirect.cpp: the selected variant's file for an archive, or empty
// scenes.cpp: a Plain scene (ev100_02, ev115_00) composed with the selected Plain variants; false when it is not one or none is selected
// scenes.cpp: the Plain archive wearing another costume (plain_compose.h); false when Plain wears none
bool plain_redirect(const std::string &key, const std::string &requested, std::string &target);
bool scenes_redirect(const std::string &key, const std::string &requested, std::string &target);
// scenes.cpp: a cutscene face (evfplNN) with the face textures of the variant its costume wears; false when it is not one
bool faces_redirect(const std::string &key, const std::string &requested, std::string &target);
bool npc_scenes_redirect(const std::string &key, const std::string &requested, std::string &target); // story bodies in cutscenes
void npc_wears_draw(const Character &ch); // the Figure tab's rows: what each story body wears in cutscenes
bool memory_readable(const void *p, size_t n);       // main.cpp
std::vector<std::pair<BYTE *, std::string>> light_units(); // live.cpp: live light units (uInfiniteLight...) and their class names
bool units_alive(const std::vector<BYTE *> &units);  // live.cpp: any of them still on the game's unit lines
// Figure reload (figure_reload.cpp): a mod chosen while a figure viewer shows a figure loads that figure again.
void figure_reload_install();
// cache.cpp: Wardrobe\_cache kept under [Cache] LimitMB, least recently used first (cache_evict.h)
void cache_init();                           // at start: on a thread of its own
void cache_added(const std::string &file);   // a new cache file was written: past the limit, the check runs again
bool cache_clear();                          // every cache file not in use goes (on a thread); false while a check runs
std::string cache_status();                  // the last "Clear cache" result, for the panel
bool cache_file(const std::string &path);    // the file is in Wardrobe\_cache
bool source_info(const std::string &file, WIN32_FILE_ATTRIBUTE_DATA &info); // size and time for a made archive's name (a cache file: no time)
void cache_info(uint64_t &bytes, unsigned &files, uint64_t &limit); // as of the last scan and new files since
void cache_set_limit(int mb);                // saved to [Cache] LimitMB, applied at once; 0: no limit
uint64_t stockings_looks_bytes();            // the generated stockings' looks (their own cache, stocking_cache.h)
bool figure_reload_request(const char *why = "panel"); // false when no figure is shown; true: it reloads within a few frames (logged with why)
bool figure_reload_pending(); // a requested reload has not finished yet

// Stockings (stockings.cpp): one spec per costume (stockings.h) over the selected compatible variant; empty is none.
// The old virtual variant name is retained only for INI migration.
static const char *const kStockingsVariant = "custom";
bool stockings_has(const std::string &character, const std::string &costume);
bool stockings_hands_covered(const std::string &texture); // a body stocking's covered hands are on this live texture now
bool stockings_glove_colour(const std::string &character, const std::string &costume, uint8_t rgb[3]); // gloves on now: their base colour
std::string stockings_state(const std::string &character, const std::string &costume);
bool stockings_set(const std::string &character, const std::string &costume, const std::string &spec); // false: not a spec this costume can make
// Glasses (stockings.cpp, from the costume's stockings data): hidden through a patched model at the next scene load.
bool glasses_available(const std::string &character, const std::string &costume);
bool glasses_hidden(const std::string &character, const std::string &costume);
bool glasses_set(const std::string &character, const std::string &costume, bool hide); // true when it changed; the caller refreshes
void glasses_draw(const Character &ch, const Costume &co);
void clothes_draw(const Character &ch, const Costume &co); // clothes.cpp: developer option ([Dev] HideClothes=1), else nothing
int put_model_indices(const std::string &path, const std::vector<uint16_t> &want, const std::vector<uint16_t> &other); // live_textures.cpp
void stockings_scan(const std::string &root, const std::vector<Character> &tree);
void stockings_draw(const Character &ch, const Costume &co); // inside the panel's two-column table, after the costume's row
void stockings_frame(const std::vector<Character> &tree);    // every Present
void stockings_invalidate();                                 // the costume's own textures were put back over the stockings

// Parts (parts.cpp): a costume with a _parts folder gets a colour per part (a group of textures, whole or through a
// label mask), put onto the DXT blocks of whichever of its textures the game has loaded, in any variant.
void parts_scan(const std::string &root, const std::vector<Character> &tree);
void parts_draw(const Character &ch, const Costume &co); // inside the panel's two-column table, after the costume's rows
struct SkinPaint;
bool parts_skin_original(const Costume &co);
std::string parts_suit_section(const Character &ch, const Costume &co); // the INI section of the worn mod's own parts; empty: it has none
std::string parts_skin_stamp(const std::string &character, const std::string &costume);
std::vector<SkinPaint> parts_skin_paints(const std::string &character, const std::string &costume, const std::string &texture);
void parts_frame(const std::vector<Character> &tree);    // every Present
void parts_invalidate();
bool parts_owns(const std::string &character, const std::string &costume, const std::string &texture); // Parts paints it now (Repaint not)
std::string parts_of_texture(const std::string &character, const std::string &costume, const std::string &texture); // part names, for the Tint list                                 // textures were put over by a variant switch: paint again from the loaded files

// Tints (tints.cpp): for every costume, an RGB multiplier over the colour scale of any texture of its archives.
void tints_init(); // once, before the first scan
// selection.cpp: Revelations' costume archives (chara\pl\pl<NNNN>\pl<NNNN>.arc): a file name's path, and the names
std::string game_archive(const std::string &file);
std::vector<std::string> game_costume_files();
// redirect.cpp: whether the file the game last read for an archive key is the game's own (true when none was read):
// a mod's or a composed archive is not
bool loaded_stock(const std::string &key);
int load_order(const std::string &key); // redirect.cpp: where the archive is among those read (the newest last), -1 when not
void tints_scan(const std::vector<Character> &tree);
void tints_draw(const Character &ch, const Costume &co); // inside the panel's two-column table, after the costume's rows
void tints_frame(const std::vector<Character> &tree);   // every Present, after stockings_frame
void tints_invalidate();                                  // live textures took their files' texels again: repaint

void stockings_redirects(const std::string& root,const std::vector<Character>& tree,Redirects& redirects);
std::string stockings_figure_file(const std::string &file); // the figure viewer's patched archive made from a costume archive, else empty
// A costume's stockings look for archives made away from the costume (Plain wearing it): its leg texture names and the
// folder of the look's generated maps (bm.tex, mm.tex, nm.tex; maybe not made yet).
struct StockingLook {
    std::string character, costume, diffuse, specular, normal, folder;
    std::vector<std::pair<std::string, std::string>> more; // more textures it stands in for, with their files: the body's
                                                           // maps and the decals it hides, when the look has a body
};
void publish_stocking_looks(std::vector<StockingLook> looks); // redirect.cpp: kept for scenes.cpp (any thread)
std::vector<StockingLook> stocking_looks();
void wardrobe_refresh(const Character& ch,const Costume& co);
bool loaded_archive(const Costume& co,const std::string& expected,bool prefix=false);
void wardrobe_redirect(const Costume& co); // selection.cpp: the redirect table again, textures left as they are

void tints_restore_for(const Character& ch,const Costume& co);
// Costume presets (presets.cpp): a costume's named looks, each with its mod; rows in the panel's table after the mod's.
void presets_draw(const std::string& root,const Character& ch,const Costume& co);
bool select_mod(const Character &ch, const Costume &co, const std::string &name); // selection.cpp: false when it has no such mod
void presets_frame(const std::string& root,const std::vector<Character>& tree); // every Present: "(shuffle)" draws at a scene load
// selection.cpp: folder names are in the system's code page, the panel and the clipboard in UTF-8.
std::string utf8(const std::string &ansi);
std::string ansi(const std::string &utf8);
void presets_reload(); // selection.cpp: Parts and Tint read their INI sections again
// The Mod list went from one choice to another ("(shuffle)" is one): the Repaint of `from` is put away, that of `to` taken out.
void presets_variant_changed(const Character &ch, const Costume &co, const std::string &from, const std::string &to);
std::string shuffle_worn(const std::string &costume); // redirect.cpp: the variant a shuffling costume was drawn as last, or empty
unsigned costume_opens(const Costume& co); // redirect.cpp: how often the game has opened the costume's archives

bool archive_loaded_from(const std::string& key,const std::string& file);
