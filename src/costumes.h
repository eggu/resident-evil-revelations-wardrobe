// Pure costume-folder logic (no Windows calls) so tests/test_costumes.cpp can run on the host.
// Folder layout: <root>\<character>\<costume>\<variant>\*.arc
#pragma once
#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

struct Variant {
    std::string name;
    std::vector<std::string> files; // archive file names inside the variant folder
    std::string folder;             // the folder the files are in when it is not the variant's own name
    std::vector<std::string> events = {}; // cutscene archives in the variant's event\ folder that belong to its costume
    std::string wears = {};               // Plain only: the costume it wears instead, as that costume is selected
    std::string mod = {};  // a downloaded mod's variant (mod_packages.h): its folder under the Wardrobe folder
                           // ("_mods\\<folder>"), files and events as paths in it
    std::vector<std::string> loose = {}; // a mod's loose sound files the game lacks (its new voice), paths in the mod
    bool bikini = false; // isolated swimsuit atlas
    bool noShuffle = false;               // left out of (shuffle) by its tick in the panel's Mod list
};
// The folder a variant's file names are relative to.
inline std::string variant_dir(const std::string &root, const std::string &character, const std::string &costume, const Variant &v) {
    return root + "\\" + (v.mod.empty() ? character + "\\" + costume + "\\" + (v.folder.empty() ? v.name : v.folder) : v.mod);
}
struct Costume {
    std::string name;
    std::vector<Variant> variants;
    int selected = 0;
    bool shuffle = false; // a random variant, original included, each time the game loads the costume
};
struct Character {
    std::string name;
    std::vector<Costume> costumes;
};
// lower-cased archive file name -> paths the game may open instead (several only when the costume shuffles)
typedef std::vector<std::pair<std::string, std::vector<std::string>>> Redirects;

inline std::string lower(std::string s) {
    for (char &c : s)
        c = (char)tolower((unsigned char)c);
    return s;
}
// Lower-cased file name of a path when it is an .arc file, otherwise empty.
// Revelations' character select screen has archives of the costumes' names (archive\gui\chara_sel\pl1000.arc, other
// models): those are never a costume's, so they have no key.
inline std::string arc_key(const std::string &path) {
    size_t slash = path.find_last_of("\\/");
    std::string name = lower(slash == std::string::npos ? path : path.substr(slash + 1));
    std::string folder = lower(path.substr(0, slash == std::string::npos ? 0 : slash + 1));
    std::replace(folder.begin(), folder.end(), '/', '\\');
    if (folder.find("chara_sel\\") != std::string::npos)
        return std::string();
    return name.size() > 4 && name.compare(name.size() - 4, 4, ".arc") == 0 ? name : std::string();
}
// Redirect key for a loose sound file the game opens ("...\\nativePC\\sound\\a\\b.sngw" -> "sound\\a\\b.sngw"),
// otherwise empty. Never an archive's key: those have no folder.
inline std::string loose_key(const std::string &path) {
    std::string low = lower(path);
    std::replace(low.begin(), low.end(), '/', '\\');
    const std::string game = "nativepc\\";
    size_t at = low.rfind(game + "sound\\");
    return at == std::string::npos ? std::string() : low.substr(at + game.size());
}
// Archive key for a path the game's load manager asks for, e.g. "Image\\Archive\\uPl01ShebaCos3" (no extension).
inline std::string request_key(const std::string &path) {
    size_t slash = path.find_last_of("\\/");
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    return name.empty() ? name : lower(name) + ".arc";
}
// Variants added to a costume: all of them but original.
inline int added_variants(const Costume &c) {
    int n = 0;
    for (const Variant &v : c.variants)
        n += lower(v.name) != "original" && v.folder.empty();
    return n;
}
// The entry `step` (-1, 1) from `at` in a list of `count`, around its ends.
inline size_t step_choice(size_t at, size_t count, int step) { return count ? (at + (step < 0 ? count - 1 : 1)) % count : 0; }
// The saved variant if it still exists, otherwise "original" (always present after a scan), otherwise the first one.
inline int pick_variant(const Costume &c, const std::string &wanted) {
    int original = 0;
    for (size_t i = 0; i < c.variants.size(); i++) {
        if (!wanted.empty() && lower(c.variants[i].name) == lower(wanted))
            return (int)i;
        if (lower(c.variants[i].name) == "original")
            original = (int)i;
    }
    return original;
}
// Character and costume folder for a player costume archive of the game (uPl<nn><Name><Costume>.arc), so the
// folders can be created from the game's own files. False for any other file.
struct Slot {
    std::string character, costume;
    int code = 0; // the game's character number: uPl01... is 1
};
// Story and NPC bodies that are a Wardrobe costume (local/jill-wesker-scenes.md): figures and cutscenes draw them
// from their own folder, with the costume's maps under the same names there. By model folder:
// em85 Excella's NPC body (fig06, story scenes); em80 story and Lost in Nightmares Wesker (fig05, scenes; the
// Midnight costume is his coat model with these maps); pl08 story Jill (fig04, scenes) and pl07 the masked Jill (scenes),
// both in the Battle Suit's maps.
struct NpcCostume {
    const char *folder, *character, *costume;
};
inline constexpr NpcCostume kNpcCostumes[] = {
    {"pawn\\em\\em85\\", "excella", "Tricell"},
    {"pawn\\em\\em80\\", "wesker", "Midnight"},
    {"pawn\\pl\\pl08\\", "jill", "Battle Suit"},
    {"pawn\\pl\\pl07\\", "jill", "Battle Suit"},
};
// A figure's or a scene's actor (its model path) that is a Wardrobe costume's story/NPC body.
inline bool npc_figure_costume(const std::string &model, std::string &character, std::string &costume) {
    std::string low = lower(model);
    for (const NpcCostume &n : kNpcCostumes)
        if (low.compare(0, strlen(n.folder), n.folder) == 0)
            return character = n.character, costume = n.costume, true;
    return false;
}
// The names a costume's texture also has on those bodies (and on the Battle Suit's second model, pl17, whose maps are
// the story Jill's): parts and tints go onto each. Prefixes compared without case; the rest of the name is kept.
// Host-checked: the copies are the same maps (pl14/pl08/pl07 Jill face/body 9 bytes apart, pl15/em80 em8000 identical,
// pl1e/em85 per stocking_model).
struct TextureAlias {
    const char *character, *costume, *from, *to;
};
inline constexpr TextureAlias kTextureAliases[] = {
    {"excella", "Tricell", "pawn\\pl\\pl1e\\model\\em8500_", "pawn\\em\\em85\\model\\em8500_"},
    {"jill", "Battle Suit", "pawn\\pl\\pl14\\model\\pl0800_", "pawn\\pl\\pl17\\model\\pl0800_"},
    {"jill", "Battle Suit", "pawn\\pl\\pl14\\model\\pl0800_", "pawn\\pl\\pl08\\model\\pl0800_"},
    {"jill", "Battle Suit", "pawn\\pl\\pl14\\model\\pl0800_", "pawn\\pl\\pl07\\model\\pl0800_"},
    {"wesker", "Midnight", "pawn\\pl\\pl15\\model\\em80", "pawn\\em\\em80\\model\\em80"},
};
inline std::vector<std::string> texture_aliases(const std::string &character, const std::string &costume, const std::string &texture) {
    std::vector<std::string> out;
    std::string low = lower(texture);
    for (const TextureAlias &a : kTextureAliases) {
        size_t n = strlen(a.from);
        if (character == a.character && costume == a.costume && low.size() > n && low.compare(0, n, lower(a.from)) == 0)
            out.push_back(a.to + texture.substr(n));
    }
    return out;
}
// A Plain cutscene (ev100_02, ev115_00) draws Plain's own face model (evf0110/evf0010) with Plain's face map, whatever
// Plain wears: the worn costume's face map is the same layout (host: mean difference 3-8 of 255), so its face parts and
// tints go there too. Sheva's costumes name it pl0100_00Face_BM, Chris's pl00Face_BM. Its eye model's map likewise (the
// irises in cutscenes): Sheva's evf0100_05_BM is Plain's evf0110_05_BM (host: byte-identical), Chris's evf0000_06_BM
// (pl1000_16eye_BM in Safari) Plain's evf0010_06_BM (160 bytes apart).
inline std::string plain_scene_face(const std::string &character, const std::string &texture) {
    std::string base = lower(texture.substr(texture.find_last_of('\\') + 1));
    if (character == "sheva" && base == "pl0100_00face_bm")
        return "pawn\\pl\\pl0d\\model\\pl0d00_00Face_BM";
    if (character == "sheva" && base == "evf0100_05_bm")
        return "pawn\\pl\\pl0d\\model\\evf0110_05_BM";
    if (character == "chris" && base == "pl00face_bm")
        return "pawn\\pl\\pl03\\model\\pl0300_00Face_BM";
    if (character == "chris" && (base == "evf0000_06_bm" || base == "pl1000_16eye_bm"))
        return "pawn\\pl\\pl03\\model\\evf0010_06_BM";
    return "";
}
// Every other name a costume's texture is drawn under now: Plain's renamed copy and Plain's cutscene face (plain:
// painted from Plain's loaded archive), then the story/NPC bodies' names. Each once; none that is a texture of its own
// in some costume's data (`owned`, e.g. Excella's parts.ini lists the em85 maps itself).
struct TextureCopy {
    std::string path;
    bool plain;
};
template <class Owned>
std::vector<TextureCopy> texture_copies(const std::string &character, const std::string &costume, const std::string &texture, const std::string &plainLook,
                                        const std::string &plainScene, Owned owned) {
    std::vector<TextureCopy> out;
    auto add = [&](const std::string &path, bool plain) {
        if (path.empty() || lower(path) == lower(texture) || owned(path))
            return;
        for (const TextureCopy &c : out)
            if (lower(c.path) == lower(path))
                return;
        out.push_back({path, plain});
    };
    add(plainLook, true), add(plainScene, true);
    for (const std::string &alias : texture_aliases(character, costume, texture))
        add(alias, false);
    return out;
}
// Revelations keeps each costume in one archive, nativePC\archive\game\chara\pl\pl<NNNN>\pl<NNNN>.arc (its voices in
// pl<NNNN>_<LANG>.arc beside it). The number is 1, the costume set, the character, 0 in hex (pl1310: set 3, Jill),
// matched by the face maps and texture names (local/PLAN.md). pl11a0, pl1320 and pl15a0 have no model of their own
// (about 2 MB, no colour map): left out.
struct RevCharacter {
    char digit;
    const char *name;
};
inline constexpr RevCharacter kRevCharacters[] = {
    {'0', "chris"},   {'1', "jill"},    {'2', "parker"}, {'3', "jessica"}, {'4', "keith"},   {'5', "quint"},
    {'6', "obrian"},  {'7', "raymond"}, {'8', "morgan"}, {'9', "norman"},  {'a', "rachael"}, {'b', "hunk"},
};
inline constexpr const char *kRevCostumes[] = {
    "1000", "1010", "1020", "1030", "1040", "1050", "1060", "1070", "1080", "1090", "10a0", "10b0", "1100", "1110", "1120",
    "1130", "1140", "1150", "1200", "1210", "1220", "1230", "1240", "1250", "1300", "1310", "1330", "1400", "1420",
};
inline bool costume_slot(const std::string &file, Slot &out) {
    std::string key = arc_key(file); // "pl1310.arc"
    if (key.size() != 10 || key.compare(0, 2, "pl") != 0)
        return false;
    std::string number = key.substr(2, 4);
    bool known = false;
    for (const char *c : kRevCostumes)
        known = known || number == c;
    for (int i = 0; known && i < (int)(sizeof kRevCharacters / sizeof *kRevCharacters); i++)
        if (kRevCharacters[i].digit == number[2])
            return out = Slot{kRevCharacters[i].name, number, i}, true;
    return false;
}
// A player costume archive of another costume in a variant's folder: some mods ship several costumes' archives in one
// folder (Sheva's BSAA "N" brings Tribal's uPl01ShebaCos1 and its figure). Only the costume they belong to takes them.
inline bool foreign_archive(const std::string &file, const std::string &costume) {
    Slot s;
    return costume_slot(file, s) && lower(s.costume) != lower(costume);
}
// The costume a variant folder lends one of its archives to: Plain was part of BSAA before it had a folder of its own, so a
// BSAA mod folder's *Plain.arc still dresses Plain, as a variant of the same name. Empty for any other file.
inline std::string lent_costume(const std::string &file, const std::string &costume) {
    Slot s;
    return lower(costume) == "bsaa" && costume_slot(file, s) && s.costume == "Plain" ? s.costume : std::string();
}
// Adds the lent archives to the costumes they dress: a variant of the same name whose folder is the lender's
// ("..\\BSAA\\N": the path keeps the borrower's costume folder, so its draws stay its own), unless the costume has a
// folder of that name. ponytail: a lent variant is a borrowed folder, so shuffle does not draw it.
inline void lend_variants(Character &ch) {
    for (const Costume &from : ch.costumes)
        for (const Variant &v : from.variants)
            for (const std::string &file : v.files) {
                std::string to = lent_costume(file, from.name);
                auto co = std::find_if(ch.costumes.begin(), ch.costumes.end(), [&](const Costume &c) { return c.name == to; });
                if (to.empty() || !v.folder.empty() || !v.mod.empty() || co == ch.costumes.end()) // a mod's Plain is its own variant
                    continue;
                std::string folder = "..\\" + from.name + "\\" + v.name;
                auto same = std::find_if(co->variants.begin(), co->variants.end(), [&](const Variant &w) { return lower(w.name) == lower(v.name); });
                if (same == co->variants.end())
                    co->variants.push_back(Variant{v.name, {file}, folder});
                else if (same->folder == folder)
                    same->files.push_back(file);
            }
}
// Plain left at original follows the selected BSAA mod when that mod ships a Plain archive: the index of the Plain
// variant of that name (lent_variants made it), or -1. A selection of Plain's own wins. ponytail: a shuffling BSAA
// is not followed.
inline int plain_follows(const Character &ch, const Costume &co) {
    auto bsaa = std::find_if(ch.costumes.begin(), ch.costumes.end(), [](const Costume &c) { return lower(c.name) == "bsaa"; });
    if (co.name != "Plain" || co.shuffle || co.selected < 0 || co.selected >= (int)co.variants.size() ||
        lower(co.variants[co.selected].name) != "original" || bsaa == ch.costumes.end() || bsaa->shuffle ||
        bsaa->selected < 0 || bsaa->selected >= (int)bsaa->variants.size())
        return -1;
    const Variant &mod = bsaa->variants[bsaa->selected];
    if (std::none_of(mod.files.begin(), mod.files.end(), [&](const std::string &f) { return lent_costume(f, bsaa->name) == co.name; }))
        return -1;
    for (size_t i = 0; i < co.variants.size(); i++)
        if (lower(co.variants[i].name) == lower(mod.name))
            return (int)i;
    return -1;
}
// ---- Plain wearing another costume ----
// Plain can wear any original costume of its character, as that costume is selected (its mod or the game's own), made
// when the game opens the Plain archive (plain_compose.h). ponytail: Lost in Nightmares is left out (Chris's Ep1 joint
// set was not checked).
struct PlainLook {
    const char *character, *costume, *archive; // the archive the costume's model is taken from
};
static const PlainLook kPlainLooks[] = {
    {"sheva", "BSAA", "upl01shebanormal.arc"},  {"sheva", "Tribal", "upl01shebacos1.arc"},   {"sheva", "Clubbin", "upl01shebacos2.arc"},
    {"sheva", "Business", "upl01shebacos3.arc"}, {"sheva", "Fairy Tale", "upl01shebacos4.arc"}, {"chris", "BSAA", "upl00chrisnormal.arc"},
    {"chris", "Safari", "upl00chriscos1.arc"},   {"chris", "STARS", "upl00chriscos2.arc"},     {"chris", "Warrior", "upl00chriscos3.arc"},
    {"chris", "Heavy Metal", "upl00chriscos4.arc"}};
inline std::string plain_archive(const std::string &character) {
    return character == "sheva" ? "upl01shebaplain.arc" : character == "chris" ? "upl00chrisplain.arc" : "";
}
// Adds to the character's Plain costume a choice for each costume it can wear, unless it has a folder of that name.
inline void add_plain_looks(Character &ch) {
    auto plain = std::find_if(ch.costumes.begin(), ch.costumes.end(), [](const Costume &c) { return c.name == "Plain"; });
    for (const PlainLook &look : kPlainLooks)
        if (plain != ch.costumes.end() && ch.name == look.character &&
            std::none_of(plain->variants.begin(), plain->variants.end(), [&](const Variant &v) { return lower(v.name) == lower(look.costume); }))
            plain->variants.push_back(Variant{look.costume, {}, "", {}, look.costume});
}
// Every archive key a costume's variants can replace.
inline std::vector<std::string> costume_keys(const Costume &c) {
    std::vector<std::string> keys;
    // Original is a logical key, never a redirect to a nonexistent original folder.
    Slot slot;
    std::string body = "pl" + lower(c.name) + ".arc";
    if (costume_slot(body, slot))
        keys.push_back(body);
    for (const Variant &v : c.variants)
        for (const std::string &file : v.files) {
            std::string key = arc_key(file);
            bool seen = foreign_archive(file, c.name);
            for (const std::string &k : keys)
                seen = seen || k == key;
            if (!seen)
                keys.push_back(key);
        }
    return keys;
}
// ---- Cutscene archives: a variant's event\ folder ----
// Cutscene faces load from event\evfplNN.arc, NN being the pawn folder of the costume worn (Tribal Sheva's pl12 ->
// evfpl12); a few scene archives (evNNN_NN.arc) carry player models of their own. Only the costume whose pawn
// folders an archive's models are in takes it: never another costume's, never one shared by two costumes.
inline bool event_archive(const std::string &key) {
    return key.size() > 6 && key.compare(0, 2, "ev") == 0 && (key.compare(0, 5, "evfpl") == 0 || isdigit((unsigned char)key[2]));
}
// The player pawn folder of a model path ("pawn\pl\pl12\model\evf0100" -> "pl12"), or empty.
inline std::string pawn_folder(const std::string &model) {
    std::string low = lower(model);
    size_t end = low.find('\\', 8);
    return low.compare(0, 8, "pawn\\pl\\") == 0 && end != std::string::npos ? low.substr(8, end - 8) : std::string();
}
struct PawnOwner {
    std::string folder;
    Slot slot;
    bool shared = false; // two costumes use the folder (pl04: Chris's Lost in Nightmares and Josh): no owner
};
// Records the costume of a game player archive (costume_slot) for each pawn folder its models are in.
inline void add_pawn_owners(std::vector<PawnOwner> &owners, const Slot &slot, const std::vector<std::string> &models) {
    for (const std::string &model : models) {
        std::string folder = pawn_folder(model);
        if (folder.empty())
            continue;
        auto o = std::find_if(owners.begin(), owners.end(), [&](const PawnOwner &p) { return p.folder == folder; });
        if (o == owners.end())
            owners.push_back(PawnOwner{folder, slot});
        else if (o->slot.character != slot.character || lower(o->slot.costume) != lower(slot.costume))
            o->shared = true;
    }
}
// Whether a cutscene archive with these models belongs to the character's costume: every player model is in a pawn
// folder of that costume alone (ev100_02 carries Chris's and Sheva's: no one's).
inline bool event_belongs(const std::vector<std::string> &models, const std::vector<PawnOwner> &owners, const std::string &character,
                          const std::string &costume) {
    bool any = false;
    for (const std::string &model : models) {
        std::string folder = pawn_folder(model);
        if (folder.empty())
            continue;
        auto o = std::find_if(owners.begin(), owners.end(), [&](const PawnOwner &p) { return p.folder == folder; });
        if (o == owners.end() || o->shared || lower(o->slot.character) != lower(character) || lower(o->slot.costume) != lower(costume))
            return false;
        any = true;
    }
    return any;
}
// Whether a scene archive's player models are all Plain's (ev100_02 and ev115_00 carry Chris's and Sheva's): a variant
// of either Plain costume may bring it, and it is composed with both selected Plain variants (scene_plan in arc.h).
inline bool plain_scene(const std::vector<std::string> &models, const std::vector<PawnOwner> &owners) {
    bool any = false;
    for (const std::string &model : models) {
        std::string folder = pawn_folder(model);
        if (folder.empty())
            continue;
        auto o = std::find_if(owners.begin(), owners.end(), [&](const PawnOwner &p) { return p.folder == folder; });
        if (o == owners.end() || o->shared || o->slot.costume != "Plain")
            return false;
        any = true;
    }
    return any;
}
// The variant folder of a redirect path, event\ left out ("R\\sheva\\Tribal\\N\\event\\evfpl12.arc" -> "R\\sheva\\Tribal\\N\\").
inline std::string variant_folder(const std::string &path) {
    std::string dir = lower(path.substr(0, path.find_last_of('\\') + 1));
    if (dir.size() > 7 && dir.compare(dir.size() - 7, 7, "\\event\\") == 0)
        dir.resize(dir.size() - 6);
    return dir;
}
// ponytail: a downloaded mod's archives sit in its own Archive folder whatever their costume, so its draws group by
// that folder's parent (one group per mod option); only a shuffle across two mods' cutscene archives can mismatch.
inline std::string costume_folder(const std::string &variantFolder) {
    return variantFolder.substr(0, variantFolder.find_last_of('\\', variantFolder.size() - 2) + 1);
}
// Remembers the variant a costume archive came from (draws: one variant folder per costume folder).
inline void record_draw(std::vector<std::string> &draws, const std::string &path) {
    std::string v = variant_folder(path);
    for (std::string &d : draws)
        if (costume_folder(d) == costume_folder(v))
            return void(d = v);
    draws.push_back(v);
}
// A cutscene archive from the variant the costume's body was drawn from, so face and body never come from two
// variants when the costume shuffles; null when that variant has none. Before any draw the roll picks.
inline const std::string *event_redirect(const Redirects &r, const std::string &key, const std::vector<std::string> &draws, unsigned roll) {
    for (const auto &entry : r) {
        if (entry.first != key)
            continue;
        std::string costume = costume_folder(variant_folder(entry.second[0]));
        for (const std::string &d : draws)
            if (costume_folder(d) == costume) {
                for (const std::string &path : entry.second)
                    if (variant_folder(path) == d)
                        return &path;
                return nullptr;
            }
        return &entry.second[roll % entry.second.size()];
    }
    return nullptr;
}
// Plain archive key -> the archive key of the costume it wears, for each Plain whose choice (or the BSAA mod it follows)
// is another costume.
inline std::vector<std::pair<std::string, std::string>> plain_wears(const std::vector<Character> &tree) {
    std::vector<std::pair<std::string, std::string>> out;
    for (const Character &ch : tree)
        for (const Costume &co : ch.costumes) {
            int follows = plain_follows(ch, co), i = follows < 0 ? co.selected : follows;
            if (co.name != "Plain" || co.shuffle || i < 0 || i >= (int)co.variants.size() || co.variants[i].wears.empty())
                continue;
            for (const PlainLook &look : kPlainLooks)
                if (ch.name == look.character && co.variants[i].wears == look.costume)
                    out.emplace_back(plain_archive(ch.name), look.archive);
        }
    return out;
}
// A variant (shuffle) can draw: original and every variant with files of its own (a borrowed folder or a Plain look is
// no draw of its own); the panel shows a tick for it.
inline bool shuffle_eligible(const Variant &v) { return lower(v.name) == "original" || (v.folder.empty() && v.wears.empty() && !v.files.empty()); }
// The variants a shuffling costume draws from: the eligible ones still ticked. One: it is worn; none: original.
inline std::vector<size_t> shuffle_candidates(const Costume &co) {
    std::vector<size_t> out;
    for (size_t i = 0; i < co.variants.size(); i++)
        if (shuffle_eligible(co.variants[i]) && !co.variants[i].noShuffle)
            out.push_back(i);
    return out;
}
inline Redirects build_redirects(const std::string &root, const std::vector<Character> &tree) {
    Redirects out;
    for (const Character &ch : tree)
        for (const Costume &co : ch.costumes) {
            if (co.selected < 0 || co.selected >= (int)co.variants.size())
                continue;
            int follows = plain_follows(ch, co), selected = follows < 0 ? co.selected : follows;
            std::vector<size_t> drawable = co.shuffle ? shuffle_candidates(co) : std::vector<size_t>();
            if (drawable.size() > 1) // shuffle_sets: its draws, original included
                continue;
            if (co.shuffle)
                selected = drawable.empty() ? pick_variant(co, "") : (int)drawable[0];
            for (size_t i = 0; i < co.variants.size(); i++) {
                const Variant &v = co.variants[i];
                if ((int)i != selected)
                    continue;
                std::vector<std::string> files = v.files;
                for (const std::string &event : v.events)
                    files.push_back(v.mod.empty() ? "event\\" + event : event);
                for (const std::string &file : v.loose)
                    files.push_back(file);
                for (const std::string &file : files) {
                    if (foreign_archive(file, co.name))
                        continue;
                    std::string key = arc_key(file).empty() ? loose_key(file) : arc_key(file), path = variant_dir(root, ch.name, co.name, v) + "\\" + file;
                    auto slot = out.begin();
                    while (slot != out.end() && slot->first != key)
                        ++slot;
                    if (slot == out.end())
                        out.emplace_back(key, std::vector<std::string>{path});
                    else
                        slot->second.push_back(path);
                }
            }
        }
    return out;
}
// ---- Shuffle ----
// A shuffling costume's candidates (shuffle_candidates), per candidate its files by key; original's missing ones are
// the game's own (empty).
struct ShuffleSet {
    std::string costume;                                             // "character/costume"
    std::vector<std::string> names;                                  // the candidates' variant names
    std::vector<std::vector<std::pair<std::string, std::string>>> files; // per candidate: (key, path)
};
// The costume's draw: the candidate its body was last drawn as, and the body archive that drew it.
struct ShuffleDraw {
    std::string costume, by;
    size_t candidate = 0;
};
inline std::vector<std::pair<std::string, std::string>> variant_files(const std::string &root, const Character &ch, const Costume &co, const Variant &v) {
    std::vector<std::string> files = v.files;
    for (const std::string &event : v.events)
        files.push_back(v.mod.empty() ? "event\\" + event : event);
    for (const std::string &file : v.loose)
        files.push_back(file);
    std::vector<std::pair<std::string, std::string>> out;
    for (const std::string &file : files)
        if (!foreign_archive(file, co.name))
            out.emplace_back(arc_key(file).empty() ? loose_key(file) : arc_key(file), variant_dir(root, ch.name, co.name, v) + "\\" + file);
    return out;
}
inline std::vector<ShuffleSet> shuffle_sets(const std::string &root, const std::vector<Character> &tree) {
    std::vector<ShuffleSet> out;
    for (const Character &ch : tree)
        for (const Costume &co : ch.costumes) {
            if (!co.shuffle)
                continue;
            ShuffleSet set{ch.name + "/" + co.name, {}, {}};
            for (size_t i : shuffle_candidates(co))
                set.names.push_back(co.variants[i].name), set.files.push_back(variant_files(root, ch, co, co.variants[i]));
            if (set.names.size() > 1)
                out.push_back(set);
        }
    return out;
}
// A body archive or not: cutscene archives and loose sound files follow the body's draw.
inline bool shuffle_follower(const std::string &key) { return event_archive(key) || key.find('\\') != std::string::npos; }
// The file the game opens for `key` when a shuffling costume has it: the body archive that drew last draws again (roll),
// a first face keeps its draw for the body, and the costume's other files come from that draw. `path` empty: the game's own file. False when
// no shuffling costume has the key.
inline bool shuffle_pick(const std::vector<ShuffleSet> &sets, std::vector<ShuffleDraw> &draws, const std::string &key, unsigned roll, std::string &path) {
    for (const ShuffleSet &set : sets) {
        bool has = false;
        for (const auto &files : set.files)
            for (const auto &f : files)
                has = has || f.first == key;
        if (!has)
            continue;
        bool body = !shuffle_follower(key);
        auto d = std::find_if(draws.begin(), draws.end(), [&](const ShuffleDraw &x) { return x.costume == set.costume; });
        if (d == draws.end())
            d = draws.insert(draws.end(), ShuffleDraw{set.costume, body ? key : "", roll % set.names.size()});
        else if (body && d->by == key) // the body that drew last: a new load, a new draw
            d->candidate = roll % set.names.size();
        else if (body && d->by.empty()) // a face drew first: the body keeps that draw
            d->by = key;
        path.clear();
        for (const auto &f : set.files[d->candidate])
            if (f.first == key)
                path = f.second;
        // A loose sound file is one the game lacks: asked for, some mod's body is loaded whatever the draw says.
        for (size_t c = 0; path.empty() && key.find('\\') != std::string::npos && c < set.files.size(); c++)
            for (const auto &f : set.files[c])
                if (f.first == key)
                    path = f.second;
        return true;
    }
    return false;
}
// The draws kept across a new table (a rescan or a tick): by the drawn variant's name, for costumes still shuffling
// with it as a candidate. A costume's body stays loaded across a rescan; a draw forgotten there would let its next
// face or voice file roll anew (original: a file the game lacks).
inline std::vector<ShuffleDraw> shuffle_keep_draws(const std::vector<ShuffleSet> &before, const std::vector<ShuffleSet> &after, const std::vector<ShuffleDraw> &draws) {
    std::vector<ShuffleDraw> out;
    for (const ShuffleDraw &d : draws)
        for (const ShuffleSet &was : before)
            if (was.costume == d.costume && d.candidate < was.names.size())
                for (const ShuffleSet &now : after)
                    if (now.costume == d.costume)
                        for (size_t i = 0; i < now.names.size(); i++)
                            if (now.names[i] == was.names[d.candidate])
                                out.push_back(ShuffleDraw{d.costume, d.by, i});
    return out;
}
// The variant name a costume was last drawn as, or empty (not shuffling or not drawn yet).
inline std::string shuffle_drawn(const std::vector<ShuffleSet> &sets, const std::vector<ShuffleDraw> &draws, const std::string &costume) {
    for (const ShuffleDraw &d : draws)
        if (d.costume == costume)
            for (const ShuffleSet &set : sets)
                if (set.costume == costume && d.candidate < set.names.size())
                    return set.names[d.candidate];
    return "";
}
// The path for an archive; roll picks among several candidates (any number, e.g. rand()).
inline const std::string *find_redirect(const Redirects &r, const std::string &key, unsigned roll = 0) {
    for (const auto &entry : r)
        if (entry.first == key)
            return &entry.second[roll % entry.second.size()];
    return nullptr;
}
// The costume archive key a character select screen archive (archive\gui\chara_sel\pl1010.arc) shows the model of
// ("pl1010.arc"), otherwise empty.
inline std::string chara_sel_key(const std::string &path) {
    size_t slash = path.find_last_of("\\/");
    std::string name = lower(slash == std::string::npos ? path : path.substr(slash + 1));
    std::string folder = lower(path.substr(0, slash == std::string::npos ? 0 : slash + 1));
    std::replace(folder.begin(), folder.end(), '/', '\\');
    Slot slot;
    bool select = folder.size() >= 10 && folder.compare(folder.size() - 10, 10, "chara_sel\\") == 0;
    return select && costume_slot(name, slot) ? name : std::string();
}
// The costume archive a resource request names ("archive\game\chara\pl\pl1010\pl1010" -> "pl1010.arc"), or empty:
// the character select screen asks for archives of the same names (archive\gui\chara_sel\pl1010).
inline std::string costume_request_key(const std::string &path) {
    std::string low = lower(path), key = request_key(path);
    std::replace(low.begin(), low.end(), '/', '\\');
    Slot slot;
    return low.find("chara\\pl\\") != std::string::npos && costume_slot(key, slot) ? key : std::string();
}
// Where a variant may carry its own character select screen archive for `key` ("pl1010.arc"), nearest first: in each
// folder from the variant file's up to the variant's own folder (Wardrobe\_mods\<mod>, or
// Wardrobe\<character>\<costume>\<variant>), a gui\chara_sel\<key> or a chara_sel\<key>; so a mod's
// nativePC\archive\gui\chara_sel\pl1010.arc is found from its nativePC\archive\game\chara\pl\pl1010\pl1010.arc.
// Empty when the file is not under `root` (the Wardrobe folder).
inline std::vector<std::string> chara_sel_files(const std::string &variantFile, const std::string &root, const std::string &key) {
    std::vector<std::string> out;
    std::string file = variantFile, top = root;
    std::replace(file.begin(), file.end(), '/', '\\');
    std::replace(top.begin(), top.end(), '/', '\\');
    if (!top.empty() && top.back() != '\\')
        top += '\\';
    if (lower(file).compare(0, top.size(), lower(top)) != 0)
        return out;
    std::vector<std::string> parts; // the folders under root, the file's name left out
    for (size_t at = top.size(), next; (next = file.find('\\', at)) != std::string::npos; at = next + 1)
        parts.push_back(file.substr(at, next - at));
    size_t keep = !parts.empty() && lower(parts[0]) == "_mods" ? 2 : 3; // the variant's own folder
    for (size_t depth = parts.size(); depth >= keep && depth > 0; depth--) {
        std::string folder = top;
        for (size_t i = 0; i < depth; i++)
            folder += parts[i] + "\\";
        out.push_back(folder + "gui\\chara_sel\\" + key);
        out.push_back(folder + "chara_sel\\" + key);
    }
    return out;
}
