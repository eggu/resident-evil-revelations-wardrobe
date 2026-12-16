// Stockings over a compatible selected costume variant: the costume's state is one spec (stockings.h), set from the
// panel's editor or a preset, and generated from that archive's own skin into a cache folder per spec. A variant whose
// legs differ from the costume's may carry its own data (tools/stocking_data.py) in a _stockings folder beside its
// archive: it is read first, then a pack's made from the same legs (Wardrobe\_stockings_mods\<character>\<id>,
// tools/wardrobe_kit.py add-mod; source_id.h tells the legs apart), and the costume's _stockings last. Business's
// verified leg-lighting adjustment is a separate cached archive, loaded at the next scene change.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <tuple>
#include <map>
#include <mutex>
#include "imgui.h"
#include "ui_flow.h"
#include "stockings_state.h"
#include "stocking_model.h"
#include "glasses.h"
#include "figure_flow.h"
#include "nails.h"
#include "hand_sheen.h"
#include "stocking_merge.h"
#include "source_id.h"
#include "stocking_skin.h"
#include "stocking_reuse.h"
#include "wardrobe.h"

std::vector<Layer> layers; // render thread
static unsigned frame;

static bool exists(const std::string &path) { return GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES; }
static std::string pattern_meta(const std::string &folder, const std::string &pattern) { return folder + "\\patterns\\" + pattern + "\\meta.ini"; }
// The shared library (tools/stocking_lib.py): with a costume's coord.z its patterns and cuts are made in game.
std::string libFolder;
// A data folder's coordinate files (stocking_skin::data_folder: [Data] From), once per scan: the panel asks every frame.
static std::map<std::string, std::string> coordFolders; // render thread
static const std::string &coords_of(const std::string &folder) {
    auto hit = coordFolders.find(folder);
    return hit != coordFolders.end() ? hit->second : coordFolders.emplace(folder, stocking_skin::data_folder(folder)).first->second;
}
bool tiled(const std::string &dataFolder) { return exists(coords_of(dataFolder) + "\\coord.z") && exists(libFolder + "\\patterns.ini"); }
// A pattern's value: its baked meta.ini when the costume has one, else the library's patterns.ini.
static std::string pattern_text(const std::string &dataFolder, const std::string &name, const char *key, const char *fallback) {
    char text[64];
    std::string meta = pattern_meta(dataFolder, name);
    if (exists(meta))
        GetPrivateProfileStringA("Pattern", key, fallback, text, sizeof text, meta.c_str());
    else
        GetPrivateProfileStringA(name.c_str(), key, fallback, text, sizeof text, (libFolder + "\\patterns.ini").c_str());
    return text;
}
static float pattern_float(const std::string &dataFolder, const std::string &name, const char *key, float fallback) {
    std::string text = pattern_text(dataFolder, name, key, "");
    return text.empty() ? fallback : strtof(text.c_str(), nullptr);
}
// The sections of an INI file but `skip`.
static std::vector<std::string> ini_sections(const std::string &file, const char *skip) {
    std::vector<char> names(32768);
    DWORD n = GetPrivateProfileSectionNamesA(names.data(), (DWORD)names.size(), file.c_str());
    std::vector<std::string> out;
    for (const char *p = names.data(); p < names.data() + n && *p; p += strlen(p) + 1)
        if (_stricmp(p, skip))
            out.push_back(p);
    return out;
}

// ---- Generation (worker thread) ----
Job job;

// The body's maps of one look with the blocks of the parts on its texture (out\<name>, made on the data folder's
// coordinates: the feet, the hands) into out\skin (stocking_merge.h). A part's blocks: those holding a texel of its
// merge.z when its data has one, else of its coord.z.
static bool merge_skin(const std::string &out, const std::vector<std::pair<std::string, std::string>> &parts) {
    struct Part { std::string maps; std::vector<uint8_t> mask; int width, height; };
    std::vector<Part> masks;
    for (const auto &[name, folder] : parts) {
        stocking_tiles::Coords c;
        Part part{out + "\\" + name, {}, 0, 0};
        uint32_t head[1];
        if (!c.open(folder + "\\coord.z"))
            return false;
        part.width = c.width, part.height = c.height;
        if (exists(folder + "\\merge.z") ? !stocking_gen::read_packed(folder + "\\merge.z", 1, head, part.mask) || part.mask.size() != (size_t)c.width * c.height
                                         : (part.mask = coord_mask(c)).empty())
            return false;
        masks.push_back(std::move(part));
    }
    CreateDirectoryA((out + "\\skin").c_str(), nullptr);
    for (const char *file : {"\\bm.tex", "\\mm.tex", "\\nm.tex"}) {
        std::vector<uint8_t> body, more, merged;
        if (!stocking_gen::read_all(out + "\\body" + file, body))
            return false;
        for (const Part &part : masks) {
            if (!stocking_gen::read_all(part.maps + file, more) || !tex_merge_blocks(body, more, part.mask, part.width, part.height, merged))
                return false;
            body.swap(merged);
        }
        if (!stocking_gen::write_all(out + "\\skin" + file, body))
            return false;
    }
    return true;
}
// The records (stocking_reuse.h) of the looks made in a presets folder: folder name, record text.
static std::vector<std::pair<std::string, std::string>> look_records(const std::string &presets) {
    std::vector<std::pair<std::string, std::string>> out;
    WIN32_FIND_DATAA d;
    HANDLE h = FindFirstFileA((presets + "\\*").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE)
        return out;
    do {
        std::vector<uint8_t> text;
        if ((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && d.cFileName[0] != '.' &&
            stocking_gen::read_all(presets + "\\" + d.cFileName + "\\" + stocking_reuse::kPartsFile, text))
            out.push_back({d.cFileName, std::string(text.begin(), text.end())});
    } while (FindNextFileA(h, &d));
    FindClose(h);
    return out;
}
static DWORD WINAPI job_thread(void *) {
    DWORD started = GetTickCount();
    bool body = !job.body.out.empty(), feet = !job.feet.out.empty(), hands = !job.hands.out.empty();
    int parts = 1 + body + feet + hands, done = 0;
    auto step = [&](const StockingJob &j) {
        int at = done++;
        return generate_stocking(j, [&, at](int percent) { InterlockedExchange(&job.progress, (at * 100 + percent) / parts); });
    };
    auto copied = [&] { // a part copied from another look
        InterlockedExchange(&job.progress, ++done * 100 / parts);
        return true;
    };
    // the legs (with the feet) and the body (with the hands) of a look made before, when one has them as this one
    const std::string &out = job.work.out;
    std::string presets = out.substr(0, out.find_last_of('\\')), self = out.substr(presets.size() + 1), cacheKey = self.substr(0, self.find_last_of('-'));
    auto looks = look_records(presets); // their own records first, then the saved presets' looks
    looks.insert(looks.end(), job.presetLooks.begin(), job.presetLooks.end());
    std::string legsFrom = stocking_reuse::donor(looks, cacheKey, self, true, job.legsKey);
    std::string bodyFrom = body ? stocking_reuse::donor(looks, cacheKey, self, false, job.bodyKey) : "";
    bool legsCopied = !legsFrom.empty() && stocking_reuse::copy_part(presets + "\\" + legsFrom, out, stocking_reuse::part_files(true, feet));
    bool bodyCopied = !bodyFrom.empty() && stocking_reuse::copy_part(presets + "\\" + bodyFrom, out, stocking_reuse::part_files(false, hands));
    job.reliefTop[0] = job.reliefTop[1] = 0;
    job.work.reliefTop = job.feet.reliefTop = job.reliefTop; // the legs' fill them, the feet shade by them
    job.bodyRelief[0] = job.bodyRelief[1] = 0;
    job.body.reliefTop = job.hands.reliefTop = job.bodyRelief; // the body's fill them, the hands shade by them
    job.gloveRelief[0] = job.gloveRelief[1] = 0; // the gloves' own look's: the same
    job.body.gloveRelief = job.hands.gloveRelief = job.gloveRelief;
    if (body && hands && !bodyCopied && job.gloveLength > 0) // gloves up the arm: one top for the body's arm and the hands
        job.body.gloveTop = job.hands.gloveTop =
            glove_top_of(job.body.data, job.gloveLength, job.armLength, job.body.sleeveCut, job.body.hemSize);
    bool okay = legsCopied ? copied() : step(job.work);
    if (okay && body)
        okay = bodyCopied ? copied() : step(job.body);
    if (okay && feet)
        okay = legsCopied ? copied() : step(job.feet);
    if (okay && hands)
        okay = bodyCopied ? copied() : step(job.hands);
    std::vector<std::pair<std::string, std::string>> merged; // the parts on the body's texture
    if (body && feet)
        merged.push_back({"feet", job.feet.data});
    if (body && hands && job.handsOnBody)
        merged.push_back({"hands", job.hands.data});
    if (okay && !merged.empty())
        okay = merge_skin(job.work.out, merged);
    if (okay) // last: a look whose record is there was made whole (its parts may be copied from it)
        okay = stocking_gen::write_all(out + "\\" + stocking_reuse::kPartsFile, [&] {
            std::string text = stocking_reuse::parts_format(job.legsKey, job.bodyKey);
            return std::vector<uint8_t>(text.begin(), text.end());
        }());
    char took[96];
    snprintf(took, sizeof took, " in %lu ms (%u threads)", (unsigned long)(GetTickCount() - started), worker_threads());
    log_line((std::string(okay ? "Stockings generated: " : "Stockings generation failed: ") + job.work.out + (body ? " (with the body)" : "") +
              (feet ? " (with the feet)" : "") + (hands ? " (with the hands)" : "") + (legsCopied ? " (legs from " + legsFrom + ")" : "") +
              (bodyCopied ? " (body from " + bodyFrom + ")" : "") + took).c_str());
    InterlockedExchange(&job.state, okay ? JobDone : JobFailed);
    return 0;
}

// ---- State and files ----
// Whether the costume's data offers footless stockings (foot_off.z; not Tribal, whose leg ends at the ankle).
bool foot_choice(const Layer &l) { return exists(coords_of(l.dataFolder) + "\\foot_off.z"); }
bool body_choice(const Layer &l) { return l.bodyFits && !l.bodyDiffuse.empty() && tiled(l.bodyFolder); }
static bool feet_data(const Layer &l) { return !l.feetDiffuse.empty() && tiled(l.feetFolder); }
bool feet_choice(const Layer &l) { return l.feetFits && feet_data(l); }
// The hands' data: beside the body's the variant uses (its own data's, else the costume's).
static std::string hands_folder(const Layer &l) { return l.bodyFolder.substr(0, l.bodyFolder.find_last_of('\\')) + "\\hands"; }
static bool hands_data(const Layer &l) { return !l.handsDiffuse.empty() && tiled(hands_folder(l)); }
// Excella's hands are on her body's texture: their maps are merged into the body's (stocking_merge.h).
static bool hands_on_body(const Layer &l) { return !l.handsDiffuse.empty() && !_stricmp(l.handsDiffuse.c_str(), l.bodyDiffuse.c_str()); }
// The specular map hands of their own drawn with a diffuse map alone (Clubbin's) get while covered (hand_sheen.h), else empty.
static std::string sheen_texture(const Layer &l) { return hands_on_body(l) || !l.handsSpecular.empty() ? "" : hand_sheen::specular_name(l.handsDiffuse); }
bool hands_choice(const Layer &l) { return body_choice(l) && hands_data(l) && l.handsSkin && (hands_on_body(l) || l.handsFits); }
// The hands' data makes gloves (sleeves short of the wrists, or none): it has their wrist edge (stocking_hands.py
// glove_hem.z; older data has not, and offers covered hands with whole sleeves only).
static bool glove_data(const Layer &l) { return hands_data(l) && exists(coords_of(hands_folder(l)) + "\\glove_hem.z"); }
bool glove_choice(const Layer &l) { return hands_choice(l) && glove_data(l); }
// Whether a spec's covered hands can be made on this layer: joined to whole sleeves, or a glove where the data has it.
// The one test for wants_hands, start_job and the panel (a hands job never made would leave the look unmade for good).
static bool covers_hands(const Layer &l, const StockingSpec &p) {
    return p.body && p.hands && (stocking_whole_sleeves(p) ? hands_choice(l) : glove_choice(l));
}
static float diffuse_scale(const std::string &ini);
// The feet's texture names and scale of a data folder (none: no feet choice).
static void read_feet(Layer &l) {
    std::string own = l.dataFolder + "\\feet";
    l.feetOwn = exists(own + "\\stockings.ini"); // else the costume's own data (its original's model)
    l.feetFolder = l.feetOwn ? own : l.folder + (l.figureMode ? "\\_figure" : "") + "\\feet";
    std::string ini = l.feetFolder + "\\stockings.ini";
    char name[3][128];
    const char *keys[3] = {"Diffuse", "Normal", "Specular"};
    for (int i = 0; i < 3; i++)
        GetPrivateProfileStringA("Textures", keys[i], "", name[i], sizeof name[i], ini.c_str());
    l.feetDiffuse = name[0], l.feetNormal = name[1], l.feetSpecular = name[2], l.feetScale = diffuse_scale(ini);
    if (l.feetNormal.empty() || l.feetSpecular.empty() || l.feetScale <= 0)
        l.feetDiffuse.clear();
}
// The hands' texture names and scale of a data folder (none: no hands choice). Normal and Specular may be empty, both:
// a hand material with a diffuse map alone (Clubbin's) takes the diffuse alone.
static void read_hands(Layer &l) {
    std::string ini = hands_folder(l) + "\\stockings.ini";
    char name[3][128];
    const char *keys[3] = {"Diffuse", "Normal", "Specular"};
    for (int i = 0; i < 3; i++)
        GetPrivateProfileStringA("Textures", keys[i], "", name[i], sizeof name[i], ini.c_str());
    l.handsDiffuse = name[0], l.handsNormal = name[1], l.handsSpecular = name[2], l.handsScale = diffuse_scale(ini);
    if (l.handsNormal.empty() != l.handsSpecular.empty() || l.handsScale <= 0)
        l.handsDiffuse.clear();
}
// The body's texture names and scale of a data folder (none: no body choice): the variant's own data's body, else the
// costume's (for a variant whose body is the original's: checked against it, stocking_model::compatible).
static void read_body(Layer &l) {
    std::string own = l.dataFolder + "\\body";
    l.bodyOwn = exists(own + "\\stockings.ini");
    l.bodyFolder = l.bodyOwn ? own : l.folder + (l.figureMode ? "\\_figure" : "") + "\\body";
    std::string ini = l.bodyFolder + "\\stockings.ini";
    char name[3][128];
    const char *keys[3] = {"Diffuse", "Normal", "Specular"};
    for (int i = 0; i < 3; i++)
        GetPrivateProfileStringA("Textures", keys[i], "", name[i], sizeof name[i], ini.c_str());
    l.bodyDiffuse = name[0], l.bodyNormal = name[1], l.bodySpecular = name[2];
    if (l.bodyNormal.empty() || l.bodySpecular.empty())
        l.bodyDiffuse.clear();
    l.bodyScale = diffuse_scale(ini);
    read_feet(l);
    read_hands(l);
    l.bodyHide.clear();
    for (int n = 0;; n++) {
        char hide[128];
        GetPrivateProfileStringA("Hide", ("Texture" + std::to_string(n)).c_str(), "", hide, sizeof hide, ini.c_str());
        if (!*hide)
            break;
        l.bodyHide.push_back(hide);
    }
}
// Whether the layer's spec puts a body on (its data has one).
static bool wants_body(const Layer &l) {
    StockingSpec p;
    return body_choice(l) && stocking_spec_parse(l.spec, p) && p.body;
}
// Whether the layer's spec covers the feet of their own (footed: the spec has no footless).
static bool wants_feet(const Layer &l) {
    StockingSpec p;
    return feet_choice(l) && stocking_spec_parse(l.spec, p) && !p.footless;
}
// Whether the layer's spec covers the hands too ("hands" with a body: joined to whole sleeves, else gloves).
static bool wants_hands(const Layer &l) {
    StockingSpec p;
    return stocking_spec_parse(l.spec, p) && covers_hands(l, p);
}
// A spec this costume's data can make: its material, pattern and cut exist, and footless only where it is offered (feet
// data: at the scan, before the variant is checked), covered hands only where the data has them.
static bool usable(const Layer &l, const StockingSpec &s) {
    auto look = [&](const StockingSpec::BodyLook &b) { // an own look's base and pattern exist
        return !b.own || ((b.material.empty() || has(l.materials, b.material)) && (b.pattern.empty() || has(l.patterns, b.pattern)));
    };
    return (s.material.empty() || has(l.materials, s.material)) && (s.pattern.empty() || has(l.patterns, s.pattern)) && (s.cut.empty() || has(l.cuts, s.cut)) &&
           (!s.footless || foot_choice(l) || feet_data(l)) && (!s.hands || (stocking_whole_sleeves(s) ? hands_data(l) : glove_data(l))) && look(s.bodyLook) &&
           look(s.gloveLook);
}
static void edit_from(Layer &l, const StockingSpec &s) {
    l.edit = s;
    for (int i = 0; i < 3; i++)
        l.editColour[i] = s.colour[i] / 255.0f, l.editMotif[i] = s.motif[i] / 255.0f;
    l.twoColours = memcmp(s.colour, s.motif, 3) != 0;
    for (int i = 0; i < 3; i++)
        l.bodyColour[i] = s.bodyLook.colour[i] / 255.0f, l.bodyMotif[i] = s.bodyLook.motif[i] / 255.0f;
    l.bodyTwo = memcmp(s.bodyLook.colour, s.bodyLook.motif, 3) != 0;
    for (int i = 0; i < 3; i++)
        l.gloveColour[i] = s.gloveLook.colour[i] / 255.0f, l.gloveMotif[i] = s.gloveLook.motif[i] / 255.0f;
    l.gloveTwo = memcmp(s.gloveLook.colour, s.gloveLook.motif, 3) != 0;
}
void set_kind(const Layer &l, const std::string &material, const std::string &pattern, std::string &toMaterial, std::string &toPattern,
              float &denier, float &gloss) {
    if (material.empty() && pattern.empty())
        return;
    if (material != toMaterial && !material.empty())
        denier = pattern_float(l.dataFolder, material, "Denier", denier), gloss = pattern_float(l.dataFolder, material, "Gloss", gloss);
    toMaterial = material, toPattern = pattern;
}
void set_kind(Layer &l, const std::string &material, const std::string &pattern) {
    set_kind(l, material, pattern, l.edit.material, l.edit.pattern, l.edit.denier, l.edit.gloss);
}
// Any layer of the costume, a glasses-only one too.
static Layer *glasses_layer(const std::string &character, const std::string &costume) {
    for (Layer &l : layers)
        if (l.character == character && l.costume == costume)
            return &l;
    return nullptr;
}
Layer *find_layer(const std::string &character, const std::string &costume) {
    Layer *l = glasses_layer(character, costume);
    return l && !l->glassesOnly ? l : nullptr;
}
// The glasses' textures (the data's [Glasses] Textures, else glasses.h's) and whether they are hidden ([Glasses] in the INI).
static void read_glasses(Layer &l, const std::string &ini) {
    char text[512];
    GetPrivateProfileStringA("Glasses", "Textures", "", text, sizeof text, ini.c_str());
    l.glasses = glasses::textures_for(split_words(text), l.character, l.costume);
    GetPrivateProfileStringA("Glasses", layer_key(l).c_str(), "", text, sizeof text, iniPath);
    l.hideGlasses = !l.glasses.empty() && !strcmp(text, "hide");
}
// Sets the state and saves it; the frame check puts it on (generating it first when needed).
void set_spec(Layer &l, const std::string &spec) {
    if (spec == l.spec)
        return;
    l.spec = spec, l.failed.clear(), l.status[0] = 0;
    if (!spec.empty()) // a new look: put on at the next check; none: `installed` says which texture to take it off
        l.installed = nullptr;
    StockingSpec s;
    if (stocking_spec_parse(spec, s))
        edit_from(l, s);
    if (!WritePrivateProfileStringA("Stockings", layer_key(l).c_str(), spec.c_str(), iniPath))
        log_line("Could not save the stockings");
}

// The colour scale of the costume's leg diffuse map as its file has it (stockings.ini); generated maps are stored for it.
static float diffuse_scale(const std::string &ini) {
    char text[32];
    GetPrivateProfileStringA("Textures", "DiffuseScale", "0.6667", text, sizeof text, ini.c_str());
    float v = strtof(text, nullptr);
    return std::isfinite(v) && v > 0.05f && v <= 4 ? v : 0.6667f;
}
// ---- Packs: data for mods' own legs, kept apart from the mods' folders (whose names are the user's) ----
struct Pack {
    std::string folder, diffuse;
    uint32_t id = 0; // [Source] Id: the legs it was made from
};
static std::vector<Pack> character_packs(const std::string &root, const std::string &character) {
    std::vector<Pack> out;
    std::string folder = root + "\\_stockings_mods\\" + character;
    WIN32_FIND_DATAA d;
    HANDLE h = FindFirstFileA((folder + "\\*").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE)
        return out;
    do {
        Pack p;
        p.folder = folder + "\\" + d.cFileName;
        std::string ini = p.folder + "\\stockings.ini";
        char text[128];
        GetPrivateProfileStringA("Source", "Id", "", text, sizeof text, ini.c_str());
        p.id = (uint32_t)strtoul(text, nullptr, 16);
        GetPrivateProfileStringA("Textures", "Diffuse", "", text, sizeof text, ini.c_str());
        p.diffuse = text;
        if ((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && d.cFileName[0] != '.' && p.id && !p.diffuse.empty())
            out.push_back(p);
    } while (FindNextFileA(h, &d));
    FindClose(h);
    return out;
}
// Every archive of the costume's variants whose legs a pack was made from. Reads each archive's main model and leg
// texture header once a scan, and only for a character that has packs.
static void match_packs(Layer &l, const std::string &root, const Character &ch, const Costume &co, const std::vector<Pack> &packs) {
    for (const Variant &v : co.variants)
        for (const std::string &name : v.files) {
            std::string file = variant_dir(root, ch.name, co.name, v) + "\\" + name;
            WIN32_FILE_ATTRIBUTE_DATA info; // not the game's own archives (original): packs are for mods
            if (!GetFileAttributesExA(file.c_str(), GetFileExInfoStandard, &info) || info.nFileSizeHigh)
                continue;
            auto read = [&](size_t offset, size_t size, std::vector<uint8_t> &out) { return read_part(file, offset, size, out); };
            char stamp[64];
            snprintf(stamp, sizeof stamp, "%lu-%lu-%lu", info.nFileSizeLow, info.ftLastWriteTime.dwHighDateTime, info.ftLastWriteTime.dwLowDateTime);
            for (const Pack &p : packs) {
                // Remembered across scans while the file is unchanged: the panel scans each time it opens.
                static std::map<std::string, std::pair<std::string, uint32_t>> known; // file|texture -> stamp, id
                auto &k = known[file + "|" + p.diffuse];
                bool fresh = k.first != stamp;
                if (fresh)
                    k = {stamp, archive_source_id(read, info.nFileSizeLow, p.diffuse)};
                if (k.second == p.id) {
                    l.packs.push_back({lower(file), p.folder});
                    if (fresh) // logged once, not at every scan
                        log_line(("Stockings pack " + p.folder + " for " + file).c_str());
                    break;
                }
            }
        }
}
void stockings_scan(const std::string &root, const std::vector<Character> &tree) {
    libFolder = root + "\\_stockings_lib";
    coordFolders.clear(); // a changed stockings.ini counts from this scan on
    std::vector<Layer> next;
    for (const Character &ch : tree) {
        std::vector<Pack> packs = character_packs(root, ch.name);
        for (const Costume &co : ch.costumes) {
            Layer l;
            l.folder = root + "\\" + ch.name + "\\" + co.name + "\\_stockings";
            // Without usable stockings data, a costume whose glasses are known still gets them hidden (its clothes too).
            auto glasses_only = [&](const std::string &ini) {
                Layer g;
                g.character = ch.name, g.costume = co.name, g.folder = g.dataFolder = l.folder, g.glassesOnly = true;
                read_glasses(g, ini);
                read_clothes(g);
                if (!g.glasses.empty() || g.clothes)
                    next.push_back(g);
            };
            l.dataFolder=l.folder;
            std::string ini = l.folder + "\\stockings.ini";
            for (size_t v = 0; !exists(ini) && v < co.variants.size(); v++) { // none of its own: a mod's data for its own legs
                const Variant &m = co.variants[v];
                l.dataFolder = variant_dir(root, ch.name, co.name, m) + "\\_stockings";
                ini = l.dataFolder + "\\stockings.ini";
            }
            if (!packs.empty())
                match_packs(l, root, ch, co, packs);
            if (!exists(ini) && !l.packs.empty()) // or a pack's for one of its variants
                l.dataFolder = l.packs[0].second, ini = l.dataFolder + "\\stockings.ini";
            if (!exists(ini)) {
                glasses_only(ini);
                continue;
            }
            l.character = ch.name, l.costume = co.name;
            char text[512];
            auto name = [&](const char *key) {
                GetPrivateProfileStringA("Textures", key, "", text, sizeof text, ini.c_str());
                return std::string(text);
            };
            l.diffuse = name("Diffuse"), l.normal = name("Normal"), l.specular = name("Specular");
            l.diffuseScale = diffuse_scale(ini);
            read_body(l);
            auto folders = [&](const char *in, std::vector<std::string> &out) {
                WIN32_FIND_DATAA d;
                HANDLE h = FindFirstFileA((l.folder + in).c_str(), &d);
                if (h == INVALID_HANDLE_VALUE)
                    return;
                do
                    if ((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && d.cFileName[0] != '.')
                        out.push_back(d.cFileName);
                while (FindNextFileA(h, &d));
                FindClose(h);
            };
            std::vector<std::string> all;
            folders("\\patterns\\*", all);
            folders("\\cuts\\*", l.cuts);
            if (tiled(l.dataFolder)) { // made in game: every pattern and cut of the library
                for (const std::string &p : ini_sections(libFolder + "\\patterns.ini", "Patterns"))
                    if (!has(all, p))
                        all.push_back(p);
                for (const std::string &c : ini_sections(libFolder + "\\cuts.ini", "Cuts"))
                    if (!has(l.cuts, c))
                        l.cuts.push_back(c);
            }
            for (const std::string &p : all)
                (pattern_text(l.dataFolder, p, "Kind", "pattern") == "material" ? l.materials : l.patterns).push_back(p);
            if (l.diffuse.empty() || l.normal.empty() || l.specular.empty() || all.empty() || l.diffuseScale <= 0) {
                glasses_only(ini);
                continue;
            }
            read_glasses(l, ini);
            read_clothes(l);
            GetPrivateProfileStringA("Stockings", layer_key(l).c_str(), "", text, sizeof text, iniPath);
            StockingSpec s;
            if (stocking_spec_parse(text, s) && usable(l, s)) // anything else (an old preset name) is none
                l.spec = text, edit_from(l, s);
            else
                set_kind(l, l.materials.empty() ? "" : l.materials[0], l.materials.empty() ? l.patterns[0] : "");
            for (const Layer &old : layers) // keep what is on the legs and in the editor across a rescan
                if (layer_key(old) == layer_key(l)) {
                    l.installed = old.installed, l.shown = old.shown, l.failed = old.failed, l.edit = old.edit, l.twoColours = old.twoColours;
                    l.skinStamp = old.skinStamp, l.shownFolder = old.shownFolder;
                    memcpy(l.editColour, old.editColour, sizeof l.editColour);
                    memcpy(l.editMotif, old.editMotif, sizeof l.editMotif);
                    memcpy(l.bodyColour, old.bodyColour, sizeof l.bodyColour), memcpy(l.bodyMotif, old.bodyMotif, sizeof l.bodyMotif), l.bodyTwo = old.bodyTwo;
                    memcpy(l.gloveColour, old.gloveColour, sizeof l.gloveColour), memcpy(l.gloveMotif, old.gloveMotif, sizeof l.gloveMotif);
                    l.gloveTwo = old.gloveTwo;
                    l.figureMode = old.figureMode, l.bodyFits = old.bodyFits, l.feetFits = old.feetFits, l.handsFits = old.handsFits;
                    l.handsSkin = old.handsSkin;
                    for (int i = 0; i < 3; i++) {
                        l.feetSource[i] = old.feetSource[i], l.bodySource[i] = old.bodySource[i];
                        l.original[i] = old.original[i], l.bodyOriginal[i] = old.bodyOriginal[i], l.feetOriginal[i] = old.feetOriginal[i];
                        l.handsOriginal[i] = old.handsOriginal[i];
                    }
                    l.bodyOff = old.bodyOff, l.feetOff = old.feetOff;
                }
            next.push_back(l);
        }
    }
    layers.swap(next);
}
bool stockings_has(const std::string &character, const std::string &costume) { return find_layer(character, costume) != nullptr; }
std::string stockings_state(const std::string &character, const std::string &costume) {
    const Layer *l = find_layer(character, costume);
    return l ? l->spec : "";
}
bool glasses_available(const std::string &character, const std::string &costume) {
    const Layer *l = glasses_layer(character, costume);
    return l && !l->glasses.empty();
}
bool glasses_hidden(const std::string &character, const std::string &costume) {
    const Layer *l = glasses_layer(character, costume);
    return l && l->hideGlasses;
}
bool glasses_set(const std::string &character, const std::string &costume, bool hide) {
    Layer *l = glasses_layer(character, costume);
    if (!l || l->glasses.empty() || l->hideGlasses == hide)
        return false;
    l->hideGlasses = hide, l->glassesStatus.clear();
    if (!WritePrivateProfileStringA("Glasses", layer_key(*l).c_str(), hide ? "hide" : nullptr, iniPath))
        log_line("Could not save the glasses");
    return true;
}
void glasses_draw(const Character &ch, const Costume &co) {
    Layer *l = glasses_layer(ch.name, co.name);
    if (!l || l->glasses.empty() || co.shuffle)
        return;
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Glasses");
    ImGui::TableNextColumn();
    bool hide = l->hideGlasses;
    if (ImGui::Checkbox("Hide##glasses", &hide) && glasses_set(ch.name, co.name, hide)) {
        wardrobe_redirect(co); // the live model takes it now (stockings_frame); the textures stay
        // A figure wearing the costume draws its model under the figure's name (figure_compose), which the live model's
        // indices never find: it takes the redirected archive when it loads again.
        std::string shown = figures_shown();
        if (figure_carries(shown, costume_keys(co), !shown.empty() && figure_shows(shown, ch.name, co.name)))
            figure_reload_request(hide ? "glasses hidden" : "glasses shown");
    }
    if (!l->glassesStatus.empty()) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", l->glassesStatus.c_str());
    }
}
bool stockings_set(const std::string &character, const std::string &costume, const std::string &spec) {
    Layer *l = find_layer(character, costume);
    StockingSpec s;
    if (!l || (!spec.empty() && (!stocking_spec_parse(spec, s) || !usable(*l, s))))
        return false;
    set_spec(*l, spec);
    return true;
}

// ---- On the legs ----
// The name a costume texture is loaded under: its own, or, while Plain wears the costume (scenes.cpp), Plain's
// renamed copy of it; its own when neither is loaded.
static std::string live_name(const Layer &l, const std::string &texture) {
    if (texture.empty() || game_texture(texture))
        return texture;
    std::string alias = plain_alias(l.character, l.costume, texture);
    return !alias.empty() && game_texture(alias) ? alias : texture;
}
static bool put_file(const Layer &l, const std::string &texture, const std::string &file) {
    std::vector<uint8_t> data;
    TexInfo t;
    std::string name = live_name(l, texture);
    if (!(read_file(file, data) && tex_parse(data.data(), data.size(), t) && put_texture(name, t, data.data())))
        return false;
    set_texture_source(name, file); // parts painted on it paint again, over the file
    return true;
}
// A texture's own content back, as the costume's loaded archive has it.
static void put_own(const Layer &l, const Costume &co, const std::string &texture) {
    std::vector<uint8_t> file;
    TexInfo t;
    std::string name = live_name(l, texture);
    if (texture.empty())
        return;
    if (loaded_texture(co, texture, file) && tex_parse(file.data(), file.size(), t) && put_texture(name, t, file.data()))
        set_texture_source(name, "");
    else if (!texture_source(name).empty()) // ours stays on: the next look or take-off tries again (skin_shown)
        log_line(("Stockings " + layer_key(l) + ": could not put back the costume's own " + name).c_str());
}
// The body's own textures back, as the costume's loaded archive has them.
static void body_off(Layer &l, const Costume &co) {
    for (const std::string *texture : {&l.bodyDiffuse, &l.bodyNormal, &l.bodySpecular})
        put_own(l, co, *texture);
    for (const std::string &texture : l.bodyHide)
        put_own(l, co, texture);
    l.bodyShown = false;
}
// The feet's own textures back, as the costume's loaded archive has them.
static void feet_off(Layer &l, const Costume &co) {
    for (const std::string *texture : {&l.feetDiffuse, &l.feetNormal, &l.feetSpecular})
        put_own(l, co, *texture);
    l.feetShown = false;
}
// The hands' own textures back (hands of their own; on the body's texture they come back with it).
static void hands_off(Layer &l, const Costume &co) {
    for (const std::string &texture : {l.handsDiffuse, l.handsNormal, l.handsSpecular, sheen_texture(l)})
        put_own(l, co, texture); // (the sheen's: the archive's skin level, when the loaded model has it)
    l.handsShown = false;
}
// The hands' maps in `maps` over the costume's: the diffuse, and the normal and specular when the material has them.
// The specular a diffuse-only hand is given (hand_sheen.h) goes on when the loaded model has it: one loaded before its
// archive was prepared has not, and takes it at the next load.
static bool put_hands(Layer &l, const std::string &maps) {
    bool okay = put_file(l, l.handsDiffuse, maps + "\\bm.tex") && (l.handsSpecular.empty() || put_file(l, l.handsSpecular, maps + "\\mm.tex")) &&
                (l.handsNormal.empty() || put_file(l, l.handsNormal, maps + "\\nm.tex"));
    if (okay && !sheen_texture(l).empty())
        put_file(l, sheen_texture(l), maps + "\\mm.tex");
    return okay;
}
// Whether one of these textures holds a file of ours now (its live source: a texture loaded anew is the archive's).
static bool ours(const Layer &l, std::initializer_list<const std::string *> textures) {
    for (const std::string *texture : textures)
        if (!texture->empty() && !texture_source(live_name(l, *texture)).empty())
            return true;
    return false;
}
// Which parts beside the legs hold our maps now (skin_plan).
static SkinParts skin_shown(const Layer &l) {
    SkinParts s;
    s.body = ours(l, {&l.bodyDiffuse, &l.bodySpecular, &l.bodyNormal});
    s.feet = ours(l, {&l.feetDiffuse, &l.feetSpecular, &l.feetNormal});
    s.hands = !hands_on_body(l) && ours(l, {&l.handsDiffuse, &l.handsSpecular, &l.handsNormal});
    return s;
}
// Puts the generated textures in `folder` over the costume's: the legs, and the body (folder\body) when the spec has
// one, else the body's own back if ours were on; the feet (folder\feet, with the body folder\skin) when footed; the
// hands (folder\hands, or in folder\skin on the body's texture) when covered.
static bool put_on(Layer &l, const std::string &folder, const Costume &co) {
    SkinParts shown = skin_shown(l); // before the legs go on: what an earlier look left
    bool okay = put_file(l, l.diffuse, folder + "\\bm.tex") && put_file(l, l.specular, folder + "\\mm.tex") && put_file(l, l.normal, folder + "\\nm.tex");
    l.installed = game_texture(live_name(l, l.diffuse));
    bool feet = okay && wants_feet(l), hands = okay && wants_hands(l), ownHands = hands && !hands_on_body(l);
    SkinParts want;
    want.body = okay && wants_body(l), want.feet = feet, want.hands = ownHands;
    SkinPlan plan = skin_plan(shown, want);
    if (plan.off.feet) // the feet's own skin back first: the body's maps (when on) go over it below
        feet_off(l, co);
    if (plan.off.hands)
        hands_off(l, co);
    if (plan.on.body) {
        std::string body = folder + "\\" + skin_maps(true, feet, hands && !ownHands);
        // the body's own: a body that does not take its maps (not loaded under these names) leaves the legs on
        l.bodyShown = put_file(l, l.bodyDiffuse, body + "\\bm.tex") && put_file(l, l.bodySpecular, body + "\\mm.tex") &&
                      put_file(l, l.bodyNormal, body + "\\nm.tex");
        if (!l.bodyShown)
            snprintf(l.status, sizeof l.status, "The body stocking could not go on this body.");
        for (size_t n = 0; l.bodyShown && n < l.bodyHide.size(); n++) // a decal the costume does not draw now is no failure
            put_file(l, l.bodyHide[n], l.bodyFolder + "\\hide_" + std::to_string(n) + ".tex");
        l.feetShown = feet && l.bodyShown;
        if (ownHands && l.bodyShown) {
            l.handsShown = put_hands(l, folder + "\\hands");
            if (!l.handsShown)
                snprintf(l.status, sizeof l.status, "The stocking's hands could not go on this body.");
        } else if (shown.hands && !plan.off.hands) // no body to go with: an earlier look's hands come off too
            hands_off(l, co);
    } else {
        if (plan.off.body)
            body_off(l, co);
        if (feet) {
            std::string maps = folder + "\\feet";
            l.feetShown = put_file(l, l.feetDiffuse, maps + "\\bm.tex") && put_file(l, l.feetSpecular, maps + "\\mm.tex") &&
                          put_file(l, l.feetNormal, maps + "\\nm.tex");
            if (!l.feetShown)
                snprintf(l.status, sizeof l.status, "The stocking's feet could not go on this body.");
        }
    }
    if (okay)
        mark_used(folder);
    return okay;
}
static bool made(const std::string &folder) { return exists(folder + "\\bm.tex") && exists(folder + "\\mm.tex") && exists(folder + "\\nm.tex"); }
// The look's maps are all there: the legs', and the body's and the feet's (merged when both) when the spec has them.
static bool look_made(const Layer &l, const std::string &folder) {
    if (!l.skinStamp.empty() && !exists(folder + "\\" + stocking_reuse::kPartsFile))
        return false;
    bool hands = wants_hands(l);
    const char *skin = skin_maps(wants_body(l), wants_feet(l), hands && hands_on_body(l));
    return made(folder) && (!*skin || made(folder + "\\" + skin)) && (!hands || hands_on_body(l) || made(folder + "\\hands"));
}

static void take_off(Layer &l, const Costume &co) {
    TexInfo t;
    l.shown.clear();
    if(l.figureMode) {
        const std::string* names[3]={&l.diffuse,&l.specular,&l.normal};
        for(int i=0;i<3;i++) if(tex_parse(l.source[i].data(),l.source[i].size(),t)) put_texture(*names[i],t,l.source[i].data());
        if(skin_shown(l).body) body_off(l,co); // her NPC body's own (loaded_texture finds its archive)
        l.installed=nullptr;return;
    }
    for (const std::string *texture : {&l.diffuse, &l.normal, &l.specular})
        put_own(l, co, *texture);
    SkinParts shown = skin_shown(l); // what the live textures hold, not what was last put on (a rescan forgot that)
    if (shown.body)
        body_off(l, co);
    if (shown.feet)
        feet_off(l, co);
    if (shown.hands)
        hands_off(l, co);
    l.installed = nullptr;
}
// The game scales a diffuse map's colours by the map's own scale: a part on another texture than the legs takes the
// look's colours times the legs' scale over its own, so the same look is as bright on every part.
static void scale_colours(StockingJob &j, float factor) {
    if (!(factor > 0) || factor == 1)
        return;
    for (uint8_t *c3 : {j.fabric, j.motif, j.gloveLook.fabric, j.gloveLook.motif}) // (the gloves' own look's too)
        for (int i = 0; i < 3; i++)
            c3[i] = (uint8_t)std::min(255.0f, std::round(c3[i] * factor));
}
// A look's parts' keys (stocking_reuse.h) as start_job makes them: the legs footless only where the costume offers it,
// a body only where it has one, the hands covered only where it can.
static std::pair<std::string, std::string> part_keys(const Layer &l, const StockingSpec &p) {
    return {stocking_reuse::legs_key(p, p.footless && foot_choice(l)), p.body && body_choice(l) ? stocking_reuse::body_key(p, covers_hands(l, p)) : ""};
}
static bool start_job(Layer &l, const std::string &spec, const std::string &out) {
    StockingSpec p;
    if (!stocking_spec_parse(spec, p) || InterlockedCompareExchange(&job.state, JobRunning, JobIdle) != JobIdle)
        return false;
    StockingJob w;
    for(int i=0;i<3;i++) w.source[i]=l.source[i], w.original[i]=l.original[i];
    w.folder = l.dataFolder, w.data = coords_of(w.folder), w.material = p.material, w.pattern = p.pattern, w.cut = p.cut, w.out = out;
    char garter[32];
    GetPrivateProfileStringA("Legs", "Garter", "0", garter, sizeof garter, (l.dataFolder + "\\stockings.ini").c_str());
    w.garterAt = strtof(garter, nullptr);
    std::string first = p.material.empty() ? p.pattern : p.material;
    w.width = (int)pattern_float(l.dataFolder, first, "Width", 0), w.height = (int)pattern_float(l.dataFolder, first, "Height", 0);
    if (tiled(l.dataFolder)) { // the layers are made from the library; the map gives the size (a baked meta.ini may not exist)
        stocking_tiles::Coords c;
        w.lib = libFolder;
        if (c.open(w.data + "\\coord.z"))
            w.width = c.width, w.height = c.height;
    }
    w.materialGain = p.material.empty() ? 1 : pattern_float(l.dataFolder, p.material, "Gain", 1);
    w.patternGain = p.pattern.empty() ? 1 : pattern_float(l.dataFolder, p.pattern, "Gain", 1);
    w.patternGround = !p.pattern.empty() && pattern_float(l.dataFolder, p.pattern, "Ground", 0) != 0;
    w.denier = p.denier, w.gloss = p.gloss, w.diffuseScale = l.diffuseScale, w.footless = p.footless && foot_choice(l), w.patternScale = p.scale, w.patternAngle = p.angle;
    w.patternStrength = p.strength, w.partColours = p.partColours && !p.cut.empty();
    memcpy(w.parts, p.parts, sizeof w.parts);
    w.cutValues = p.cutValues;
    memcpy(w.fabric, p.colour, 3), memcpy(w.motif, p.motif, 3);
    CreateDirectoryA(l.folder.c_str(), nullptr); // a costume with only its mods' data has no folder yet
    CreateDirectoryA((l.folder + "\\presets").c_str(), nullptr);
    CreateDirectoryA(out.c_str(), nullptr);
    StockingJob b; // the body: the legs' look on the body's data, without the legs' cut, foot or skin source
    job.gloveLength = job.armLength = 0;
    if (p.body && body_choice(l)) {
        stocking_tiles::Coords c;
        b = w;
        b.folder = l.bodyFolder, b.data = coords_of(b.folder), b.out = out + "\\body", b.cut.clear(), b.cutValues.clear();
        b.footless = false, b.body = true, b.garterAt = 0, b.partColours = false, b.diffuseScale = l.bodyScale;
        char arm[32]; // the armhole to the wrists: a share of it is the sleeves' length
        GetPrivateProfileStringA("Body", "ArmLength", "0", arm, sizeof arm, (b.folder + "\\stockings.ini").c_str());
        b.sleeveCut = p.body == 1 ? p.armhole : p.sleeveLength >= 1 ? 1e9f : p.sleeveLength * strtof(arm, nullptr);
        b.hemSize = p.hemSize, b.hemDensity = p.hemDensity, b.hands = covers_hands(l, p);
        if (b.hands && !stocking_whole_sleeves(p)) // gloves: their length up the arm (job_thread places the top)
            job.gloveLength = p.gloveLength, job.armLength = strtof(arm, nullptr);
        b.neckline = p.neckline, b.neckValue = p.neckValue; // its own neckline (stocking_neckline.h)
        memcpy(b.neckExtra, p.neckExtra, sizeof b.neckExtra);
        for (int i = 0; i < 3; i++) // the variant's own skin, as the legs' and the feet's (a mod's repainted skin stays)
            b.source[i] = l.bodySource[i], b.original[i] = l.bodyOriginal[i];
        if (const auto &own = p.bodyLook; own.own) { // its own look: as the legs' fields above
            b.material = own.material, b.pattern = own.pattern, b.denier = own.denier, b.gloss = own.gloss;
            b.patternScale = own.scale, b.patternAngle = own.angle, b.patternStrength = own.strength;
            b.materialGain = own.material.empty() ? 1 : pattern_float(l.dataFolder, own.material, "Gain", 1);
            b.patternGain = own.pattern.empty() ? 1 : pattern_float(l.dataFolder, own.pattern, "Gain", 1);
            b.patternGround = !own.pattern.empty() && pattern_float(l.dataFolder, own.pattern, "Ground", 0) != 0;
            memcpy(b.fabric, own.colour, 3), memcpy(b.motif, own.motif, 3);
        }
        if (const auto &own = p.gloveLook; b.hands && own.own) { // the gloves' own look (stocking_glove::look_share)
            StockingJob::Look &g = b.gloveLook;
            g.material = own.material, g.pattern = own.pattern, g.denier = own.denier, g.gloss = own.gloss;
            g.patternScale = own.scale, g.patternAngle = own.angle, g.patternStrength = own.strength;
            g.materialGain = own.material.empty() ? 1 : pattern_float(l.dataFolder, own.material, "Gain", 1);
            g.patternGain = own.pattern.empty() ? 1 : pattern_float(l.dataFolder, own.pattern, "Gain", 1);
            g.patternGround = !own.pattern.empty() && pattern_float(l.dataFolder, own.pattern, "Ground", 0) != 0;
            memcpy(g.fabric, own.colour, 3), memcpy(g.motif, own.motif, 3);
            b.gloveOwn = true;
        }
        scale_colours(b, l.diffuseScale / l.bodyScale); // as bright as the legs (Excella's body 0.72 against her legs' 0.84)
        if (c.open(b.data + "\\coord.z"))
            b.width = c.width, b.height = c.height;
        CreateDirectoryA(b.out.c_str(), nullptr);
    }
    StockingJob f; // the feet: the legs' look on the feet's data, without the legs' cut or skin source
    if (!p.footless && feet_choice(l)) {
        stocking_tiles::Coords c;
        f = w;
        f.folder = l.feetFolder, f.data = coords_of(f.folder), f.out = out + "\\feet", f.cut.clear(), f.cutValues.clear();
        f.footless = false, f.garterAt = 0, f.partColours = false, f.diffuseScale = l.feetScale;
        for (int i = 0; i < 3; i++) // the variant's own skin (a recoloured one stays so round the feet)
            f.source[i] = l.feetSource[i], f.original[i] = l.feetOriginal[i];
        scale_colours(f, l.diffuseScale / l.feetScale);
        if (c.open(f.data + "\\coord.z"))
            f.width = c.width, f.height = c.height;
        CreateDirectoryA(f.out.c_str(), nullptr);
    }
    StockingJob h; // the hands: the body's look (its own too) on the hands' data, after the body (shaded by its relief)
    if (b.hands) {
        stocking_tiles::Coords c;
        h = b;
        h.folder = hands_folder(l), h.data = coords_of(h.folder), h.out = out + "\\hands", h.body = false, h.hands = false, h.diffuseScale = l.handsScale;
        h.glove = !stocking_whole_sleeves(p); // short sleeves or none: a glove hemmed at the wrist (h.sleeveCut the body's),
                                              // or up the arm (gloveTop, placed in job_thread)
        for (int i = 0; i < 3; i++) // the hands' own skin is their data's (the body's sources are another texture)
            h.source[i].clear(), h.original[i] = l.handsOriginal[i];
        // the game scales a diffuse map's colours by its own scale: the fabric on the hands' texture (Tribal 0.82,
        // Clubbin 0.79 against the body's 1) as bright as the body's (host check: 15% darker at the wrist unscaled)
        scale_colours(h, l.bodyScale / l.handsScale);
        if (c.open(h.data + "\\coord.z"))
            h.width = c.width, h.height = c.height;
        CreateDirectoryA(h.out.c_str(), nullptr);
    }
    if (!l.skinStamp.empty()) {
        w.skinPaint = parts_skin_paints(l.character, l.costume, l.diffuse);
        if (!b.out.empty())
            b.skinPaint = parts_skin_paints(l.character, l.costume, l.bodyDiffuse);
        if (!f.out.empty())
            f.skinPaint = parts_skin_paints(l.character, l.costume, l.feetDiffuse);
        if (!h.out.empty())
            h.skinPaint = parts_skin_paints(l.character, l.costume, l.handsDiffuse);
    }
    job.handsOnBody = hands_on_body(l);
    // the parts' keys, and those of the saved presets' looks (made before looks kept their parts.ini)
    std::tie(job.legsKey, job.bodyKey) = part_keys(l, p);
    job.presetLooks.clear();
    if (l.skinStamp.empty()) // only the older, uncoloured looks can lack their parts.ini
        for (const std::string &text : preset_specs(l))
            if (StockingSpec s; stocking_spec_parse(text, s)) {
                auto [legs, body] = part_keys(l, s);
                job.presetLooks.push_back({stocking_spec_folder(l.cacheKey, text), stocking_reuse::parts_format(legs, body)});
            }
    job.work = w, job.body = b, job.feet = f, job.hands = h, job.layerKey = layer_key(l), job.progress = 0;
    HANDLE thread = CreateThread(nullptr, 0, job_thread, nullptr, 0, nullptr);
    if (!thread)
        return InterlockedExchange(&job.state, JobIdle), false;
    CloseHandle(thread);
    return true;
}

void stockings_invalidate() {
    for (Layer &l : layers)
        l.installed = nullptr;
}
static const Costume *find_costume(const Layer &l, const std::vector<Character> &tree) {
    for (const Character &ch : tree)
        if (ch.name == l.character)
            for (const Costume &co : ch.costumes)
                if (co.name == l.costume)
                    return &co;
    return nullptr;
}
// Only paint when the game has actually loaded the selected source, including its material patch: or, unpatched, any
// of the costume's archives from the same folder (BSAA's vest combinations are one archive each, with the same legs).
// Excella's NPC body: uEm85Excella (the figure viewer, the maps' own source) or a story cutscene's scene archive
// (event\evNNN_NN.arc embeds the same em8500 paths; its legs were host-checked equal in all seven that do, and are
// checked here once per file with stocking_model::compatible). The archive whose legs take the maps, or empty.
// ponytail: any fitting scene archive read this session counts, not only the one drawn now; track the last-opened
// archive per resource if a mod ever ships an Excella scene archive with other legs.
static std::string npc_body_archive(const Layer &l) {
    if (archive_loaded_from("uem85excella.arc", l.sourceFile))
        return "uem85excella.arc";
    if (l.npcModel.empty())
        return "";
    static std::map<std::string, bool> fits; // render thread: scene archive file -> its NPC body's legs take the maps
    std::vector<std::pair<std::string, std::string>> scenes;
    EnterCriticalSection(&redirectLock);
    for (const auto &e : loaded)
        if (event_archive(e.first))
            scenes.push_back(e);
    LeaveCriticalSection(&redirectLock);
    for (const auto &[key, file] : scenes) {
        auto hit = fits.find(file);
        if (hit == fits.end()) {
            bool body = false, fit = false;
            for (const ArcEntry &e : archive_table(file))
                if (e.type == kModelType && !_stricmp(e.path.c_str(), "pawn\\em\\em85\\model\\em8500")) {
                    std::vector<uint8_t> packed, model;
                    stocking_model::Model m;
                    body = true;
                    fit = read_part(file, e.offset, e.packed, packed) && zlib_inflate(packed.data(), packed.size(), e.size, model) &&
                          stocking_model::compatible(l.npcModel, model, l.diffuse, m);
                    break;
                }
            if (body)
                log_line(("Stockings Excella: cutscene archive " + key + (fit ? ": her legs take the figure's stockings" : ": her legs differ, no stockings")).c_str());
            hit = fits.emplace(file, fit).first;
        }
        if (hit->second)
            return key;
    }
    return "";
}
static const Costume *active_costume(const Layer &l, const std::vector<Character> &tree) {
    const Costume *co = find_costume(l, tree);
    std::string folder = l.sourceFile.substr(0, l.sourceFile.find_last_of('\\') + 1);
    return co && !co->shuffle && l.compatible && !l.spec.empty() && (l.figureMode ? !npc_body_archive(l).empty() :
        (loaded_archive(*co,l.sourceFile) || loaded_archive(*co,l.preparedFile) || (!l.cachePrefix.empty() && loaded_archive(*co,l.cachePrefix,true)) ||
         (l.patchedFile.empty() && !folder.empty() && loaded_archive(*co,folder,true)))) ? co : nullptr;
}
// The figure viewer's archive for a costume archive (lower case): made on the render thread, read where a figure opens.
static std::mutex figureFilesLock;
static std::map<std::string, std::string> figureFiles;
static void publish_figure_file(const std::string &file, const std::string &figure) {
    std::lock_guard<std::mutex> hold(figureFilesLock);
    if (figure.empty())
        figureFiles.erase(lower(file));
    else
        figureFiles[lower(file)] = figure;
}
std::string stockings_figure_file(const std::string &file) {
    std::lock_guard<std::mutex> hold(figureFilesLock);
    auto hit = figureFiles.find(lower(file));
    return hit == figureFiles.end() ? "" : hit->second;
}
static std::string preparedRoot; // stockings_redirects' root, for preparing the layers again
// The layers prepared again for a changed source (Excella's NPC body), on a scratch redirect table as apply_selection
// builds it: the game's table and the body draws cutscene faces follow stay as they are (a layer on the NPC body patches
// no archive), and no selection is put (that reloaded the shown figure).
static void prepare_again(const std::vector<Character> &tree) {
    Redirects scratch = build_redirects(preparedRoot, tree);
    scratch.erase(std::remove_if(scratch.begin(), scratch.end(), [](const auto &d) { return d.second.size() == 1 && !exists(d.second[0]); }), scratch.end());
    stockings_redirects(preparedRoot, tree, scratch);
}
// The layers' looks for Plain wearing their costume (scenes.cpp): a look on a costume whose variant takes stockings.
static void publish_looks() {
    std::vector<StockingLook> looks;
    for (const Layer &l : layers)
        if (l.compatible && !l.figureMode && !l.glassesOnly && !l.spec.empty() && !l.cacheKey.empty()) {
            StockingLook look{l.character, l.costume, l.diffuse, l.specular, l.normal, spec_folder(l, l.spec), {}};
            if (const char *skin = skin_maps(wants_body(l), wants_feet(l), wants_hands(l) && hands_on_body(l)); !wants_body(l) && *skin) {
                std::string feet = look.folder + "\\feet\\";
                look.more = {{l.feetDiffuse, feet + "bm.tex"}, {l.feetSpecular, feet + "mm.tex"}, {l.feetNormal, feet + "nm.tex"}};
            } else if (*skin) {
                std::string body = look.folder + "\\" + skin + "\\";
                look.more = {{l.bodyDiffuse, body + "bm.tex"}, {l.bodySpecular, body + "mm.tex"}, {l.bodyNormal, body + "nm.tex"}};
                for (size_t n = 0; n < l.bodyHide.size(); n++)
                    look.more.push_back({l.bodyHide[n], l.bodyFolder + "\\hide_" + std::to_string(n) + ".tex"});
            }
            if (wants_hands(l) && !hands_on_body(l)) { // hands of their own (a diffuse map alone: Clubbin's)
                std::string hands = look.folder + "\\hands\\";
                look.more.push_back({l.handsDiffuse, hands + "bm.tex"});
                if (!l.handsSpecular.empty())
                    look.more.push_back({l.handsSpecular, hands + "mm.tex"}), look.more.push_back({l.handsNormal, hands + "nm.tex"});
                else if (!l.handsSheen.empty()) // the specular map the archive Plain is made from adds (hand_sheen.h)
                    look.more.push_back({l.handsSheen, hands + "mm.tex"});
            }
            looks.push_back(look);
        }
    publish_stocking_looks(looks);
}
// Whether the spec asks for covered hands (the archive loaded next hides nails of their own then).
static bool spec_hands(const Layer &l) {
    StockingSpec p;
    return !l.spec.empty() && stocking_spec_parse(l.spec, p) && p.body && p.hands;
}
// The texture covered hands are put on: their own, or the body's (Excella's).
static const std::string &hands_texture(const Layer &l) { return hands_on_body(l) ? l.bodyDiffuse : l.handsDiffuse; }
// Whether covered hands are on the live textures now: the look last put on (not the spec: while a new look is made the
// old one stays) covers them and its maps hold their texture (else a load gave it back, or the body refused them).
static bool hands_covered_now(const Layer &l) {
    StockingSpec p;
    return !l.glassesOnly && !l.shown.empty() && stocking_spec_parse(l.shown, p) && covers_hands(l, p) &&
           !texture_source(live_name(l, hands_texture(l))).empty();
}
// The gloves' base colour while a costume's covered hands are on: their own look's, else the body's, else the legs'.
bool stockings_glove_colour(const std::string &character, const std::string &costume, uint8_t rgb[3]) {
    for (const Layer &l : layers) {
        StockingSpec p;
        if (l.character != character || l.costume != costume || !hands_covered_now(l) || !stocking_spec_parse(l.shown, p))
            continue;
        memcpy(rgb, p.gloveLook.own ? p.gloveLook.colour : p.bodyLook.own ? p.bodyLook.colour : p.colour, 3);
        return true;
    }
    return false;
}
bool stockings_hands_covered(const std::string &texture) {
    for (const Layer &l : layers)
        if (hands_covered_now(l) && !_stricmp(live_name(l, hands_texture(l)).c_str(), texture.c_str()))
            return true;
    return false;
}
// The glasses and nails state on the live model: the glasses as set, nails of their own hidden while covered hands are
// on (nails.h). Settled again when either changes or the costume's texture was loaded anew (its model too: the NPC
// body's archive is not patched); the redirected archive has the state from the next load.
static void settle_model(Layer &l) {
    if (l.modelPath.empty())
        return;
    // (the glasses go on any variant, whose model may not draw the legs' texture: not loaded is put_model_indices' to say)
    IDirect3DTexture9 *seen = l.diffuse.empty() ? nullptr : game_texture(live_name(l, l.diffuse));
    int base = (l.hideGlasses && !l.modelIndices[1].empty() ? 1 : 0) | (hands_covered_now(l) && !l.modelIndices[2].empty() ? 2 : 0);
    int clothes = l.hideClothes & l.clothes, want = base | clothes << 2; // the developer option's garments (clothes.cpp)
    if (l.modelIndices[base].empty() || (want == l.liveModel && seen == l.liveModelSeen))
        return;
    auto state = [&](int s, int c) { // a glasses/nails state with garments hidden
        std::vector<uint16_t> out = l.modelIndices[s];
        for (int g = 0; g < 3; g++)
            if (c & (1 << g))
                garments::hide_indices(out, l.clothesRanges[g]);
        return out;
    };
    std::vector<uint16_t> target = l.clothes ? state(base, clothes) : std::vector<uint16_t>();
    const std::vector<uint16_t> &put = l.clothes ? target : l.modelIndices[base];
    int r = -1;
    for (int other = 0; other < 4 && r == -1; other++) // the buffer must hold one of the known states
        if (!l.modelIndices[other].empty()) {
            if (!l.clothes)
                r = put_model_indices(l.modelPath, put, l.modelIndices[other]);
            for (int c : garments::states(l.clothes)) // the option on: each garment state over each of those
                if (l.clothes && r == -1)
                    r = put_model_indices(l.modelPath, put, state(other, c));
        }
    if (r == -2) // the model is not loaded: the next load comes from the redirected archive
        return;
    int was = l.liveModel;
    l.liveModel = want, l.liveModelSeen = seen;
    if (!l.glasses.empty() && (was < 0 || (was ^ want) & 1))
        l.glassesStatus = r == -1 ? "The loaded model differs; shows at the next scene load." : "";
    if (l.clothes && (was < 0 || (was ^ want) >> 2))
        l.clothesStatus = r == -1 ? "The loaded model differs; shows at the next scene load." : "";
    std::string hidden = l.clothes ? ", clothes hidden: " + (clothes ? garments::format(clothes) : std::string("none")) : "";
    if (was != want || r == 1)
        log_line(("Model " + layer_key(l) + (l.figureMode ? " figure" : "") + ": glasses " + (want & 1 ? "hidden" : "shown") + ", nails " +
                  (want & 2 ? "hidden" : "shown") + hidden + (r == 1 ? " on the live model" : r == 0 ? ": live model already so" : ": live model differs, left alone")).c_str());
}
static void put_looks(const std::vector<Character> &tree);
void stockings_frame(const std::vector<Character> &tree) {
    frame++;
    if (frame % 15 == 0) {
        if (!ImGui::IsAnyMouseDown()) // wait for a colour drag to finish before regenerating
            for (Layer &l : layers)
                if (const Costume *co = find_costume(l, tree))
                    l.skinStamp = parts_skin_original(*co) ? parts_skin_stamp(l.character, l.costume) : "";
        publish_looks(); // the spec and skin change from the panel
    }

    if(frame%15==0 && live_ready()) for(Layer& l:layers) if(l.character=="excella" && l.costume=="Tricell") {
        const Costume* co=find_costume(l,tree);
        // Her NPC body's leg map is in: the figure viewer (fig06) or a story cutscene shows her.
        bool shown=co && !co->shuffle && lower(co->variants[co->selected].name)=="original" && texture_ready("pawn\\em\\em85\\model\\em8500_03_BM");
        static bool heldLogged=false;
        bool figure=excella_npc_source(l.figureMode,shown,figure_reload_pending(),figure_reload_viewing());
        if(figure!=shown && !heldLogged) log_line("Stockings Excella: source held while the figure reloads"),heldLogged=true;
        if(figure==shown) heldLogged=false;
        if(figure!=l.figureMode) {
            if(co && l.installed && game_texture(l.diffuse)==l.installed) take_off(l,*co);
            l.figureMode=figure;l.installed=nullptr;l.shown.clear();l.shownFolder.clear();l.failed.clear();l.preparedFile.clear();
            prepare_again(tree);
            std::string body=figure?npc_body_archive(l):"";
            log_line(!figure?"Stockings Excella: playable source selected":("Stockings Excella: NPC body source selected ("+(body.empty()?std::string("no loaded archive with her legs yet"):body)+")").c_str());
            if(figure && body.empty()) {
                snprintf(l.status,sizeof l.status,"Her NPC body's archive was not observed; reopen the figure or scene.");
                log_line("Stockings Excella: waiting for the NPC body archive read");
            }
        }
    }
    LONG state = job.state;
    if (state == JobDone || state == JobFailed) {
        for (Layer &l : layers)
            if (layer_key(l) == job.layerKey && !l.spec.empty() && spec_folder(l, l.spec) == job.work.out) {
                if (state == JobFailed)
                    l.failed = job.work.out, snprintf(l.status, sizeof l.status, "Could not generate the stockings.");
                else
                    prune_looks(l); // the frame check below puts the new folder on
            }
        InterlockedExchange(&job.state, JobIdle);
    }
    if (frame % 15 || !live_ready())
        return;
    for (Layer &l : layers) // a spec's hands changed: the archive loaded next hides the nails, or shows them, and gives
                            // diffuse-only hands their specular map, or not (prepared again)
        if (!l.figureMode && l.compatible && spec_hands(l) != l.preparedNails && (!nails::materials_for(l.modelPath).empty() || l.handsSheenable))
            if (const Costume *co = find_costume(l, tree)) {
                wardrobe_redirect(*co); // a figure has the hands' map always (stockings_figure_file): nothing reloads
            }
    if (job.state == JobIdle)
        put_looks(tree);
    for (Layer &l : layers) // after the looks: a load's model settles with the hands it has now
        settle_model(l);
}

// The legs' (and the body's...) looks on the live textures where the costume is worn and its texture was loaded anew
// or the spec changed.
static void put_looks(const std::vector<Character> &tree) {
    for (Layer &l : layers) {
        std::string diffuse = live_name(l, l.diffuse);
        IDirect3DTexture9 *now = diffuse.empty() ? nullptr : game_texture(diffuse);
        if (!now) {
            l.installed = nullptr;
            l.shownFolder.clear();
            continue;
        }
        // Plain wearing the costume: its archive is Plain's own, composed (scenes.cpp), so the costume's is not loaded
        const Costume *plainWorn = diffuse != l.diffuse ? find_costume(l, tree) : nullptr;
        if (plainWorn && (plainWorn->shuffle || !l.compatible || l.spec.empty() || l.figureMode))
            plainWorn = nullptr;
        if (!plainWorn && !active_costume(l, tree)) { // none, or another variant: the costume's own legs back
            if (l.installed && now == l.installed)
                if (const Costume *co = find_costume(l, tree))
                    take_off(l, *co);
            l.installed = nullptr;
            l.shownFolder.clear();
            continue;
        }
        // The game loads the costume without stockings at every scene load: put them on when its texture changed.
        std::string folder = spec_folder(l, l.spec);
        if (now == l.installed && l.shownFolder == folder)
            continue;
        if (look_made(l, folder)) {
            if (const Costume *co = find_costume(l, tree); co && put_on(l, folder, *co))
                l.shown = l.spec, l.shownFolder = folder, l.status[0] = (wants_body(l) && !l.bodyShown) || (wants_feet(l) && !l.feetShown) ||
                                                (wants_hands(l) && !hands_on_body(l) && !l.handsShown) ? l.status[0] : 0; // keeps put_on's word on the body, feet or hands
        } else if (l.failed != folder) {
            const Costume *co = find_costume(l, tree);
            // A drag may have changed the controls since this folder was chosen.
            if (!co || !parts_skin_original(*co) || parts_skin_stamp(l.character, l.costume) == l.skinStamp)
                start_job(l, l.spec, folder);
        }
    }
}


// Render-thread preparation; only complete, validated archives are published to the loader's redirect table. The
// selected archive's model may be patched: Business's leg lighting while stockings are on (a compatible variant only)
// and hidden glasses (any variant), into one cached archive per combination.
// Checks the variant's leg textures and model against the game's; fills the layer's sources and cache key.
// The variant's own diffuse, specular and normal TEX of these names (the generator's sources), checked for its formats.
// A specular or normal name may be empty (a hand material with a diffuse map alone): that texture stays empty.
static bool read_sources(const std::vector<ArcEntry>& entries,const std::vector<uint8_t>& arc,const std::string* names[3],std::vector<uint8_t> (&out)[3]) {
    bool okay=true;
    for(int i=0;i<3;i++) {
        out[i].clear();
        if(i && names[i]->empty()) continue;
        for(const ArcEntry& t:entries) if(t.type==kTexType && lower(t.path)==lower(*names[i])) // the data's names follow the model's case
            okay=okay && zlib_inflate(arc.data()+t.offset,t.packed,t.size,out[i]);
        TexInfo t;
        okay=okay && !out[i].empty() && tex_parse(out[i].data(),out[i].size(),t);
        if(okay) {
            okay=i==2?t.format==0x35545844:(t.format==0x31545844 || t.format==0x35545844);
            for(float v:t.scale) okay=okay && std::isfinite(v);
        }
    }
    return okay;
}
// A part's game textures when its data folder has no skin files (stocking_skin.h; with them, nothing to read): `original`,
// the textures its data was made from, out of `entries`/`arc` (the game's archive) when `needOriginal` (the skin drawn on is
// another's), checked with the skin the data is made on (`original`, else `source`) against its maps' proportions
// (coord.z). False, logged once, when they cannot be read or do not fit: a costume archive replaced by another layout.
static bool game_skin(const std::string& what,const std::string& folder,const std::vector<uint8_t> (&source)[3],bool needOriginal,
                      const std::vector<ArcEntry>& entries,const std::vector<uint8_t>& arc,const std::string* names[3],std::vector<uint8_t> (&original)[3]) {
    for(auto& o:original) o.clear();
    if(stocking_skin::has_files(folder)) return true;
    std::vector<uint8_t> head;
    uint32_t size[2]={0,0};
    if(read_part(coords_of(folder)+"\\coord.z",0,16,head) && head.size()==16 && !memcmp(head.data(),"SCRD",4)) memcpy(size,&head[8],8);
    bool okay=size[0] && size[1] && (!needOriginal || read_sources(entries,arc,names,original));
    const auto& data=needOriginal?original:source;
    for(int i=0;i<3 && okay;i++) okay=(i && data[i].empty()) || stocking_skin::fits(data[i],(int)size[0],(int)size[1],i==2);
    if(!okay) {
        for(auto& o:original) o.clear();
        log_line(("Stockings "+what+": the game's textures do not fit the data in "+folder+": off").c_str());
    }
    return okay;
}
static bool check_legs(Layer& l,const std::vector<ArcEntry>& entries,const std::vector<uint8_t>& arc,const std::vector<uint8_t>& original,
                       const std::vector<uint8_t>& model,stocking_model::Model& m) {
    if(!stocking_model::compatible(original,model,l.diffuse,m)) return false;
    const std::string* names[3]={&l.diffuse,&l.specular,&l.normal};
    return read_sources(entries,arc,names,l.source);
}
void stockings_redirects(const std::string& root,const std::vector<Character>& tree,Redirects& redirects) {
    preparedRoot=root;
    std::string archives=root.substr(0,root.size()-8)+"nativePC_MT\\Image\\Archive\\";
    for(Layer& l:layers) {
        l.compatible=false;
        bool nailsWanted=spec_hands(l);
        l.preparedNails=nailsWanted; // (the frame prepares again when the spec's hands change)
        const Costume* co=find_costume(l,tree);
        if(!co || co->shuffle) continue;
        auto use_data=[&](const std::string& folder) { // the texture names and scale of a data folder
            std::string textureIni=folder+"\\stockings.ini";
            auto textureName=[&](const char* key) { char name[128];GetPrivateProfileStringA("Textures",key,"",name,sizeof name,textureIni.c_str());return std::string(name); };
            l.dataFolder=folder;
            l.diffuse=textureName("Diffuse"),l.normal=textureName("Normal"),l.specular=textureName("Specular");
            l.diffuseScale=diffuse_scale(textureIni); // the figure's own data may have another
            read_body(l);
            return !l.diffuse.empty() && !l.normal.empty() && !l.specular.empty();
        };
        std::string costumeData=l.folder+(l.figureMode?"\\_figure":"");
        bool hasCostumeData=use_data(costumeData); // a costume may have none: then only its mods' own data serves
        bool legsWanted=!l.spec.empty();
        std::vector<std::string> glasses=l.figureMode || !l.hideGlasses?std::vector<std::string>{}:l.glasses;
        int clothes=l.figureMode?0:l.hideClothes&l.clothes; // the developer option's garments in the archive (the NPC body: live only)
        std::vector<std::string> keys=l.figureMode?std::vector<std::string>{"uem85excella.arc"}:costume_keys(*co);
        for(const std::string& key:keys) {
            if(!l.figureMode && key.compare(0,3,"fig")==0) continue; // a figure archive is not the costume's source
            std::string file=archives+key;
            if(const std::string* hit=find_redirect(redirects,key)) file=*hit;
            WIN32_FILE_ATTRIBUTE_DATA info;
            if(!GetFileAttributesExA(file.c_str(),GetFileExInfoStandard,&info)) continue;
            std::string own=file.substr(0,file.find_last_of('\\'))+"\\_stockings"+(l.figureMode?"\\_figure":"");
            std::string pack;
            for(const auto& p:l.packs) if(!l.figureMode && p.first==lower(file)) pack=p.second;
            bool ownData=(exists(own+"\\stockings.ini") && use_data(own)) || (!pack.empty() && use_data(pack)); // made from this variant's own legs
            if(!ownData && !(hasCostumeData && use_data(costumeData)) && !l.glassesOnly) continue; // glasses-only: the model alone
            char stamp[120];snprintf(stamp,sizeof stamp,"%lu-%lu-%lu-%lu-%d%d%d%d%d",info.nFileSizeHigh,info.nFileSizeLow,info.ftLastWriteTime.dwHighDateTime,
                                     info.ftLastWriteTime.dwLowDateTime,legsWanted,!glasses.empty(),ownData,nailsWanted,clothes);
            if(l.preparedFile!=file || l.preparedStamp!=stamp) {
                l.patchedFile.clear(),l.preparedFile.clear(),l.legsOkay=false,l.bodyFits=false,l.feetFits=false,l.handsFits=false;
                l.handsSheen.clear(),l.handsSheenable=false;
                std::vector<uint8_t> ref,arc,model,original;
                if(!read_file(archives+key,ref) || !read_file(file,arc)) continue;
                auto entries=arc_entries(arc.data(),arc.size()), refs=arc_entries(ref.data(),ref.size());
                const ArcEntry* e=arc_main_model(entries),*r=arc_main_model(refs);
                if(!e || !r || e->path!=r->path || !zlib_inflate(arc.data()+e->offset,e->packed,e->size,model) ||
                   !zlib_inflate(ref.data()+r->offset,r->packed,r->size,original)) continue;
                // every state of the glasses and the nails (nails.h), for putting the state on the live model
                std::vector<unsigned> nailMaterials=l.handsDiffuse.empty()?std::vector<unsigned>{}:nails::materials_for(e->path);
                bool glassesKnown=!l.glasses.empty() && !l.figureMode;
                l.modelPath.clear(),l.liveModel=-1;
                for(auto& m:l.modelIndices) m.clear();
                for(int g=0;g<3;g++) l.clothesRanges[g]=garments::ranges(model,l.clothesRules,(1<<g)&l.clothes);
                if(glassesKnown || !nailMaterials.empty() || l.clothes) {
                    l.modelPath=e->path;
                    for(int s=0;s<4;s++) {
                        auto m=model;
                        if((!(s&1) || (glassesKnown && glasses::hide(m,l.glasses)>0)) && (!(s&2) || nails::hide(m,nailMaterials,l.handsDiffuse)>0))
                            l.modelIndices[s]=glasses::indices(m);
                    }
                    if(!nailMaterials.empty()) log_line(("Stockings "+layer_key(l)+(l.figureMode?" figure":"")+": nails of their own "+
                                                         (l.modelIndices[2].empty()?"not found, left as they are":"hidden while the hands are covered")).c_str());
                }
                if(l.figureMode) l.npcModel=model; else l.npcModel.clear();
                stocking_model::Model m;
                l.legsOkay=!l.glassesOnly && check_legs(l,entries,arc,ownData?model:original,model,m); // its own data fits its own legs
                // The data's skin when its folder has none (stocking_skin.h): the game's textures, its archive's beside a
                // variant's own skin; each part's data is the variant's own (made on its skin) or the costume's.
                bool gameOwn=file==archives+key;
                const std::string* legNames[3]={&l.diffuse,&l.specular,&l.normal};
                if(l.legsOkay) l.legsOkay=game_skin(layer_key(l)+" legs",l.dataFolder,l.source,!gameOwn && !ownData,refs,ref,legNames,l.original);
                if(l.legsOkay) // which skin and which coordinate files (once a prepare)
                    log_line(("Stockings "+layer_key(l)+(l.figureMode?" figure":"")+": skin from "+(stocking_skin::has_files(l.dataFolder)?"the data's files":
                              l.original[0].empty()?"the game's textures":"the variant's textures over the game's")+", data "+coords_of(l.dataFolder)).c_str());
                // The body's and the feet's data fit the variant's (its own data: made for it; the costume's: its mesh on
                // that texture is the original's, as a mod that repaints only), and are made on its own skin.
                const std::string* bodyNames[3]={&l.bodyDiffuse,&l.bodySpecular,&l.bodyNormal};
                const std::string* feetNames[3]={&l.feetDiffuse,&l.feetSpecular,&l.feetNormal};
                stocking_model::Model body,feet;
                bool bodyMesh=!l.bodyDiffuse.empty() && stocking_model::compatible(ownData && l.bodyOwn?model:original,model,l.bodyDiffuse,body);
                bool feetMesh=!l.feetDiffuse.empty() && stocking_model::compatible(ownData && l.feetOwn?model:original,model,l.feetDiffuse,feet);
                bool bodyRead=bodyMesh && read_sources(entries,arc,bodyNames,l.bodySource), feetRead=feetMesh && read_sources(entries,arc,feetNames,l.feetSource);
                bodyRead=bodyRead && game_skin(layer_key(l)+" body",l.bodyFolder,l.bodySource,!gameOwn && !(ownData && l.bodyOwn),refs,ref,bodyNames,l.bodyOriginal);
                feetRead=feetRead && game_skin(layer_key(l)+" feet",l.feetFolder,l.feetSource,!gameOwn && !(ownData && l.feetOwn),refs,ref,feetNames,l.feetOriginal);
                // the hands are drawn on their data's skin: the textures of the archive the data was made from
                const std::string* handsNames[3]={&l.handsDiffuse,&l.handsSpecular,&l.handsNormal};
                const std::vector<uint8_t> none[3];
                bool handsOwn=ownData && l.bodyOwn;
                for(auto& o:l.handsOriginal) o.clear();
                l.handsSkin=hands_data(l) && game_skin(layer_key(l)+" hands",hands_folder(l),none,true,handsOwn?entries:refs,handsOwn?arc:ref,handsNames,l.handsOriginal);
                l.bodyFits=l.legsOkay && bodyRead, l.feetFits=l.legsOkay && feetRead;
                l.bodyOff=skin_off_reason(l.legsOkay && !l.bodyDiffuse.empty() && tiled(l.bodyFolder),bodyMesh,bodyRead,false);
                l.feetOff=skin_off_reason(l.legsOkay && feet_data(l),feetMesh,feetRead,true);
                std::string variant=co->selected>=0 && co->selected<(int)co->variants.size()?co->variants[co->selected].name:"?";
                if(!l.bodyDiffuse.empty() && tiled(l.bodyFolder) && l.legsOkay)
                    log_line(("Body stockings "+layer_key(l)+" "+variant+": "+(l.bodyFits?(ownData && l.bodyOwn?"on (its own data)":"on (original data fits)"):"off ("+l.bodyOff+")")).c_str());
                if(feet_data(l) && l.legsOkay)
                    log_line(("Feet stockings "+layer_key(l)+" "+variant+": "+(l.feetFits?(ownData && l.feetOwn?"on (its own data)":"on (original data fits)"):"off ("+l.feetOff+")")).c_str());
                stocking_model::Model hands; // hands of their own: the variant's hand meshes as the data has them
                l.handsFits=l.legsOkay && !l.handsDiffuse.empty() && !hands_on_body(l) && stocking_model::compatible(ownData?model:original,model,l.handsDiffuse,hands);
                if(!l.legsOkay && glasses.empty() && !clothes && !l.glassesOnly) continue; // nothing this layer can do with the variant (glasses-only: prepared once)
                uint32_t hash=2166136261u;
                for(int i=0;i<3;i++) for(uint8_t v:l.source[i]) hash=(hash^v)*16777619u;
                for(int i=0;i<3;i++) for(uint8_t v:l.original[i]) hash=(hash^v)*16777619u; // a replaced original archive: made again
                for(uint8_t v:arc) hash=(hash^v)*16777619u;
                uint32_t scaleBits;memcpy(&scaleBits,&l.diffuseScale,4);hash=(hash^scaleBits)*16777619u; // maps made for another scale are not these
                char cache[32];snprintf(cache,sizeof cache,"v57-%08x",hash);l.cacheKey=cache; // v57: a V neck's back as wide as its front (one line over the shoulders); v56: a camisole's straps straight down (in on a narrower body), hemmed all across; a higher halter front's straight slope under the arm; v55: a halter's higher front on round the side, a camisole's straps out over the shoulders; v54: a halter's band below the neck's edge; v53: body and feet as bright as the legs; v52: Excella's covered hands without her nails' texels (hidden meshes), gloves
                l.cachePrefix=root+"\\_cache\\"+cache+"-"; // the same variant with another patch set (legs, glasses) is the same source
                // One archive per patch set: `legsOn` Business's leg lighting, `sheenOn` the covered hands' specular map
                // (hand_sheen.h; last: it moves the model's sections after the texture table, patch_business's offsets
                // were taken before); glasses and nails as the state has them. `out` empty: nothing to patch.
                std::string sheenName=sheen_texture(l);
                l.handsSheenable=!sheenName.empty() && !l.figureMode && !hand_sheen::materials(model,l.handsDiffuse).empty();
                auto patched=[&](bool legsOn,bool sheenOn,std::string& out,bool& sheen) {
                    auto mdl=model;
                    bool legs=l.legsOkay && legsOn && l.character=="sheva" && l.costume=="Business" && stocking_model::patch_business(mdl,m);
                    bool hid=!glasses.empty() && glasses::hide(mdl,glasses)>0;
                    bool clothesHid=clothes && garments::hide(mdl,l.clothesRules,clothes)>0;
                    bool nailsHid=nailsWanted && !l.figureMode && !l.modelIndices[2].empty() && nails::hide(mdl,nailMaterials,l.handsDiffuse)>0;
                    ArcEntry sheenEntry;
                    std::vector<uint8_t> sheenPacked;
                    sheen=sheenOn && l.handsFits && l.handsSheenable;
                    bool sheenTex=sheen && hand_sheen::archive_entry(entries,arc.data(),l.handsDiffuse,sheenName,sheenEntry,sheenPacked);
                    sheen=sheen && (sheenTex || hand_sheen::has_texture(entries,sheenName)) && hand_sheen::add(mdl,l.handsDiffuse,sheenName)>0;
                    out.clear();
                    if(!(legs || hid || clothesHid || nailsHid || sheen)) return true;
                    std::string folder=root+"\\_cache";
                    out=folder+"\\"+cache+(legs?"-legs":"")+(hid?"-glasses":"")+(clothesHid?"-clothes"+std::to_string(clothes):"")+(nailsHid?"-nails":"")+(sheen?"-sheen":"")+".arc";
                    if(exists(out)) return true;
                    auto packed=stocking_model::pack(mdl);
                    std::vector<ArcPiece> pieces;
                    for(const ArcEntry& entry:entries) {
                        if(&entry==e) { // (its size grows with the sheen's texture name)
                            ArcEntry replaced=entry;replaced.offset=0;replaced.packed=packed.size();
                            replaced.size=mdl.size(),replaced.sizeField=(entry.sizeField&0xe0000000u)|(uint32_t)mdl.size();
                            pieces.push_back({replaced,packed.data()});
                        }
                        else pieces.push_back({entry,arc.data()});
                    }
                    if(sheen && sheenTex) pieces.push_back({sheenEntry,sheenPacked.data()});
                    auto made=arc_write(pieces);
                    CreateDirectoryA(folder.c_str(),nullptr);
                    if(made.empty() || !stocking_gen::write_all(out,made)) return false;
                    cache_added(out);
                    return true;
                };
                bool sheen=false,figureSheen=false;
                std::string figureOut;
                if(!patched(legsWanted,nailsWanted,l.patchedFile,sheen)) { l.patchedFile.clear();continue; }
                if(sheen) l.handsSheen=sheenName;
                // The figure viewer's archive: the leg lighting and the hands' map always (ui: putting stockings or
                // covered hands on then changes textures alone, no figure reload; bare legs show the stockings' lighting)
                if(!l.figureMode && patched(true,true,figureOut,figureSheen)) {
                    publish_figure_file(file,figureOut);
                    if(!l.patchedFile.empty()) publish_figure_file(l.patchedFile,figureOut); // what the redirect table names
                }
                if(l.handsSheenable) log_line(("Stockings "+layer_key(l)+": hands' specular map "+(sheen?"added while covered":nailsWanted?"could not be added":"left out (bare hands)")).c_str());
                l.preparedFile=file;l.preparedStamp=stamp;
            }
            l.skinStamp = parts_skin_original(*co) ? parts_skin_stamp(l.character, l.costume) : "";
            l.sourceFile=l.patchedFile.empty()?file:l.patchedFile;
            if(l.sourceFile!=file) {
                bool found=false;
                for(auto& d:redirects) if(d.first==key) { d.second={l.sourceFile};found=true; }
                if(!found) redirects.push_back({key,{l.sourceFile}});
            }
            l.compatible=l.legsOkay;
            break;
        }
    }
    publish_looks();
}
