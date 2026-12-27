// Tints: for every costume, an RGB multiplier over the colour scale of any texture of its current archives, set from
// the panel and kept on the live texture. The baseline (the scale as the file loads it) is read again whenever the
// game shows another texture object for the name, or a scale this did not write (put_texture keeps the object when
// the size is the same): a variant's own scale or the custom layer's generated maps stay the base the tint works on.
#include <algorithm>
#include <cfloat>
#include <cstring>
#include "imgui.h"
#include "lang.h"
#include "ui_flow.h"
#include "mod.h"
#include "tints.h"
#include "tint_paint.h"
#include "names.h"

static const char *const kNoFailure = "\x01"; // not a paint key: "" is one (the file's texels)
struct Tint {
    std::string texture;               // the game's texture name, as the archive lists it
    float rgb[3] = {1, 1, 1};
    float colour[3] = {1, 1, 1}, brightness = 1, opacity = 1;
    IDirect3DTexture9 *seen = nullptr; // the live texture the baseline came from
    float base[4] = {1, 1, 1, 1};      // the scale as loaded
    float written[4] = {};             // what was last written, while `applied`
    bool applied = false, pendingLog = false, dirty = false;
    bool paint = false;                // repaint the texels (tint_paint.h), not only the scale
    std::string painted, asked, failed = kNoFailure; // paint keys: on the texels ("" = the file's), at the last check, last failed
};
struct CostumeTints {
    std::string character, costume;
    std::vector<Tint> tints;
    std::vector<Tint> plainCopies; // the tints on the renamed copies in the character's Plain archive while Plain wears this costume
    std::vector<std::string> files, textures, names; // the panel's list: the costume's current archives and their textures
    int chosen = 0;                                  // index into textures
    bool tintNext = false;                           // tint mode picked for the chosen texture before it has an entry
    std::string ownTexture;                          // the texture `own` was read for (own_colour)
    float own[3] = {1, 1, 1};
    bool ownRead = false;
};
static std::vector<CostumeTints> costumes;              // render thread
static std::vector<std::pair<Slot, std::string>> gameFiles; // the game's own costume archives: slot and file name
static unsigned frame;
static const unsigned kCheckEvery = 15;
struct Unpaint { std::string character, costume, texture; };
static std::vector<Unpaint> unpaint; // repainted maps whose tint went: the file's texels go back

static std::string tints_key(const CostumeTints &c) { return c.character + "/" + c.costume; }
static Tint *find_tint(CostumeTints &c, const std::string &texture) {
    for (Tint &t : c.tints)
        if (!_stricmp(t.texture.c_str(), texture.c_str()))
            return &t;
    return nullptr;
}
// The costume whose tint a texture follows: of those with an entry for it, the one whose archive the game read last
// (the first when none was). Costumes share maps (pl1400 draws pl1000's); two writers for one texture would each take
// the other's result as the baseline.
static CostumeTints *owner_of(const std::string &texture) {
    CostumeTints *owner = nullptr;
    int newest = -2;
    for (CostumeTints &c : costumes)
        if (find_tint(c, texture)) {
            int order = load_order("pl" + lower(c.costume) + ".arc");
            if (order > newest)
                owner = &c, newest = order;
        }
    return owner;
}

void tints_init() {
    for (const std::string &file : game_costume_files()) {
        Slot slot;
        if (costume_slot(file, slot))
            gameFiles.emplace_back(slot, lower(file));
    }
}
static void load_tints(CostumeTints &c) {
    static char buffer[32768];
    DWORD n = GetPrivateProfileSectionA(tint_section(c.character, c.costume).c_str(), buffer, sizeof buffer, iniPath);
    for (const char *line = buffer; line < buffer + n && *line; line += strlen(line) + 1) {
        std::string key, value;
        Tint t;
        if (!ini_pair(line, key, value) || !tint_controls_parse(value, t.colour, t.brightness, t.rgb, &t.opacity, &t.paint))
            continue;
        t.texture = key;
        c.tints.push_back(t);
    }
}
void tints_scan(const std::vector<Character> &tree) {
    std::vector<CostumeTints> next;
    for (const Character &ch : tree)
        for (const Costume &co : ch.costumes) {
            CostumeTints c;
            c.character = ch.name, c.costume = co.name;
            load_tints(c);
            for (CostumeTints &old : costumes) // keep what is on the textures and in the panel across a rescan
                if (tints_key(old) == tints_key(c)) {
                    c.files = old.files, c.textures = old.textures, c.names = old.names, c.chosen = old.chosen, c.plainCopies = old.plainCopies;
                    for (Tint &t : c.tints)
                        if (const Tint *was = find_tint(old, t.texture))
                            t.seen = was->seen, t.applied = was->applied, memcpy(t.base, was->base, sizeof t.base), memcpy(t.written, was->written, sizeof t.written),
                            t.painted = was->painted, t.asked = was->asked;
                    for (const Tint &was : old.tints) // gone from the INI (a preset): its texels back
                        if (!was.painted.empty() && !find_tint(c, was.texture))
                            unpaint.push_back({c.character, c.costume, was.texture});
                }
            next.push_back(c);
        }
    costumes.swap(next);
}

// ---- On the textures ----
static void log_tint(const CostumeTints &c, const Tint &t, const float *scale) {
    char line[400];
    if (scale)
        snprintf(line, sizeof line, "Tint %s %s = %s -> scale %.3f %.3f %.3f", tints_key(c).c_str(), t.texture.c_str(), tint_format(t.rgb).c_str(), scale[0], scale[1], scale[2]);
    else
        snprintf(line, sizeof line, "Tint %s %s reset", tints_key(c).c_str(), t.texture.c_str());
    log_line(line);
}
// Whether repaint may write a map's texels: not when Parts or a stocking's map already do (one writer).
static bool paintable(const CostumeTints &c, const std::string &texture) {
    return !parts_owns(c.character, c.costume, texture) && texture_source(texture).empty();
}
// Puts the file's texels, repainted when `paint`, on the live texture; false with a reason.
static bool put_texels(const Costume &co, const std::string &texture, const Tint *paint, std::string &reason) {
    std::vector<uint8_t> file;
    TexInfo info;
    if (!loaded_texture(co, texture, file))
        return reason = "the texture is in none of the costume's loaded archives", false;
    if (!tex_parse(file.data(), file.size(), info))
        return reason = "the texture file cannot be read", false;
    if (paint && !paint_tex(file, info, paint->colour, paint->opacity))
        return reason = "the texture is not DXT1 or DXT5", false;
    for (int level = 0; level < info.mips; level++)
        if (!put_level(texture, level, info.format, info.width >> level, info.height >> level, file.data() + info.offsets[level], info.sizes[level]))
            return reason = "the live texture does not take level " + std::to_string(level), false;
    return true;
}
// Brings the texels up to date with the repaint once the colour has settled (the same at two checks in a row).
static void keep_paint(const CostumeTints &c, Tint &t, const Costume &co) {
    char key[96] = "";
    if (t.paint && paintable(c, t.texture))
        snprintf(key, sizeof key, "%.4f %.4f %.4f %.3f", t.colour[0], t.colour[1], t.colour[2], t.opacity);
    bool settled = t.asked == key;
    t.asked = key;
    if (t.painted == key || !settled || t.failed == key || !texture_ready(t.texture))
        return;
    std::string reason;
    if (put_texels(co, t.texture, *key ? &t : nullptr, reason)) {
        t.painted = key, t.failed = kNoFailure;
        log_line(("Tint " + tints_key(c) + " " + t.texture + (*key ? ": repainted " + std::string(key) : ": texels as loaded")).c_str());
    } else {
        t.failed = key;
        log_line(("Tint " + tints_key(c) + " " + t.texture + ": not repainted: " + reason).c_str());
    }
}
// `co`: the costume whose loaded archives hold the map, for repaint; null for the renamed copies (scale only).
// ponytail: copies (Plain, story bodies) of a repainted map get the multiplier, not the repaint.
static void keep_tint(const CostumeTints &c, Tint &t, const Costume *co = nullptr) {
    IDirect3DTexture9 *now = game_texture(t.texture);
    float scale[4];
    if (!now || !texture_scale(t.texture, nullptr, scale)) {
        t.seen = nullptr, t.applied = false, t.painted.clear(); // not loaded
        return;
    }
    if (now != t.seen || !t.applied || memcmp(scale, t.written, sizeof scale)) {
        if (now != t.seen)
            t.painted.clear(), t.failed = kNoFailure; // a new object: the file's texels
        memcpy(t.base, scale, sizeof t.base); // loaded anew: the file's scale
        t.seen = now, t.applied = false;
    }
    if (co)
        keep_paint(c, t, *co);
    float want[4];
    if (!t.painted.empty() && t.painted != kPaintUnknown) // stored as shown: the scale is the brightness alone
        want[0] = want[1] = want[2] = t.brightness, want[3] = t.base[3];
    else
        tint_apply(t.base, t.rgb, want);
    if (memcmp(scale, want, sizeof want)) {
        texture_scale(t.texture, want, scale);
        memcpy(t.written, want, sizeof t.written);
        t.applied = true, t.pendingLog = true;
    } else if (t.pendingLog) { // the value stopped changing (a drag ended): one line for it
        log_tint(c, t, t.written);
        t.pendingLog = false;
    }
}
// A texture just chosen in the panel blinks (its colour scale alternates with a bright magenta) so its place on the
// costume shows, until a colour is changed, another texture is chosen or kBlinkMs pass; then its scale is put back.
static struct Blink {
    std::string texture;
    float base[4] = {};
    DWORD start = 0;
    bool lit = false;
} blink;
static const DWORD kBlinkMs = 8000;
static void stop_blink() {
    float now[4];
    if (!blink.texture.empty() && blink.lit)
        texture_scale(blink.texture, blink.base, now);
    blink.texture.clear(), blink.lit = false;
}
static void start_blink(const std::string &texture) {
    stop_blink();
    if (live_ready() && texture_scale(texture, nullptr, blink.base))
        blink.texture = texture, blink.start = GetTickCount();
}
static void keep_blink() {
    if (blink.texture.empty())
        return;
    if (GetTickCount() - blink.start > kBlinkMs)
        return stop_blink();
    const float *b = blink.base;
    float lit[4] = {std::fmax(b[0] * 3, 1.5f), b[1] * 0.3f, std::fmax(b[2] * 3, 1.5f), b[3]}, now[4];
    blink.lit = !blink.lit;
    if (!texture_scale(blink.texture, blink.lit ? lit : blink.base, now))
        blink.texture.clear(), blink.lit = false; // gone (a scene load)
}
// The same maps under other names (texture_copies): Plain wearing this costume (its renamed copies, its cutscene face)
// and the costume's story/NPC bodies; a copy whose tint is gone, or that is no longer one, gets its loaded scale back.
static void keep_plain_copies(CostumeTints &c) {
    std::vector<Tint> next;
    for (const Tint &t : c.tints) {
        if (owner_of(t.texture) != &c)
            continue;
        std::string look = plain_alias(c.character, c.costume, t.texture), scene = plain_scene_alias(c.character, c.costume, t.texture);
        for (const TextureCopy &alias : texture_copies(c.character, c.costume, t.texture, look, scene, [&](const std::string &p) { return find_tint(c, p) != nullptr; })) {
            auto was = std::find_if(next.begin(), next.end(), [&](const Tint &m) { return !_stricmp(m.texture.c_str(), alias.path.c_str()); });
            if (was != next.end())
                continue; // two tinted textures with one copy: the first wins
            auto old = std::find_if(c.plainCopies.begin(), c.plainCopies.end(), [&](const Tint &m) { return !_stricmp(m.texture.c_str(), alias.path.c_str()); });
            Tint copy = old != c.plainCopies.end() ? *old : Tint();
            copy.texture = alias.path, memcpy(copy.rgb, t.rgb, sizeof copy.rgb);
            keep_tint(c, copy);
            next.push_back(copy);
        }
    }
    for (const Tint &m : c.plainCopies) {
        float now[4];
        bool kept = std::any_of(next.begin(), next.end(), [&](const Tint &n) { return !_stricmp(n.texture.c_str(), m.texture.c_str()); });
        if (!kept && m.applied && game_texture(m.texture) == m.seen && texture_scale(m.texture, nullptr, now) && !memcmp(now, m.written, sizeof now))
            texture_scale(m.texture, m.base, now);
    }
    c.plainCopies.swap(next);
}
static const Costume *costume_of(const std::vector<Character> &tree, const std::string &character, const std::string &costume) {
    for (const Character &ch : tree)
        if (ch.name == character)
            for (const Costume &co : ch.costumes)
                if (co.name == costume)
                    return &co;
    return nullptr;
}
void tints_frame(const std::vector<Character> &tree) {
    if (++frame % (panel ? 3u : kCheckEvery) || !live_ready())
        return;
    keep_blink();
    std::vector<Unpaint> later;
    for (const Unpaint &u : unpaint) { // before the tints: a map tinted again paints over the file's texels
        const Costume *co = costume_of(tree, u.character, u.costume);
        std::string reason;
        if (co && game_texture(u.texture) && !texture_ready(u.texture))
            later.push_back(u); // the loader still owns it
        else if (co && game_texture(u.texture) && !put_texels(*co, u.texture, nullptr, reason))
            log_line(("Tint " + u.character + "/" + u.costume + " " + u.texture + ": texels not put back: " + reason).c_str());
    }
    unpaint.swap(later);
    for (CostumeTints &c : costumes) {
        const Costume *co = costume_of(tree, c.character, c.costume);
        for (Tint &t : c.tints)
            if (owner_of(t.texture) == &c && t.texture != blink.texture) // one writer: the blink while it runs
                keep_tint(c, t, co);
        keep_plain_copies(c);
    }
}
// Puts the loaded scale back and forgets the tint.
static void reset_tint(CostumeTints &c, size_t index) {
    Tint &t = c.tints[index];
    float now[4];
    if (t.applied && game_texture(t.texture) == t.seen && texture_scale(t.texture, nullptr, now) && !memcmp(now, t.written, sizeof now))
        texture_scale(t.texture, t.base, now);
    if (!t.painted.empty())
        unpaint.push_back({c.character, c.costume, t.texture});
    log_tint(c, t, nullptr);
    WritePrivateProfileStringA(tint_section(c.character, c.costume).c_str(), t.texture.c_str(), nullptr, iniPath);
    c.tints.erase(c.tints.begin() + index);
}
static void save_tint(const CostumeTints &c, const Tint &t) {
    if (!WritePrivateProfileStringA(tint_section(c.character, c.costume).c_str(), t.texture.c_str(), tint_controls_format(t.colour, t.brightness, t.opacity, t.paint).c_str(), iniPath))
        log_line("Could not save the tint");
}

// ---- The texture list ----
// The colour maps in an archive: what its models' materials draw as diffuse (diffuse_textures), else (no model read)
// its textures named as the game names them (tint_texture).
// ponytail: reads the whole archive on the render thread, once per change of the costume's files; move to a worker if it stalls.
static std::vector<std::string> arc_textures(const std::string &file) {
    std::vector<std::string> textures, drawn, out;
    std::vector<uint8_t> archive, model;
    if (!read_file(file, archive))
        return out;
    for (const ArcEntry &e : arc_entries(archive.data(), archive.size())) {
        if (e.type == kTexType)
            textures.push_back(e.path);
        else if (e.type == kModelType && zlib_inflate(archive.data() + e.offset, e.packed, e.size, model))
            for (const std::string &t : diffuse_textures(model))
                drawn.push_back(t);
    }
    for (const std::string &t : textures)
        if (drawn.empty() ? tint_texture(t) : std::any_of(drawn.begin(), drawn.end(), [&](const std::string &d) { return !_stricmp(d.c_str(), t.c_str()); }))
            out.push_back(t);
    return out;
}
// The archives the game opens for the costume now: the selected variant's files, else the game's own.
static std::vector<std::string> costume_files(const Character &ch, const Costume &co) {
    std::vector<std::string> keys = costume_keys(co);
    for (const auto &g : gameFiles)
        if (lower(g.first.character) == lower(ch.name) && lower(g.first.costume) == lower(co.name) && std::find(keys.begin(), keys.end(), lower(g.second)) == keys.end())
            keys.push_back(lower(g.second));
    std::vector<std::string> files;
    for (const std::string &key : keys) {
        std::string target = redirect_target(key);
        files.push_back(target.empty() ? game_archive(key) : target);
    }
    return files;
}
static void refresh_list(CostumeTints &c, const Character &ch, const Costume &co) {
    std::vector<std::string> files = costume_files(ch, co);
    if (files == c.files && !c.files.empty())
        return;
    std::string was = c.chosen < (int)c.textures.size() ? c.textures[c.chosen] : "";
    c.files = files, c.textures.clear(), c.names.clear(), c.chosen = 0, c.ownTexture.clear(); // another variant: its own colours
    for (const std::string &file : files)
        for (const std::string &texture : arc_textures(file))
            if (std::find(c.textures.begin(), c.textures.end(), texture) == c.textures.end())
                c.textures.push_back(texture);
    for (const Tint &t : c.tints) // a map tinted before stays listed, so it can be reset
        if (std::none_of(c.textures.begin(), c.textures.end(), [&](const std::string &x) { return !_stricmp(x.c_str(), t.texture.c_str()); }))
            c.textures.push_back(t.texture);
    std::sort(c.textures.begin(), c.textures.end());
    for (size_t i = 0; i < c.textures.size(); i++) { // names the panel shows: the parts that use it, its words, or a number
        std::string name = texture_label(parts_of_texture(ch.name, co.name, c.textures[i]), c.textures[i], i);
        std::string unique = name;
        for (int k = 2; std::find(c.names.begin(), c.names.end(), unique) != c.names.end(); k++)
            unique = name + " " + std::to_string(k);
        c.names.push_back(unique);
        if (c.textures[i] == was)
            c.chosen = (int)i;
    }
}

// ---- Panel ----
// The texture's own colour as it shows now (paint_own_colour), read once per texture; false when it cannot be read.
static bool own_colour(CostumeTints &c, const Costume &co, const std::string &texture, float out[3]) {
    if (c.ownTexture != texture) {
        std::vector<uint8_t> file;
        TexInfo info;
        c.ownTexture = texture;
        c.ownRead = loaded_texture(co, texture, file) && tex_parse(file.data(), file.size(), info) && paint_own_colour(file, info, c.own);
    }
    if (c.ownRead)
        memcpy(out, c.own, sizeof c.own);
    return c.ownRead;
}
static void field(const char *label) { // a row of the panel's table: the field's name, then room for its control
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
}
void tints_draw(const Character &ch, const Costume &co) {
    CostumeTints *c = nullptr;
    for (CostumeTints &candidate : costumes)
        if (candidate.character == ch.name && candidate.costume == co.name)
            c = &candidate;
    if (!c)
        return;
    ImGui::PushID("tints");
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    char label[64];
    snprintf(label, sizeof label, tr("Repaint (%d)###tint"), (int)c->tints.size()); // the panel's name; INI and log keep "Tint"
    bool open = open_section(label);
    ImGui::TableNextColumn();
    if (open) {
        refresh_list(*c, ch, co);
        if (c->textures.empty())
            ImGui::TextDisabled(tr("No archive of this costume could be read."));
        else
            ImGui::TextDisabled(tr("Repaint paints the texture itself in any color; tint multiplies its colors. 0%% opacity keeps the original."));
    }
    if (open && !c->textures.empty()) {
        field(tr("texture"));
        std::string shown = c->names[c->chosen] + (find_tint(*c, c->textures[c->chosen]) ? " *" : "");
        tall_list();
        if (ImGui::BeginCombo("##texture", shown.c_str())) {
            for (int pass = 0; pass < 2; pass++) { // the textures tinted (*) first, then the rest
                if (pass == 1 && !c->tints.empty())
                    ImGui::Separator();
                for (int i = 0; i < (int)c->textures.size(); i++) {
                    bool tinted = find_tint(*c, c->textures[i]) != nullptr;
                    if (tinted != (pass == 0))
                        continue;
                    std::string item = c->names[i] + (tinted ? " *" : "");
                    ImGui::PushID(i);
                    if (ImGui::Selectable(item.c_str(), i == c->chosen))
                        c->chosen = i, c->tintNext = false, start_blink(c->textures[i]); // show where it is
                    ImGui::PopID();
                }
            }
            ImGui::EndCombo();
        }
        const std::string &texture = c->textures[c->chosen];
        Tint *t = find_tint(*c, texture);
        CostumeTints *owner = owner_of(texture);
        if (owner && owner != c) {
            field(tr("color"));
            ImGui::TextDisabled(tr("Set under %s."), tr(costume_label(owner->costume).c_str()));
        } else {
            // Mode: repaint (the default) or tint; repaint only where neither Parts nor stockings write the texture.
            field(tr("mode"));
            bool canPaint=paintable(*c, texture), paint=t ? t->paint : canPaint && !c->tintNext;
            ImGui::BeginDisabled(!canPaint && !paint);
            bool modeChanged=ImGui::RadioButton(tr("repaint"),paint) && !paint;
            ImGui::EndDisabled();
            ImGui::SameLine();
            bool toTint=ImGui::RadioButton(tr("tint"),!paint) && paint;
            modeChanged=modeChanged || toTint;
            if (modeChanged)
                paint=!paint, c->tintNext=!paint;
            if (!canPaint) {
                ImGui::SameLine();
                ImGui::TextDisabled(tr("(Parts paint this texture)"));
            }
            field(tr("color"));
            float rgb[3] = {1, 1, 1};
            if (t)
                memcpy(rgb, t->rgb, sizeof rgb);
            float button = ImGui::CalcTextSize(tr("Reset")).x + ImGui::GetStyle().FramePadding.x * 2 + ImGui::GetStyle().ItemSpacing.x;
            ImGui::SetNextItemWidth(-button);
            float colour[3] = {1, 1, 1}, brightness = 1, percent = 100;
            if(t) memcpy(colour,t->colour,sizeof colour), brightness=t->brightness, percent=t->opacity*100;
            else if(paint) own_colour(*c, co, texture, colour); // not repainted: its own colour, so any pick (white too) is a change
            bool changed=ImGui::ColorEdit3("##colour",colour,ImGuiColorEditFlags_DisplayHex);
            if(changed && brightness==0) brightness=1;
            flow(button_width(tr("Reset")));
            ImGui::BeginDisabled(!t);
            bool reset=ImGui::Button(tr("Reset"));
            ImGui::EndDisabled();
            field(tr("brightness"));
            changed=ImGui::SliderFloat("##brightness",&brightness,0,kTintMax,"%.2fx",ImGuiSliderFlags_AlwaysClamp) || changed;
            field(tr("opacity"));
            changed=ImGui::SliderFloat("##opacity",&percent,0,100,"%.0f%%",ImGuiSliderFlags_AlwaysClamp) || changed;
            changed=(modeChanged && t) || changed; // a mode alone does not start a texture's entry
            if (changed || reset)
                stop_blink();
            if (changed) {
                brightness=std::isfinite(brightness)?tint_clamp(brightness):1;
                float opacity=std::isfinite(percent)?(int)(percent+0.5f)/100.0f:1;
                opacity=opacity<0?0:opacity>1?1:opacity;
                tint_from_colour(colour,brightness,rgb,opacity);
                if (!t) {
                    Tint fresh;
                    fresh.texture = texture;
                    c->tints.push_back(fresh);
                    t = &c->tints.back();
                }
                memcpy(t->rgb, rgb, sizeof rgb);
                memcpy(t->colour,colour,sizeof colour);
                t->brightness=brightness;
                t->opacity=opacity;
                t->paint=paint;
                t->dirty=true;
            }
            bool done=t && t->dirty && !ImGui::IsAnyMouseDown();
            if (t && reset)
                reset_tint(*c, t - c->tints.data());
            else if (t && done) {
                save_tint(*c, *t);
                t->dirty=false;
            }
        }
    }
    if (open)
        ImGui::TreePop();
    ImGui::PopID();
}

// The live textures took their files' texels again (a live swap of the costume's archives): repaint what is repainted.
void tints_invalidate() {
    for (CostumeTints &c : costumes)
        for (Tint &t : c.tints)
            if (!t.painted.empty())
                t.painted = kPaintUnknown, t.failed = kNoFailure;
}

void tints_restore_for(const Character& ch,const Costume& co) {
    for(auto& c:costumes) if(c.character==ch.name && c.costume==co.name) for(auto& t:c.tints) {
        float now[4];
        if(t.applied && game_texture(t.texture)==t.seen && texture_scale(t.texture,nullptr,now) && !memcmp(now,t.written,sizeof now))
            texture_scale(t.texture,t.base,now);
        if(!t.painted.empty()) unpaint.push_back({c.character,c.costume,t.texture});
        t.seen=nullptr;t.applied=false;t.painted.clear();
    }
}
