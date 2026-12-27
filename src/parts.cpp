// Parts: a costume with a _parts folder (tools/sheva_parts_export.py) gets a colour per part (hair, top, shoes...) in
// the panel. A part is a group of textures, each whole or through a label mask; the colour goes onto the DXT blocks
// of whichever of them the game has loaded (any variant), from the texture file the loaded archive holds, so the
// vanilla, HD and mod sizes all work and a scene load (a new texture object) is painted again.
#include <algorithm>
#include <cfloat>
#include <cstring>
#include "imgui.h"
#include "ui_flow.h"
#include "lang.h"
#include "wardrobe.h"
#include "parts.h"
#include "jill.h"
#include "stockings_gen.h"

struct Part {
    PartDef def;
    bool on = false;
    float rgb[3] = {0.5f, 0.5f, 0.5f};
    float opacity = 1; // mix with the texture as loaded
    bool group = false; // a group: no textures of its own, its edits go to its members
    bool dirty = false; // changed in the panel, not yet saved
};
struct PartUse { // one part's claim on a texture
    size_t part;
    std::string mask; // empty: the whole texture
    int label = 1;
};
static const char *const kNoFailure = "\x01";
struct TextureJob {
    std::string path;
    std::vector<PartUse> uses;
    IDirect3DTexture9 *seen = nullptr;     // the live texture the state below belongs to
    std::string painted, wanted, failed;   // keys of what is on the texture, what was asked at the last check, what failed
                                           // (kNoFailure: none; an empty key is a real request, the texture as loaded)
};
struct CostumeParts {
    std::string character, costume, folder;
    bool swim = false;
    std::vector<Part> parts;
    std::vector<TextureJob> textures;
    std::vector<TextureJob> plainCopies; // the textures' other names now (texture_copies): Plain's copies, story/NPC bodies
    std::vector<std::pair<std::string, std::shared_ptr<const LabelMask>>> masks; // loaded on first use; width 0 when the file is bad
};
static std::vector<CostumeParts> costumes; // render thread
static unsigned frame;
static const unsigned kCheckEvery = 15;

static std::string parts_key(const CostumeParts &c) { return c.character + "/" + c.costume + (c.swim ? "/Bikini" : ""); }
// ponytail: the Bikini comes from the 1010 mod, so Diver and Beach share its colours (one section, synced in the panel)
static std::string section_of(const CostumeParts &c) { return c.swim ? "Parts " + c.character + "/1010/Bikini" : "Parts " + parts_key(c); }
static CostumeParts *find_costume_parts(const std::string &character, const std::string &costume, bool swim = false) {
    for (CostumeParts &c : costumes)
        if (c.character == character && c.costume == costume && c.swim == swim)
            return &c;
    return nullptr;
}
// The costume whose parts a texture follows: of those with an entry for it (pl1400 draws pl1000's maps), the one whose
// archive the game read last; the first when none was read.
static CostumeParts *owner_of(const std::string &texture) {
    CostumeParts *owner = nullptr;
    int newest = -2;
    for (CostumeParts &c : costumes)
        for (const TextureJob &t : c.textures)
            if (!_stricmp(t.path.c_str(), texture.c_str())) {
                int order = load_order("pl" + lower(c.costume) + ".arc");
                if (order > newest)
                    owner = &c, newest = order;
            }
    return owner;
}
static bool skin_part(const Part &p) { return p.def.group == "skin"; }
// Whether the costume's parts go on its maps now: the masks fit the game's own maps only, so not while the archive the
// game read for it is a mod's or a composed one (a mod's maps of the same name take Repaint whole).
static bool parts_apply(const CostumeParts &c) {
    if (c.swim) // its maps are only in the composed archive
        return true;
    return loaded_stock("pl" + lower(c.costume) + ".arc");
}

bool parts_skin_original(const Costume &co) {
    return !co.shuffle && co.selected >= 0 && co.selected < (int)co.variants.size() &&
           !_stricmp(co.variants[co.selected].name.c_str(), "original");
}

std::string parts_skin_stamp(const std::string &character, const std::string &costume) {
    std::string stamp;
    if (auto *c = find_costume_parts(character, costume))
        for (const Part &p : c->parts)
            if (skin_part(p) && p.def.name != "skin face" && p.on && p.opacity > 0)
                stamp += p.def.name + "=" + part_state_format(true, p.rgb, p.opacity) + ";";
    return stamp.empty() ? "" : "skin1;" + stamp;
}

// What a texture should show: its parts that are on, with their colours; empty for the texture as loaded.
static std::string wanted_key(const CostumeParts &c, const TextureJob &t, bool paintSkin) {
    std::string key;
    bool covered = stockings_hands_covered(t.path);
    uint8_t gloveRgb[3];
    const uint8_t *glove = stockings_glove_colour(c.character, c.costume, gloveRgb) ? gloveRgb : nullptr;
    for (const PartUse &u : t.uses) {
        const Part &p = c.parts[u.part];
        if (skin_part(p) && !paintSkin)
            continue;
        bool on = p.on;
        float rgb[3] = {p.rgb[0], p.rgb[1], p.rgb[2]}, opacity = p.opacity;
        part_as_drawn(p.def.name, covered, glove, on, rgb, opacity);
        if (on && opacity > 0)
            key += p.def.name + "=" + part_state_format(true, rgb, opacity) + ";";
    }
    return key;
}

// The Jill Bikini mod's own parts (its colour map composed by jill::compose), on each slot offering it.
static void scan_bikini(const std::string &root, const Character &ch, const Costume &co, std::vector<CostumeParts> &next) {
    if (std::any_of(co.variants.begin(),co.variants.end(),[](const Variant &v){return v.bikini;})) {
        CostumeParts suit;
        suit.character = ch.name;
        suit.costume = co.name;
        suit.swim = true;
        std::string path = jill::cloth(co.name);
        std::string section = section_of(suit);
        char legacy[64];
        GetPrivateProfileStringA(section.c_str(),"Bikini color","",legacy,sizeof legacy,iniPath);
        LabelMask mask = bikini_mask();
        bool gear = bikini_gear_mask(root + "\\jill\\1010\\_parts\\pl1010_bikini_BM.z", mask);
        suit.masks.emplace_back("bikini",std::make_shared<LabelMask>(std::move(mask)));
        // The mod's own face, hair and lashes (renamed _swim by jill::compose): whole maps, no mask.
        struct Row { const char *name, *texture, *mask; int label; float rgb[3]; };
        const Row rows[] = {{"Bikini top",path.c_str(),"bikini",1,{0.23f,0.47f,0.68f}},
                            {"Bikini bottom",path.c_str(),"bikini",2,{0.23f,0.47f,0.68f}},
                            // labels 3.. in tools/rerev_bikini_mask.py GEAR order
                            {"wetsuit",path.c_str(),"bikini",3,{41/255.f,46/255.f,66/255.f}},
                            {"belt & holster",path.c_str(),"bikini",4,{30/255.f,32/255.f,30/255.f}},
                            {"vest",path.c_str(),"bikini",5,{32/255.f,32/255.f,32/255.f}},
                            {"vest gear",path.c_str(),"bikini",6,{49/255.f,48/255.f,46/255.f}},
                            {"buckles",path.c_str(),"bikini",7,{49/255.f,44/255.f,49/255.f}},
                            {"knife",path.c_str(),"bikini",8,{52/255.f,46/255.f,49/255.f}},
                            {"wristbands",path.c_str(),"bikini",9,{41/255.f,40/255.f,30/255.f}},
                            {"headset",path.c_str(),"bikini",10,{24/255.f,24/255.f,24/255.f}},
                            {"hair","_swim_hair00_BM","",0,{33/255.f,20/255.f,10/255.f}},
                            {"eyelashes","_swim_matuge_BM","",0,{57/255.f,46/255.f,41/255.f}},
                            {"face","_swim_face_BM","",0,{115/255.f,77/255.f,63/255.f}}};
        for (const Row &r : rows) {
            if (r.mask[0] && r.label > 2 && !gear) // no gear mask file: top and bottom only
                continue;
            std::string texture = r.mask[0] ? path : jill::body(co.name) + r.texture;
            Part p;
            p.def.name = r.name;
            p.def.textures.push_back({texture,r.mask,r.label});
            memcpy(p.def.colour,r.rgb,sizeof r.rgb);
            memcpy(p.rgb,r.rgb,sizeof r.rgb);
            char text[64];
            GetPrivateProfileStringA(section.c_str(),r.name,r.label == 1 || r.label == 2 ? legacy : "",text,sizeof text,iniPath);
            part_state_parse(text,p.on,p.rgb,&p.opacity);
            auto job = std::find_if(suit.textures.begin(),suit.textures.end(),[&](const TextureJob &t){return t.path == texture;});
            if (job == suit.textures.end())
                job = suit.textures.insert(suit.textures.end(),TextureJob{texture,{},nullptr,"","",kNoFailure});
            job->uses.push_back({suit.parts.size(),r.mask,r.label});
            suit.parts.push_back(p);
        }
        if (auto *old = find_costume_parts(ch.name,co.name,true))
            suit.textures = old->textures;
        next.push_back(std::move(suit));
    }
}
void parts_scan(const std::string &root, const std::vector<Character> &tree) {
    std::vector<CostumeParts> next;
    for (const Character &ch : tree)
        for (const Costume &co : ch.costumes) {
            scan_bikini(root, ch, co, next);
            CostumeParts c;
            c.folder = root + "\\" + ch.name + "\\" + co.name + "\\_parts";
            std::vector<uint8_t> ini;
            if (!read_file(c.folder + "\\parts.ini", ini))
                continue;
            c.character = ch.name, c.costume = co.name;
            std::string section = parts_section(ch.name, co.name);
            for (const PartDef &def : parts_shown(parts_parse(std::string(ini.begin(), ini.end())))) {
                Part p;
                p.def = def, p.group = def.textures.empty();
                memcpy(p.rgb, def.colour, sizeof p.rgb);
                char text[64];
                GetPrivateProfileStringA(section.c_str(), def.name.c_str(), "", text, sizeof text, iniPath);
                if (!*text && !def.group.empty()) // no row of its own: as its group is
                    GetPrivateProfileStringA(section.c_str(), def.group.c_str(), "", text, sizeof text, iniPath);
                part_state_parse(text, p.on, p.rgb, &p.opacity);
                c.parts.push_back(p);
                for (const PartTexture &pt : def.textures) {
                    TextureJob *job = nullptr;
                    for (TextureJob &t : c.textures)
                        if (!_stricmp(t.path.c_str(), pt.path.c_str()))
                            job = &t;
                    if (!job) {
                        c.textures.push_back(TextureJob{pt.path, {}, nullptr, "", "", kNoFailure});
                        job = &c.textures.back();
                    }
                    job->uses.push_back(PartUse{c.parts.size() - 1, pt.mask, pt.label});
                }
            }
            if (c.parts.empty())
                continue;
            for (CostumeParts &old : costumes) // keep what is on the textures across a rescan
                if (parts_key(old) == parts_key(c)) {
                    for (TextureJob &t : c.textures)
                        for (const TextureJob &was : old.textures)
                            if (!_stricmp(t.path.c_str(), was.path.c_str()))
                                t.seen = was.seen, t.painted = was.painted, t.wanted = was.wanted;
                    c.masks.swap(old.masks);
                    c.plainCopies.swap(old.plainCopies); // what is on Plain's copies (a rescan made them look fresh: never put back)
                }
            next.push_back(c);
        }
    costumes.swap(next);
}
// The names of the costume's parts that use a texture, for the Tint list ("Skin, top"); empty when none.
std::string parts_of_texture(const std::string &character, const std::string &costume, const std::string &texture) {
    std::string out;
    for (bool swim : {false, true})
    if (CostumeParts *c = find_costume_parts(character, costume, swim))
        for (const Part &p : c->parts)
            for (const PartTexture &t : p.def.textures)
                if (!_stricmp(t.path.c_str(), texture.c_str()) && out.find(p.def.name) == std::string::npos)
                    out += (out.empty() ? "" : ", ") + p.def.name;
    if (!out.empty())
        out[0] = (char)toupper((unsigned char)out[0]);
    return out;
}
bool parts_owns(const std::string &character, const std::string &costume, const std::string &texture) {
    auto has = [&](const CostumeParts *c) {
        if (c && parts_apply(*c))
            for (const TextureJob &t : c->textures)
                if (!_stricmp(t.path.c_str(), texture.c_str()))
                    return true;
        return false;
    };
    if (has(find_costume_parts(character, costume, true)))
        return true;
    return has(find_costume_parts(character, costume));
}
void parts_invalidate() {
    for (CostumeParts &c : costumes) {
        for (TextureJob &t : c.textures)
            t.painted = kPaintUnknown, t.failed = kNoFailure;
        for (TextureJob &t : c.plainCopies)
            t.painted = kPaintUnknown, t.failed = kNoFailure;
    }
}

// ---- On the textures ----
static std::shared_ptr<const LabelMask> mask_of(CostumeParts &c, const std::string &file) {
    for (const auto &m : c.masks)
        if (m.first == file)
            return m.second;
    LabelMask mask;
    uint32_t head[3];
    if (stocking_gen::read_packed(c.folder + "\\" + file, 3, head, mask.labels) && head[1] && head[2] && mask.labels.size() == (size_t)head[1] * head[2])
        mask.width = (int)head[1], mask.height = (int)head[2];
    else
        mask.labels.clear();
    // <mask>.w.z beside it (same size): the feathered edge's weights; without it every labelled texel takes all
    std::string weights = file.size() > 2 && !_stricmp(file.c_str() + file.size() - 2, ".z") ? file.substr(0, file.size() - 2) + ".w.z" : "";
    if (mask.width && !weights.empty() &&
        !(stocking_gen::read_packed(c.folder + "\\" + weights, 3, head, mask.weights) && mask.weights.size() == mask.labels.size()))
        mask.weights.clear();
    auto loaded = mask.width ? std::make_shared<const LabelMask>(std::move(mask)) : nullptr;
    c.masks.emplace_back(file, loaded);
    return loaded;
}
std::vector<SkinPaint> parts_skin_paints(const std::string &character, const std::string &costume, const std::string &texture) {
    std::vector<SkinPaint> paints;
    if (auto *c = find_costume_parts(character, costume))
        for (const TextureJob &job : c->textures) {
            if (_stricmp(job.path.c_str(), texture.c_str())) {
                const auto aliases = texture_aliases(character, costume, job.path);
                if (std::none_of(aliases.begin(), aliases.end(), [&](const std::string &alias) {
                    return !_stricmp(alias.c_str(), texture.c_str());
                }))
                    continue;
            }
            for (const PartUse &u : job.uses) {
                const Part &p = c->parts[u.part];
                if (!skin_part(p) || !p.on || p.opacity <= 0)
                    continue;
                SkinPaint paint{mask_of(*c, u.mask), u.label, {}, 1};
                bool on = false;
                part_state_parse(part_state_format(true, p.rgb, p.opacity).c_str(), on, paint.rgb, &paint.opacity);
                paints.push_back(std::move(paint));
            }
        }
    return paints;
}
static void log_parts(const CostumeParts &c, const TextureJob &t, const char *what) {
    char line[512];
    snprintf(line, sizeof line, "Parts %s %s: %s", parts_key(c).c_str(), t.path.c_str(), what);
    log_line(line);
}
// Puts the texture's parts that are on (or, with none on, the texture as loaded) onto the live texture, every mip
// level, from the file the loaded archive holds. False with a reason.
static bool paint(CostumeParts &c, const Costume &co, TextureJob &t, bool paintSkin, std::string &reason) {
    std::vector<uint8_t> file;
    TexInfo info;
    std::string over = texture_source(t.path); // a stocking's map put over it: paint on that
    if (!over.empty() ? !stocking_gen::read_all(over, file) : !loaded_texture(co, t.path, file))
        return reason = over.empty() ? "the texture is in none of the costume's loaded archives" : "the file put over it cannot be read: " + over, false;
    if (c.swim && !_stricmp(t.path.c_str(), jill::cloth(c.costume).c_str()) && jill::fingerprint(file) != 0x62d10b31u)
        return reason = "unrecognized Bikini atlas", false;
    if (!tex_parse(file.data(), file.size(), info))
        return reason = "the texture file cannot be read", false;
    if (info.format != 0x31545844 && info.format != 0x35545844)
        return reason = "the texture is not DXT1 or DXT5", false;
    bool covered = stockings_hands_covered(t.path);
    uint8_t gloveRgb[3];
    const uint8_t *glove = stockings_glove_colour(c.character, c.costume, gloveRgb) ? gloveRgb : nullptr;
    std::vector<uint8_t> loaded; // a level as loaded (1/4 size: only a mean): each part's own brightness (part_gain)
    int sample = info.mips > 2 ? 2 : info.mips - 1, sw = std::max(1, info.width >> sample), sh = std::max(1, info.height >> sample);
    for (const PartUse &u : t.uses) {
        const Part &p = c.parts[u.part];
        if (skin_part(p) && !paintSkin)
            continue;
        bool on = p.on;
        float rgb[3] = {p.rgb[0], p.rgb[1], p.rgb[2]}, opacity = p.opacity;
        part_as_drawn(p.def.name, covered, glove, on, rgb, opacity);
        if (!on || opacity <= 0)
            continue;
        if (loaded.empty())
            decode_level(file.data() + info.offsets[sample], sw, sh, info.format == 0x31545844, loaded);
        std::shared_ptr<const LabelMask> mask;
        if (!u.mask.empty() && !(mask = mask_of(c, u.mask)))
            return reason = "the mask " + u.mask + " cannot be read", false;
        uint8_t to[3];
        part_target(rgb, info.scale, to);
        float gain = part_gain(part_light(loaded, sw, sh, mask.get(), u.label));
        int minSize = u.mask == "bikini" ? 8 : 1;
        recolour_tex(file, info, to, mask.get(), u.label, opacity, minSize, gain);
    }
    for (int level = 0; level < info.mips; level++)
        if (!put_level(t.path, level, info.format, info.width >> level, info.height >> level, file.data() + info.offsets[level], info.sizes[level])) {
            char text[96];
            snprintf(text, sizeof text, "the live texture does not take level %d (%dx%d) of the file", level, info.width >> level, info.height >> level);
            return reason = text, false;
        }
    return true;
}
// Brings one texture up to date: when it is loaded anew, or its wanted colours settle on something not painted yet,
// paints it from the file `co`'s loaded archives hold.
static void keep_job(CostumeParts &c, const Costume &co, TextureJob &t, bool original, bool apply) {
    IDirect3DTexture9 *now = game_texture(t.path);
    if (now != t.seen) { // not loaded, or loaded anew: the texture as its file has it
        t.seen = now, t.painted.clear(), t.failed = kNoFailure;
        if (!now)
            return;
    }
    if (!texture_ready(t.path)) // the loader still owns it: look again later, nothing decided yet
        return;
    // Painting is not instant: wait until the colour has stopped changing (the same at two checks in a row).
    unsigned serial = 0;
    // Stocking maps already contain the skin change under their fabric.
    bool paintSkin = texture_source(t.path, &serial).empty() && original;
    std::string want = apply ? wanted_key(c, t, paintSkin) : ""; // a mod's maps: as loaded
    if (!want.empty() && serial) // put over again (a stocking's map without the parts): paint again
        want += " #" + std::to_string(serial);
    bool due = part_paint_due(want, t.wanted, t.painted, t.failed);
    t.wanted = want;
    if (!due)
        return;
    std::string reason;
    if (paint(c, co, t, paintSkin, reason)) {
        t.painted = want;
        log_parts(c, t, want.empty() ? "original colours back" : want.c_str());
    } else {
        t.failed = want;
        log_parts(c, t, ("not painted: " + reason).c_str());
    }
}
void parts_frame(const std::vector<Character> &tree) {
    if (++frame % (panel ? 3u : kCheckEvery) || !live_ready())
        return;
    for (CostumeParts &c : costumes) {
        const Costume *co = nullptr, *plain = nullptr;
        for (const Character &ch : tree)
            if (ch.name == c.character)
                for (const Costume &candidate : ch.costumes) {
                    if (candidate.name == c.costume)
                        co = &candidate;
                    if (candidate.name == "Plain")
                        plain = &candidate;
                }
        if (!co)
            continue;
        // The same maps under other names (texture_copies): Plain wearing this costume (its renamed copies, its cutscene
        // face) and the costume's story/NPC bodies in figures and cutscenes, painted alike.
        std::vector<TextureJob> copies;
        bool original = parts_skin_original(*co), apply = parts_apply(c);
        for (TextureJob &t : c.textures) {
            if (owner_of(t.path) != &c)
                continue;
            keep_job(c, *co, t, original, apply);
            std::string look = plain ? plain_alias(c.character, c.costume, t.path) : "", scene = plain ? plain_scene_alias(c.character, c.costume, t.path) : "";
            for (const TextureCopy &alias : texture_copies(c.character, c.costume, t.path, look, scene, [](const std::string &p) { return owner_of(p) != nullptr; })) {
                auto was = std::find_if(c.plainCopies.begin(), c.plainCopies.end(), [&](const TextureJob &j) { return !_stricmp(j.path.c_str(), alias.path.c_str()); });
                TextureJob copy = was != c.plainCopies.end() ? *was : TextureJob{alias.path, {}, nullptr, "", "", kNoFailure};
                bool seen = copy.seen != nullptr;
                copy.uses = t.uses;
                keep_job(c, alias.plain ? *plain : *co, copy, original, apply); // Plain's: in Plain's loaded archive (the composed one)
                if (!seen && copy.seen)
                    log_line(("Parts " + parts_key(c) + " " + copy.path + ": in game, takes the parts of " + t.path + (alias.plain ? " (Plain)" : " (story/NPC body)")).c_str());
                copies.push_back(copy);
            }
        }
        c.plainCopies.swap(copies);
    }
}

// ---- Panel ----
static void save_part(const CostumeParts &c, Part &p) {
    p.dirty = false;
    std::string value = part_state_format(p.on, p.rgb, p.opacity);
    if (!WritePrivateProfileStringA(section_of(c).c_str(), p.def.name.c_str(), value.c_str(), iniPath))
        log_line("Could not save the part colour");
}
enum { kChangedOn = 1, kChangedColour = 2, kChangedOpacity = 4 };
// A part's switch, colour and opacity, after its label; puts what was changed on the part and says which.
static int part_controls(Part &p) {
    bool isOn = p.on;
    float shown[3] = {p.rgb[0], p.rgb[1], p.rgb[2]}, percent = p.opacity * 100;
    float slider = ImGui::CalcTextSize("100%").x + ImGui::GetStyle().FramePadding.x * 4;
    int changed = ImGui::Checkbox("##on", &isOn) ? kChangedOn : 0;
    flow(60 + slider + ImGui::GetStyle().ItemSpacing.x); // the colour and the slider beside it wrap together
    ImGui::SetNextItemWidth(-(slider + ImGui::GetStyle().ItemSpacing.x));
    changed |= ImGui::ColorEdit3("##colour", shown) ? kChangedColour : 0;
    flow(slider - 1); // the colour left exactly this much (less a pixel of rounding)
    ImGui::SetNextItemWidth(-FLT_MIN);
    changed |= ImGui::SliderFloat("##opacity", &percent, 0, 100, "%.0f%%", ImGuiSliderFlags_AlwaysClamp) ? kChangedOpacity : 0;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(tr("Opacity: 0%% keeps the original colors, 100%% shows the full recolor."));
    if (changed) {
        p.on = isOn, p.dirty = true;
        memcpy(p.rgb, shown, sizeof p.rgb);
        p.opacity = (int)(percent + 0.5f) / 100.0f; // whole percents, as the INI keeps them
    }
    return changed;
}
// Back to the texture as loaded: off, the default colour, full opacity, and no saved row.
static void reset_part(const CostumeParts &c, Part &p) {
    p.on = false, p.opacity = 1, p.dirty = false;
    memcpy(p.rgb, p.def.colour, sizeof p.rgb);
    if (c.swim)
        return save_part(c, p); // explicit off overrides the legacy shared color
    WritePrivateProfileStringA(section_of(c).c_str(), p.def.name.c_str(), nullptr, iniPath);
}
// The right-click menu of a row's label (the item just drawn); true when Reset was chosen.
static bool reset_menu() {
    bool reset = false;
    if (ImGui::BeginPopupContextItem("reset")) {
        reset = ImGui::MenuItem(tr("Reset"));
        ImGui::EndPopup();
    }
    return reset;
}
static void part_row(CostumeParts &c, Part &p) {
    ImGui::PushID(p.def.name.c_str());
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::Selectable(p.def.name.c_str(), false); // a label that takes a right click
    if (reset_menu())
        reset_part(c, p);
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
    part_controls(p);
    if (p.dirty && !ImGui::IsAnyMouseDown()) // a drag ended, a picker closed: save once
        save_part(c, p);
    ImGui::PopID();
}
// A group: a row that folds its members away. Its switch, colour or opacity goes to every member, only the value
// that was changed: each member keeps the rest and is saved on its own row.
static void group_rows(CostumeParts &c, Part &g) {
    ImGui::PushID(g.def.name.c_str());
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    bool open = open_section(g.def.name.c_str());
    if (reset_menu()) { // the group and every member
        reset_part(c, g);
        for (Part &m : c.parts)
            if (m.def.group == g.def.name)
                reset_part(c, m);
    }
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
    int changed = part_controls(g);
    for (Part &m : c.parts)
        if (m.def.group == g.def.name && changed) {
            if (changed & kChangedOn)
                m.on = g.on;
            if (changed & kChangedColour)
                memcpy(m.rgb, g.rgb, sizeof m.rgb);
            if (changed & kChangedOpacity)
                m.opacity = g.opacity;
            m.dirty = true;
        }
    if (g.dirty && !ImGui::IsAnyMouseDown())
        save_part(c, g);
    if (open) {
        for (Part &m : c.parts)
            if (m.def.group == g.def.name)
                part_row(c, m);
        ImGui::TreePop();
    }
    for (Part &m : c.parts) // members of a folded group still save what the group gave them
        if (m.def.group == g.def.name && m.dirty && !ImGui::IsAnyMouseDown())
            save_part(c, m);
    ImGui::PopID();
}
// The Bikini's colours on the other slot wearing it (one INI section): what the panel shows there.
static void sync_bikini(const CostumeParts &from) {
    for (CostumeParts &to : costumes)
        if (to.swim && &to != &from && to.character == from.character)
            for (Part &p : to.parts)
                for (const Part &q : from.parts)
                    if (p.def.name == q.def.name)
                        p.on = q.on, p.opacity = q.opacity, memcpy(p.rgb, q.rgb, sizeof p.rgb);
}
static void parts_tree(CostumeParts &c, const char *title, bool original) {
    ImGui::PushID(title);
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    int on = 0;
    for (const Part &p : c.parts)
        on += p.on && !p.group && (original || !skin_part(p));
    char label[64];
    snprintf(label, sizeof label, "%s (%d)###parts", tr(title), on);
    bool open = open_section(label);
    ImGui::TableNextColumn();
    if (open) {
        ImGui::TextDisabled("%s", tr("Recolored on the texture; right-click a name to reset it."));
        flow(button_width(tr("Reset all")));
        if (ImGui::SmallButton(tr("Reset all"))) {
            if (c.swim)
                for (Part &p : c.parts)
                    reset_part(c, p);
            else
            {
                for (Part &p : c.parts)
                    p.on = false, p.opacity = 1, p.dirty = false, memcpy(p.rgb, p.def.colour, sizeof p.rgb);
                WritePrivateProfileStringA(section_of(c).c_str(), nullptr, nullptr, iniPath);
            }
        }
        for (Part &p : c.parts) {
            if ((p.def.name == "skin" || skin_part(p)) && !original)
                continue;
            bool grouped = false; // a member is drawn under its group
            for (const Part &g : c.parts)
                grouped = grouped || (g.group && g.def.name == p.def.group);
            if (p.group)
                group_rows(c, p);
            else if (!grouped)
                part_row(c, p);
        }
        ImGui::TreePop();
    }
    ImGui::PopID();
}
std::string parts_suit_section(const Character &ch, const Costume &co) {
    const CostumeParts *suit = co.shuffle || co.variants[co.selected].bikini ? find_costume_parts(ch.name, co.name, true) : nullptr;
    return suit ? section_of(*suit) : "";
}
// While shuffling: the archive last read for the costume (played or on the select screen) is the Bikini's.
static bool wears_bikini(const Character &ch, const Costume &co) {
    return std::any_of(co.variants.begin(), co.variants.end(), [&](const Variant &v) {
        return v.bikini && loaded_archive(co, variant_dir(costumeRoot, ch.name, co.name, v) + "\\", true);
    });
}
void parts_draw(const Character &ch, const Costume &co) {
    bool bikini = !co.shuffle && co.variants[co.selected].bikini;
    if (CostumeParts *suit = find_costume_parts(ch.name, co.name, true); suit && (bikini || (co.shuffle && wears_bikini(ch, co)))) {
        parts_tree(*suit, "Bikini parts", false);
        sync_bikini(*suit);
    }
    if (bikini)
        return;
    CostumeParts *c = find_costume_parts(ch.name, co.name);
    if (!c)
        return;
    if (!co.shuffle && _stricmp(co.variants[co.selected].name.c_str(), "original")) { // a mod: its maps are not split
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", tr("Parts"));
        ImGui::TableNextColumn();
        ImGui::TextWrapped("%s", tr("Original costume only. Use Repaint for this mod (whole textures)."));
        return;
    }
    parts_tree(*c, "Parts", parts_skin_original(co));
}
