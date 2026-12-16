// The RE5 Wardrobe modules not ported to Revelations yet (local/PLAN.md has the order): each entry point does nothing,
// so the panel, the scan and the redirect stay RE5 Wardrobe's own code. A ported module replaces its block here.
#include "wardrobe.h"

// live.cpp: a variant change put on the running game (live_textures.cpp is ported; the model swap and the unit walk
// are RE5's: live.cpp still names RE5's resource manager)
char liveStatus[200];
// put_selection for the native preview is in redirect.cpp.
void live_frame() {}
void release_retired() {}

// presets.cpp: named looks per mod (needs Parts and Tint first)
void presets_draw(const std::string &, const Character &, const Costume &) {}
void presets_frame(const std::string &, const std::vector<Character> &) {}
std::string presets_worn(const Character &, const Costume &) { return ""; }
void presets_variant_changed(const std::string &, const Character &, const Costume &, const std::string &, const std::string &, bool) {}


// stockings.cpp, clothes.cpp: generated stockings, glasses and the clothes option (RE5 costumes' meshes); Parts asks
// whether stockings cover the hands: they never do
void stockings_scan(const std::string &, const std::vector<Character> &) {}
void stockings_draw(const Character &, const Costume &) {}
void stockings_frame(const std::vector<Character> &) {}
void stockings_redirects(const std::string &, const std::vector<Character> &, Redirects &) {}
bool stockings_hands_covered(const std::string &) { return false; }
bool stockings_glove_colour(const std::string &, const std::string &, uint8_t[3]) { return false; }
void glasses_draw(const Character &, const Costume &) {}
void clothes_draw(const Character &, const Costume &) {}

// figures.cpp, scenes.cpp: the figure viewer and RE5's Plain and story-body cutscenes
bool figures_redirect(const std::string &, const std::string &, const std::string &, std::string &, std::string &, std::string &) { return false; }
bool figures_light(const std::string &, const std::string &, std::string &) { return false; }
bool figures_take_jump(std::string &, std::string &) { return false; }
void figures_frame() {}
void figures_presets_frame(const std::string &, const std::vector<Character> &) {}
std::string plain_alias(const std::string &, const std::string &, const std::string &) { return ""; }
std::string plain_scene_alias(const std::string &, const std::string &, const std::string &) { return ""; }
bool plain_redirect(const std::string &, const std::string &, std::string &) { return false; }
bool scenes_redirect(const std::string &, const std::string &, std::string &) { return false; }
bool faces_redirect(const std::string &, const std::string &, std::string &) { return false; }
bool npc_scenes_redirect(const std::string &, const std::string &, std::string &) { return false; }
