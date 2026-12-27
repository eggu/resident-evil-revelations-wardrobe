// What the files of the Wardrobe core share: main.cpp (startup, log), selection.cpp (Wardrobe tree and selection),
// redirect.cpp (archive open redirect and refresh), live_textures.cpp, live.cpp (live variant change), panel.cpp and
// overlay.cpp (D3D9 overlay and input). mod.h stays what the other modules see.
#pragma once
#include <windows.h>
#include <d3d9.h>
#include <string>
#include <vector>
#include "mod.h"

extern const char *const kVersion;
static const char *const kShuffle = "(shuffle)"; // shown in the panel and saved in the INI in place of a variant name
extern std::string gameRoot, costumeRoot; // the game folder (ending in \\); its Wardrobe folder
extern CRITICAL_SECTION guiLock, redirectLock;
inline bool readable(const void *p, size_t n) { return memory_readable(p, n); }

// selection.cpp
extern std::vector<std::string> transferFiles;
void costume_transfers(std::vector<Character> &characters);
extern std::vector<Character> tree; // render thread after startup
extern uint64_t scannedTree;        // the Wardrobe tree's signature at the last scan
extern const std::vector<PawnOwner> *gameOwners; // pawn folder owners from the game's player archives (first scan on)
void scan_costumes();
void rescan_costumes(); // the same, every downloaded mod's folder read again
void select_variant(const Character &ch, Costume &co, int index); // index -1 selects shuffle
void set_in_shuffle(const Character &ch, Costume &co, int index, bool in); // the Mod list's tick: in (shuffle) or not
void create_folders();
uint64_t costumes_signature();

// redirect.cpp; all of these under redirectLock
extern Redirects redirects;
extern std::vector<std::string> refreshOnce, refreshAlways;
extern std::vector<std::pair<std::string, std::string>> plainWears; // Plain archive key -> the costume archive key it wears
extern std::vector<ShuffleSet> shuffles;
extern std::vector<ShuffleDraw> shuffleDraws;
extern std::vector<std::string> bodyDraws; // the variant folder each costume's archives last came from (record_draw)
extern std::vector<std::pair<std::string, std::string>> loaded;     // archive key -> the file the game last read for it
extern std::vector<std::pair<std::string, std::string>> looseFiles; // resource path -> the loose file served for it
extern char lastLoad[160];
extern DWORD lastLoadTick;
void set_loaded(const std::string &key, const std::string &requested); // redirectLock held
std::vector<ArcEntry> archive_table(const std::string &path);
bool install_redirect();
std::string select_screen_costume(); // redirect.cpp: the costume the select screen shows now ("1010"), or empty
void install_refresh(); // redirect.cpp: waits for the game's code, then hooks its archive request ("Refresh")
std::string chara_sel_redirect(const std::string &path, const std::string &key, const std::string &variant); // chara_sel.cpp: the select screen archive to open, or empty

// body_shape.cpp
namespace figure {
struct Figure;
}
void body_shape_init(); // before the redirect: the INI's shapes
std::string body_shape_redirect(const std::string &key, const std::string &source); // the archive to open in place of `source`, or empty
std::string body_shape_source(const std::string &file); // the file a shaped archive was made from; any other file itself
void body_shape_set(const std::string &costume, const figure::Figure &f); // on the loaded model, the next loads and the INI
void body_shape_draw(const Character &ch, const Costume &co); // inside the panel's two-column table

// live_textures.cpp: the game's resource manager (sResource) and its texture objects (Revelations', in that file)
extern bool liveReady;
extern IDirect3DDevice9 *liveDevice; // render thread, valid during Present
void release_retired();
void install_live();
enum class LiveModel { Off, Missing, Loaded }; // Off: this cannot reach the game's models
LiveModel live_model(const std::string &path); // render thread
std::string put_vertices(const std::string &path, uint32_t vertices, uint32_t indices, const std::vector<uint8_t> &data); // render thread

// live_shape.cpp: a body shape put on the loaded model. A costume's shape comes from shape_of alone, which asks shapeable.
void shape_opened(const std::string &named, const std::string &file, const std::string &costume, const figure::Figure &shown); // any thread
void shape_changed(); // some costume's shape is another now
void shape_frame();   // render thread, every Present
figure::Figure shape_of(const std::string &costume);        // the costume's shape now; plain for one that may not have any
void shape_not_live(const std::string &costume); // the shape could not be put on: load it the other way

// live.cpp
extern char liveStatus[200]; // render thread: what the last selection did
void put_selection(const Character &ch, const Costume &co);
void live_frame(); // render thread, every Present

// panel.cpp
extern unsigned panelKey;
void load_settings();
void close_panel();
bool capturing();
void poll_keys();
void draw_panel();
bool note_showing(); // what the mod keys chose, shown for a moment
void draw_note();

// overlay.cpp
extern HWND gameWindow;
void install_device_capture(); // IDirect3D9::CreateDevice hook: before the game creates its device
void install_overlay(); // DirectInput capture, then the D3D9 Present/Reset chain
