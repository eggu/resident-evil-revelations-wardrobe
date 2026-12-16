// Figures that follow the costumes. Most figures of the figure viewer hold only a pose and take their model from the
// costume's archive, so a costume variant shows on them by itself. A few (Sheva's secret figure, fig44.arc) carry a
// model and textures of their own. For those, the open of the figure archive is redirected to an archive made here:
// the figure's own data with the model and textures of a costume's selected variant put in (figure_compose in arc.h).
// The panel also lets such a figure show another costume of its character in its place; the pose stays the figure's,
// so that is a best-effort view. Every figure archive may also be served with its lights dimmed (figure_light.h): the
// viewer lights figures brighter than the game lights the same costume, and each light (by its name, which figures
// share) may have its own strength and colour. The shown figure may also borrow another figure's pose for the session
// (a figure's pose is its LMT, id\figdata\figNN\figNN; player skeletons share their joint ids), kept per figure, and its
// props and/or stand and backdrop may be hidden, and it may stand higher or lower on its stand (a borrowed pose can sink
// its feet into it). Lights can be saved as named presets, a costume may wear another
// preset while a figure shows it, and the shown figure's costume is a click away in the Wardrobe tab. The Figure tab of
// the panel holds all of it.
#include <algorithm>
#include <cstdio>
#include <map>
#include "imgui.h"
#include "figures_state.h"
#include "presets.h"
#include "names.h"
#include "npc_compose.h"
#include "ui_flow.h"

struct GameArchive { // a player costume archive of the game
    std::string key, file, character, costume, model; // model: its main model's name
};
struct Figure {
    std::string key, model, character, costume; // costume: the one whose model the figure carries
    std::string choice;                         // the costume to show; the figure's own by default
    // A figure without a model of its own (Jill's and Wesker's): the archives its actor's model `model` comes from (the
    // costume's gameplay archive, or a story/NPC body's uEm archive: npc), composed with the chosen costume while the
    // figure opens (npc_compose.h). Its choice is empty for the model as the game has it.
    std::vector<std::string> slots;
    bool npc = false;
};
// ponytail: the reviewed characters only (local/jill-wesker-outfit-review.md); others' pose-only figures follow their
// costume's variant by themselves.
static const char *const kSlotCharacters[] = {"jill", "wesker"};
static DWORD openTick; // lock: when the figure archive last opened
static std::vector<GameArchive> archives;
static std::vector<Figure> figures; // lock
CRITICAL_SECTION lock;
static std::string archiveFolder, root;
volatile LONG brightness = 100; // percent of the figure lights; read on the loader thread
static std::string openFigure;         // lock: the figure archive last opened ("figNN"), and the percent its lights are at
static LONG openPercent = 100;         // lock
figure_light::Lights lightSettings;                      // lock: [Figure lights] in the INI, by light name
static std::map<std::string, std::vector<std::string>> lightNames; // lock: figure ("figNN") -> the lights it has
std::map<std::string, std::map<std::string, figure_light::Base>> lightBases; // lock: figure -> where each light is
std::map<std::string, uint32_t> litGroups; // lock: figure -> its characters' light groups
std::map<std::string, std::pair<figure_light::Lights, float>> madeWith; // lock: figure -> the lights and level its archive was made with
static std::map<std::string, std::string> poseFor;              // lock: figure -> "figNN:motion:frame" it borrows ([Figure poses])
static std::map<std::string, float> heightFor;                  // lock: figure -> how much higher it stands ([Figure heights])
static bool hideProps = false, hideScenery = false;             // lock: [Figures] HideProps, HideScenery (the floor)
struct PoseSource {
    std::string key, label, character, costume; // "figNN", who the character is (and with whom), as a costume
    uint32_t motion = 0;                        // the figure's LMT motion this character holds, at this frame
    float frame = 0;
    std::string id() const {
        char text[48];
        snprintf(text, sizeof text, "%s:%u:%g", key.c_str(), motion, frame);
        return text;
    }
};
bool lightsPending = false; // render thread: light settings changed since the figure was last made
static std::string jumpCharacter, jumpCostume; // render thread: the Wardrobe tab is asked to show this costume
static std::vector<PoseSource> poses; // render thread: the figures of player characters, found on first use
static std::map<std::string, std::pair<std::string, std::string>> npcFigures; // render thread: "figNN" -> the costume its NPC actor is

// The entry table of an archive file, without reading its data.
static std::vector<ArcEntry> table(const std::string &path) {
    std::vector<uint8_t> head(8);
    std::vector<ArcEntry> out;
    FILE *f = fopen(path.c_str(), "rb");
    if (!f)
        return out;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (fread(head.data(), 1, 8, f) == 8) {
        size_t count = head[6] | (head[7] << 8);
        head.resize(8 + count * 80);
        if (fread(head.data() + 8, 1, count * 80, f) == count * 80)
            out = arc_entries(head.data(), head.size(), (size_t)size);
    }
    fclose(f);
    return out;
}
// One entry of an archive file, unpacked: the first of `type` whose path ends with `suffix`.
static bool read_entry(const std::string &path, uint32_t type, const char *suffix, std::vector<uint8_t> &out) {
    size_t tail = strlen(suffix);
    for (const ArcEntry &e : table(path)) {
        if (e.type != type || e.path.size() < tail || e.path.compare(e.path.size() - tail, tail, suffix))
            continue;
        std::vector<uint8_t> packed(e.packed);
        FILE *f = fopen(path.c_str(), "rb");
        bool okay = f && !fseek(f, (long)e.offset, SEEK_SET) && fread(packed.data(), 1, packed.size(), f) == packed.size();
        if (f)
            fclose(f);
        return okay && zlib_inflate(packed.data(), packed.size(), e.size, out);
    }
    return false;
}
static std::string main_model(const std::string &path) {
    std::vector<ArcEntry> entries = table(path);
    const ArcEntry *model = arc_main_model(entries);
    return model ? model->path : "";
}

// Jill's and Wesker's figures without a model (fig04 story Jill, fig05 Lost in Nightmares Wesker, fig53, fig54): their
// actor's model and the archives it comes from, by the archives' main models.
static void find_slot_figures() {
    std::vector<std::pair<std::string, std::string>> npcArchives; // uEm*.arc: key, main model
    WIN32_FIND_DATAA d;
    HANDLE h = FindFirstFileA((archiveFolder + "uEm*.arc").c_str(), &d);
    if (h != INVALID_HANDLE_VALUE) {
        do
            npcArchives.emplace_back(lower(d.cFileName), main_model(archiveFolder + d.cFileName));
        while (FindNextFileA(h, &d));
        FindClose(h);
    }
    for (int n = 1; n <= 99; n++) {
        char key[12];
        snprintf(key, sizeof key, "fig%02d.arc", n);
        std::vector<uint8_t> scene;
        if (std::any_of(figures.begin(), figures.end(), [&](const Figure &f) { return f.key == key; }) || !main_model(archiveFolder + key).empty() ||
            !read_entry(archiveFolder + key, figure_light::kSchedulerType, "fig_main", scene))
            continue;
        for (const figure_light::Actor &a : figure_light::actors(scene)) {
            Figure fig{key, a.model, "", "", "", {}, false};
            for (const GameArchive &g : archives)
                if (!_stricmp(g.model.c_str(), a.model.c_str()))
                    fig.character = g.character, fig.costume = g.costume, fig.slots.push_back(g.key);
            if (fig.slots.empty() && npc_figure_costume(a.model, fig.character, fig.costume)) {
                fig.npc = true;
                for (const auto &e : npcArchives)
                    if (!_stricmp(e.second.c_str(), a.model.c_str()))
                        fig.slots.push_back(e.first);
            }
            if (fig.slots.empty() || std::none_of(std::begin(kSlotCharacters), std::end(kSlotCharacters), [&](const char *c) { return fig.character == c; }))
                continue;
            char text[128];
            GetPrivateProfileStringA("Figures", key, "", text, sizeof text, iniPath);
            fig.choice = text;
            std::string list;
            for (const std::string &s : fig.slots)
                list += " " + s;
            log_line(("Figure " + std::string(key, 5) + " [" + figure_name(key) + "] shows " + a.model + " (" + fig.character + "/" + fig.costume + (fig.npc ? ", story body" : "") +
                      ") from" + list + "; wears " + (fig.choice.empty() ? "it as the game has it" : fig.choice))
                         .c_str());
            figures.push_back(fig);
            break;
        }
    }
}

void figures_init(const std::string &gameArchives, const std::string &costumeRoot) {
    InitializeCriticalSection(&lock);
    archiveFolder = gameArchives, root = costumeRoot;
    WIN32_FIND_DATAA d;
    HANDLE h = FindFirstFileA((archiveFolder + "uPl*.arc").c_str(), &d);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            Slot slot;
            if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && costume_slot(d.cFileName, slot))
                archives.push_back(GameArchive{lower(d.cFileName), d.cFileName, slot.character, slot.costume, main_model(archiveFolder + d.cFileName)});
        } while (FindNextFileA(h, &d));
        FindClose(h);
    }
    h = FindFirstFileA((archiveFolder + "fig*.arc").c_str(), &d);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            std::string model = main_model(archiveFolder + d.cFileName);
            if (model.empty())
                continue; // a pose only: it takes the costume's archive by itself
            for (const GameArchive &a : archives)
                if (!_stricmp(a.model.c_str(), model.c_str())) {
                    Figure fig{lower(d.cFileName), model, a.character, a.costume, a.costume, {}, false};
                    char text[128];
                    GetPrivateProfileStringA("Figures", fig.key.c_str(), "", text, sizeof text, iniPath);
                    if (*text)
                        fig.choice = text;
                    figures.push_back(fig);
                    break;
                }
        } while (FindNextFileA(h, &d));
        FindClose(h);
    }
    find_slot_figures();
    char section[8192];
    DWORD got = GetPrivateProfileSectionA("Figure lights", section, sizeof section, iniPath);
    for (const char *line = section; got && *line; line += strlen(line) + 1) { // name=strength r g b
        const char *eq = strchr(line, '=');
        figure_light::Light l;
        if (eq && sscanf(eq + 1, "%f %f %f %f %f %f", &l.k, &l.rgb[0], &l.rgb[1], &l.rgb[2], &l.yaw, &l.pitch) >= 4)
            lightSettings[std::string(line, eq)] = l;
    }
    got = GetPrivateProfileSectionA("Figure poses", section, sizeof section, iniPath);
    for (const char *line = section; got && *line; line += strlen(line) + 1)
        if (const char *eq = strchr(line, '='))
            poseFor[std::string(line, eq)] = eq + 1;
    got = GetPrivateProfileSectionA("Figure heights", section, sizeof section, iniPath);
    for (const char *line = section; got && *line; line += strlen(line) + 1)
        if (const char *eq = strchr(line, '='))
            heightFor[std::string(line, eq)] = strtof(eq + 1, nullptr);
    hideProps = GetPrivateProfileIntA("Figures", "HideProps", 0, iniPath) != 0;
    hideScenery = GetPrivateProfileIntA("Figures", "HideScenery", 0, iniPath) != 0;
    int saved = GetPrivateProfileIntA("Figures", "Brightness", 100, iniPath);
    brightness = saved < kBrightnessMin ? kBrightnessMin : saved > 100 ? 100 : saved;
    char line[96];
    snprintf(line, sizeof line, "%u figures carry a costume's model",
             (unsigned)std::count_if(figures.begin(), figures.end(), [](const Figure &f) { return f.slots.empty(); }));
    log_line(line);
}

// Writes a made archive into _cache through a temporary file; false (and nothing at `out`) when `made` is empty or the write fails.
static bool write_cache(const std::string &out, const std::vector<uint8_t> &made) {
    CreateDirectoryA((root + "\\_cache").c_str(), nullptr);
    FILE *f = made.empty() ? nullptr : fopen((out + ".tmp").c_str(), "wb");
    bool okay = f && fwrite(made.data(), 1, made.size(), f) == made.size();
    if (f)
        okay = !fclose(f) && okay;
    okay = okay && MoveFileExA((out + ".tmp").c_str(), out.c_str(), MOVEFILE_REPLACE_EXISTING);
    if (okay)
        cache_added(out);
    log_line((std::string(okay ? "Figure made: " : "Figure could not be made: ") + out).c_str());
    return okay;
}
static unsigned hash(const std::string &text, unsigned h = 2166136261u) {
    for (char c : text)
        h = (h ^ (unsigned char)c) * 16777619u;
    return h;
}
// The archive to open for a figure showing `costume`'s archive, made once per costume archive and kept in _cache.
static std::string composed(const Figure &fig, const std::string &figureFile, const std::string &costumeFile) {
    WIN32_FILE_ATTRIBUTE_DATA info;
    if (!GetFileAttributesExA(costumeFile.c_str(), GetFileExInfoStandard, &info))
        return "";
    char name[64];
    snprintf(name, sizeof name, "-%08x.arc", hash(lower(costumeFile), info.nFileSizeLow ^ info.ftLastWriteTime.dwLowDateTime ^ info.ftLastWriteTime.dwHighDateTime));
    std::string folder = root + "\\_cache", out = folder + "\\" + fig.key.substr(0, fig.key.size() - 4) + name;
    if (GetFileAttributesA(out.c_str()) != INVALID_FILE_ATTRIBUTES)
        return out;
    std::vector<uint8_t> figure, costume;
    if (!read_file(figureFile, figure) || !read_file(costumeFile, costume))
        return "";
    return write_cache(out, figure_compose(figure, costume)) ? out : "";
}
// The figure archive `source` with the panel's lights (the level and each light's setting) and the pose it borrows,
// made once per source and settings.
static std::string lit(const std::string &key, const std::string &source) {
    std::string figure = key.substr(0, key.size() - 4);
    LONG percent = brightness;
    EnterCriticalSection(&lock);
    figure_light::Finish f;
    f.k = percent / 100.0f, f.lights = lightSettings, f.hideProps = hideProps, f.hideScenery = hideScenery;
    std::string pose = poseFor.count(figure) ? poseFor[figure] : ""; // "figNN:motion:frame" (an older "figNN": its first)
    f.height = heightFor.count(figure) ? heightFor[figure] : 0;
    madeWith[figure] = {f.lights, f.k};
    LeaveCriticalSection(&lock);
    std::string poseKey = pose.substr(0, pose.find(':'));
    if (pose.find(':') != std::string::npos)
        sscanf(pose.c_str() + pose.find(':') + 1, "%u:%f", &f.motion, &f.frame);
    WIN32_FILE_ATTRIBUTE_DATA info;
    if ((percent >= 100 && f.lights.empty() && pose.empty() && f.height == 0 && !f.hideProps && !f.hideScenery) ||
        !GetFileAttributesExA(source.c_str(), GetFileExInfoStandard, &info))
        return "";
    std::string settings = std::to_string(percent) + "|" + pose + "|" + std::to_string(f.hideProps) + std::to_string(f.hideScenery);
    if (f.height != 0)
        settings += "|h" + std::to_string(f.height);
    for (const auto &l : f.lights) {
        char text[128];
        snprintf(text, sizeof text, "|%s=%g %g %g %g %g %g", l.first.c_str(), l.second.k, l.second.rgb[0], l.second.rgb[1], l.second.rgb[2], l.second.yaw,
                 l.second.pitch);
        settings += text;
    }
    char name[64];
    snprintf(name, sizeof name, "-lit%08x-%08x.arc", hash(settings), hash(lower(source), info.nFileSizeLow ^ info.ftLastWriteTime.dwLowDateTime ^ info.ftLastWriteTime.dwHighDateTime));
    std::string out = root + "\\_cache\\" + figure + name;
    if (GetFileAttributesA(out.c_str()) != INVALID_FILE_ATTRIBUTES)
        return out;
    std::vector<uint8_t> arc;
    if (!read_file(source, arc) || (!pose.empty() && !read_entry(archiveFolder + poseKey + ".arc", figure_light::kPoseType, "", f.pose)))
        return "";
    return write_cache(out, figure_light::finish(arc, f)) ? out : "";
}
bool figures_light(const std::string &key, const std::string &requested, std::string &target) {
    // The floor a figure stands on, drawn as a point when hidden. Only the figure archives use it, and the viewers open it
    // before the figure's own archive (the extra figures' viewer once, when it opens).
    if (key == "uom0019.arc") {
        EnterCriticalSection(&lock);
        bool hide = hideScenery;
        LeaveCriticalSection(&lock);
        std::string out = root + "\\_cache\\uom0019-floorless.arc", source = target.empty() ? requested : target;
        std::vector<uint8_t> arc;
        if (!hide || (GetFileAttributesA(out.c_str()) == INVALID_FILE_ATTRIBUTES &&
                      !(read_file(source, arc) && write_cache(out, figure_light::floorless(arc)))))
            return false;
        return target = out, true;
    }
    if (key.size() < 8 || key.compare(0, 3, "fig") || !isdigit((unsigned char)key[3])) // figNN.arc only, not FigureResource
        return false;
    std::string source = target.empty() ? requested : target, figure = key.substr(0, key.size() - 4);
    EnterCriticalSection(&lock);
    bool named = lightNames.count(figure) > 0;
    LeaveCriticalSection(&lock);
    std::vector<uint8_t> arc;
    std::vector<std::string> names = !named && read_file(source, arc) ? figure_light::names(arc) : std::vector<std::string>();
    std::map<std::string, figure_light::Base> bases = named ? std::map<std::string, figure_light::Base>() : figure_light::bases(arc);
    uint32_t litGroup = named ? 0 : figure_light::lit_group(arc);
    std::string made = lit(key, source);
    EnterCriticalSection(&lock);
    if (!named)
        lightNames[figure] = names, lightBases[figure] = bases, litGroups[figure] = litGroup;
    openFigure = figure, openPercent = made.empty() ? 100 : brightness, openTick = GetTickCount();
    LeaveCriticalSection(&lock);
    return !made.empty() && (target = made, true);
}

// The game's archive of the costume a figure shows: its "normal" one when it has several; the selected variant's file
// when it has one.
static std::string costume_file(const std::string &character, const std::string &costume) {
    const GameArchive *shown = nullptr;
    for (const GameArchive &a : archives)
        if (a.character == character && !_stricmp(a.costume.c_str(), costume.c_str()) && (!shown || a.key.find("normal") != std::string::npos))
            shown = &a;
    if (!shown)
        return "";
    std::string variant = redirect_target(shown->key), file = variant.empty() ? archiveFolder + shown->file : variant;
    std::string patched = stockings_figure_file(file); // the stockings' figure archive (leg lighting, hands' map)
    return patched.empty() ? file : patched;
}
static bool arc_model(const std::vector<uint8_t> &arc, const std::string &path, std::vector<uint8_t> &out) {
    std::vector<ArcEntry> entries = arc_entries(arc.data(), arc.size());
    const ArcEntry *m = path.empty() ? arc_main_model(entries) : nullptr;
    for (const ArcEntry &e : entries)
        if (!m && e.type == kModelType && !_stricmp(e.path.c_str(), path.c_str()))
            m = &e;
    if (!m || m->offset + m->packed > arc.size())
        return false;
    if (m->packed == m->size)
        return out.assign(arc.begin() + m->offset, arc.begin() + m->offset + m->packed), true;
    return zlib_inflate(arc.data() + m->offset, m->packed, m->size, out);
}
// `base` (the archive the figure's actor model comes from) with `fig.model` wearing the costume archive `costume`,
// made once per both files and kept in _cache; empty (logged) when the costume's skeleton lacks a body joint or the
// compose fails.
static std::string slot_composed(const Figure &fig, const std::string &key, const std::string &base, const std::string &costume) {
    unsigned h = 2166136261u;
    for (const std::string &file : {base, costume}) {
        WIN32_FILE_ATTRIBUTE_DATA info;
        if (!GetFileAttributesExA(file.c_str(), GetFileExInfoStandard, &info))
            return "";
        h = hash(lower(file), h ^ info.nFileSizeLow ^ info.ftLastWriteTime.dwLowDateTime ^ info.ftLastWriteTime.dwHighDateTime);
    }
    h = hash(lower(fig.model), h);
    char name[64];
    snprintf(name, sizeof name, "-%.5s-%08x.arc", fig.key.c_str(), h);
    std::string out = root + "\\_cache\\" + key.substr(0, key.size() - 4) + name;
    if (GetFileAttributesA(out.c_str()) != INVALID_FILE_ATTRIBUTES)
        return out;
    std::vector<uint8_t> a, b, slotModel, costumeModel;
    if (!read_file(base, a) || !read_file(costume, b) || !arc_model(a, fig.model, slotModel) || !arc_model(b, "", costumeModel))
        return log_line(("Figure " + fig.key.substr(0, 5) + " [" + figure_name(fig.key) + "]: could not read " + base + " or " + costume).c_str()), "";
    std::vector<int> missing = missing_body_joints(mod_joint_ids(slotModel), mod_joint_ids(costumeModel));
    if (!missing.empty())
        return log_line(("Figure " + fig.key.substr(0, 5) + " [" + figure_name(fig.key) + "]: " + costume + " lacks " + std::to_string(missing.size()) + " body joints of " + fig.model +
                         " (first " + std::to_string(missing[0]) + "); shown as the game has it").c_str()), "";
    std::vector<ArcEntry> entries = arc_entries(a.data(), a.size());
    SlotOptions opt = npc_options(fig.model, "", jointex_follows(entries, fig.model, {fig.model}));
    std::vector<uint8_t> made;
    const std::vector<uint8_t> *files[2] = {&a, &b};
    bool okay = plain_compose({a.size(), b.size()},
                              [&](size_t i, size_t offset, size_t size, std::vector<uint8_t> &to) {
                                  return i < 2 && offset + size <= files[i]->size() && (to.assign(files[i]->begin() + offset, files[i]->begin() + offset + size), true);
                              },
                              [&](const uint8_t *d, size_t n) { made.insert(made.end(), d, d + n); }, {}, opt);
    return okay && write_cache(out, made) ? out : "";
}
// A figure without a model opening the archive of its actor's model: composed with the chosen costume. Only right
// after its figure archive opened (ponytail: a 10 s window; only the figure viewer opens figNN.arc, so a story scene's
// uEm archive is never caught).
static bool slot_redirect(const std::string &key, const std::string &requested, std::string &target) {
    Figure fig;
    bool found = false;
    EnterCriticalSection(&lock);
    for (const Figure &f : figures)
        if (!f.slots.empty() && f.key == openFigure + ".arc" && GetTickCount() - openTick < 10000 && std::find(f.slots.begin(), f.slots.end(), key) != f.slots.end())
            fig = f, found = true;
    LeaveCriticalSection(&lock);
    if (!found)
        return false;
    std::string who = fig.key.substr(0, 5);
    if (fig.choice.empty() || (!fig.npc && !_stricmp(fig.choice.c_str(), fig.costume.c_str()))) {
        log_line(("Figure " + who + " [" + figure_name(who) + "] wears " + (fig.npc ? "its own story body" : fig.character + "/" + fig.costume + " as selected") + ": " + key + " as it is").c_str());
        return false; // the game's, or the costume's variant by the redirect table
    }
    std::string costume = costume_file(fig.character, fig.choice);
    std::string made = costume.empty() ? "" : slot_composed(fig, key, requested, costume);
    log_line(("Figure " + who + " [" + figure_name(who) + "] wears " + fig.character + "/" + fig.choice + " (" + costume + "): " + key +
              (made.empty() ? " left as it is" : " composed, " + made)).c_str());
    return !made.empty() && (target = made, true);
}

bool figures_redirect(const std::string &key, const std::string &requested, const std::string &direct, std::string &target, std::string &sourceKey, std::string &sourceFile) {
    Figure fig;
    bool found = false;
    EnterCriticalSection(&lock);
    for (const Figure &f : figures)
        if (f.key == key && f.slots.empty())
            fig = f, found = true;
    LeaveCriticalSection(&lock);
    if (!found)
        return slot_redirect(key, requested, target);
    // The shown costume's archive: its "normal" one when it has several, as the game and as the variant has it.
    const GameArchive *shown = nullptr;
    for (const GameArchive &a : archives)
        if (a.character == fig.character && !_stricmp(a.costume.c_str(), fig.choice.c_str()) && (!shown || a.key.find("normal") != std::string::npos))
            shown = &a;
    std::string variant = shown ? redirect_target(shown->key) : "";
    // A variant of the shown costume may bring its own figure archive: that one is used as it is, and carries that
    // variant's resources (stockings check which archive the costume's textures came from). A figure archive in a
    // variant of another costume is not: this figure is not showing that costume.
    std::string own = lower(root + "\\" + fig.character + "\\" + fig.choice + "\\");
    // (or from the same folder as that variant's archive: a downloaded mod's, mod_packages.h)
    if (!direct.empty() && (lower(direct).compare(0, own.size(), own) == 0 || (!variant.empty() && variant_folder(direct) == variant_folder(variant)))) {
        if (shown)
            sourceKey = shown->key, sourceFile = variant.empty() ? archiveFolder + shown->file : variant;
        return target = direct, true;
    }
    if (!shown)
        return target.clear(), true;
    // the stockings' figure archive (Business's leg lighting, Clubbin's hands' map: always on here) over the variant
    std::string patched = stockings_figure_file(variant.empty() ? archiveFolder + shown->file : variant);
    if (variant.empty() && patched.empty() && !_stricmp(fig.choice.c_str(), fig.costume.c_str())) {
        // its own costume as the game has it: the figure as it is, carrying that costume's resources (stockings and
        // parts check which archive the costume's textures came from)
        sourceKey = shown->key, sourceFile = archiveFolder + shown->file;
        return target.clear(), true;
    }
    std::string source = !patched.empty() ? patched : variant.empty() ? archiveFolder + shown->file : variant;
    target = composed(fig, requested, source);
    if (!target.empty()) sourceKey = shown->key, sourceFile = source;
    return true;
}

void figures_draw(const Character &ch) {
    for (size_t i = 0; i < figures.size(); i++) {
        Figure &fig = figures[i];
        if (fig.character != ch.name)
            continue;
        ImGui::PushID(fig.key.c_str());
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        if (!fig.slots.empty()) { // no model of its own: the game's look, or a costume composed in (slot_redirect)
            ImGui::TextUnformatted(figure_name(fig.key).c_str());
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-FLT_MIN);
            const char *const asGame = "as the game has it";
            if (ImGui::BeginCombo("##wears", fig.choice.empty() ? asGame : costume_label(fig.choice).c_str())) {
                std::string want = fig.choice;
                if (ImGui::Selectable(asGame, fig.choice.empty()))
                    want.clear();
                for (const Costume &co : ch.costumes)
                    if (co.name != "Plain" && ImGui::Selectable(costume_label(co.name).c_str(), co.name == fig.choice))
                        want = co.name;
                ImGui::EndCombo();
                if (want != fig.choice) {
                    EnterCriticalSection(&lock);
                    fig.choice = want;
                    LeaveCriticalSection(&lock);
                    WritePrivateProfileStringA("Figures", fig.key.c_str(), want.empty() ? nullptr : want.c_str(), iniPath);
                    log_line(("Figure " + fig.key.substr(0, 5) + " [" + figure_name(fig.key) + "] set to wear " + (want.empty() ? std::string(asGame) : ch.name + "/" + want)).c_str());
                    if (figures_shown() + ".arc" == fig.key)
                        figure_reload_request("the figure's costume");
                }
            }
            ImGui::PopID();
            continue;
        }
        ImGui::TextUnformatted(figure_name(fig.key).c_str());
        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##shows", (costume_label(fig.choice) + (fig.choice == fig.costume ? "" : " (in its pose)")).c_str())) {
            for (const Costume &co : ch.costumes)
                if (ImGui::Selectable(costume_label(co.name).c_str(), co.name == fig.choice) && co.name != fig.choice) {
                    EnterCriticalSection(&lock);
                    fig.choice = co.name;
                    LeaveCriticalSection(&lock);
                    WritePrivateProfileStringA("Figures", fig.key.c_str(), co.name == fig.costume ? "" : co.name.c_str(), iniPath);
                    if (figures_shown() + ".arc" == fig.key) // shown now: made again wearing it at once
                        figure_reload_request("the figure's costume");
                }
            ImGui::EndCombo();
        }
        ImGui::PopID();
    }
}

// ---- The Figure tab ----
// The figures whose pose a figure may borrow: those of player characters (their skeletons share joint ids), named by
// who they show. Read once, the first time the tab is drawn.
static void find_poses() {
    static bool searched = false; // once: it reads every figure archive's table
    if (searched)
        return;
    searched = true;
    auto who = [](const std::string &model, PoseSource *into) { // "character costume" of a model, by its folder
        std::string folder = lower(model.substr(0, 13)); // "pawn\\pl\\plXX\\", its own backslash included
        for (const GameArchive &a : archives)
            if (!lower(a.model).compare(0, folder.size(), folder)) {
                if (into)
                    into->character = a.character, into->costume = a.costume;
                return a.character + " " + a.costume;
            }
        std::string character, costume; // a story/NPC body that is a costume (pl08 story Jill, em80 Wesker...)
        if (npc_figure_costume(model, character, costume)) {
            if (into)
                into->character = character, into->costume = costume;
            return character + " " + costume;
        }
        return model.substr(8, 4);
    };
    for (int n = 1; n <= 99; n++) {
        char key[8];
        snprintf(key, sizeof key, "fig%02d", n);
        std::vector<uint8_t> scene;
        if (!read_entry(archiveFolder + key + ".arc", figure_light::kSchedulerType, "fig_main", scene))
            continue;
        std::vector<figure_light::Actor> cast;
        std::string logged; // one line per costume a figure shows (its heads and body are several actors)
        for (const figure_light::Actor &a : figure_light::actors(scene)) {
            PoseSource owner;
            who(a.model, &owner);
            std::string id = owner.character.empty() ? "" : owner.character + "/" + owner.costume;
            if (!id.empty() && id != logged)
                logged = id, log_line(("Figure " + std::string(key) + " [" + figure_name(key) + "]: " + a.model + " is " + id).c_str());
            if (!_strnicmp(a.model.c_str(), "pawn\\pl\\pl", 10)) // player characters only: their skeletons share joint ids
                cast.push_back(a);
            else if (!owner.character.empty() && !npcFigures.count(key)) // not a pose source (em88 Josh, em85 Excella, em80
                npcFigures[key] = {owner.character, owner.costume};      // Wesker), but its costume can be edited
        }
        for (size_t i = 0; i < cast.size(); i++) { // labelled as the game lists the figure, and who when it holds two
            PoseSource p;
            p.key = key, p.motion = cast[i].motion, p.frame = cast[i].frame;
            who(cast[i].model, &p);
            p.label = figure_name(key);
            if (cast.size() > 1)
                p.label += " - " + (p.character.empty() ? "pose " + std::to_string(i + 1) : character_label(p.character));
            poses.push_back(p);
        }
    }
}
static std::string pose_label(const std::string &id) { // a figure ("figNN") or a pose ("figNN:motion:frame")
    for (const PoseSource &p : poses)
        if (p.key == id || p.id() == id)
            return p.label;
    for (const PoseSource &p : poses) // an older "figNN" pose
        if (!id.compare(0, p.key.size(), p.key))
            return p.label;
    return figure_name(id);
}
void tab_row(const char *label) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::PushTextWrapPos(-1); // a label stays on its line (a long light name wrapped under its row)
    ImGui::TextUnformatted(label);
    ImGui::PopTextWrapPos();
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
}
// The shown figure's height on its stand: its character's offset there, in model units.
static void figure_height(const std::string &open) {
    EnterCriticalSection(&lock);
    float height = heightFor.count(open) ? heightFor[open] : 0;
    LeaveCriticalSection(&lock);
    tab_row("  Height");
    ImGui::BeginDisabled(open.empty());
    ImGui::SetNextItemWidth(125);
    bool changed = ImGui::SliderFloat("##height", &height, -15, 15, "%+.1f", ImGuiSliderFlags_AlwaysClamp);
    bool done = ImGui::IsItemDeactivatedAfterEdit();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Raises or lowers the figure on its stand, e.g. when a borrowed pose sinks its shoes into it.");
    flow(button_width("reset"));
    if (ImGui::SmallButton("reset##height") && height != 0)
        height = 0, changed = done = true;
    ImGui::EndDisabled();
    if (!changed && !done)
        return;
    height = std::round(height * 10) / 10;
    EnterCriticalSection(&lock);
    if (height == 0)
        heightFor.erase(open);
    else
        heightFor[open] = height;
    LeaveCriticalSection(&lock);
    if (done) {
        char text[16];
        snprintf(text, sizeof text, "%g", height);
        WritePrivateProfileStringA("Figure heights", open.c_str(), height == 0 ? nullptr : text, iniPath);
        figure_reload_request("height");
    }
}
static const PoseSource *source_of(const std::string &key) {
    for (const PoseSource &p : poses)
        if (p.key == key)
            return &p;
    return nullptr;
}
static const Costume *find_costume(const std::vector<Character> &tree, const std::string &character, const std::string &costume, const Character **ch) {
    for (const Character &c : tree)
        if (!_stricmp(c.name.c_str(), character.c_str()))
            for (const Costume &k : c.costumes)
                if (!_stricmp(k.name.c_str(), costume.c_str()))
                    return *ch = &c, &k;
    return nullptr;
}
// The costume the shown figure wears: the one chosen for it on this tab, else its own.
static const Costume *shown_costume(const std::vector<Character> &tree, const std::string &open, const Character **ch) {
    const PoseSource *who = source_of(open);
    auto npc = npcFigures.find(open);
    std::string character, costume; // the figure's own; a figure's choice (its costume combo) wins
    if (who)
        character = who->character, costume = who->costume;
    else if (npc != npcFigures.end()) // Excella's, Wesker's figure: the costume their story/NPC body is
        character = npc->second.first, costume = npc->second.second;
    else
        return nullptr;
    EnterCriticalSection(&lock);
    for (const Figure &f : figures)
        if (f.key == open + ".arc" && !f.choice.empty())
            costume = f.choice;
    LeaveCriticalSection(&lock);
    return find_costume(tree, character, costume, ch);
}
void figures_tab(const std::string &costumeRoot, const std::vector<Character> &tree) {
    find_poses();
    if (!ImGui::BeginTable("figure", 2, ImGuiTableFlags_SizingFixedFit))
        return;
    ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoClip, 135);
    ImGui::TableSetupColumn("control", ImGuiTableColumnFlags_WidthStretch);
    bool shown = figure_reload_viewing();
    EnterCriticalSection(&lock);
    std::string open = shown ? openFigure : "", borrowed = poseFor.count(open) ? poseFor[open] : "";
    bool props = hideProps, scenery = hideScenery;
    std::vector<std::string> names = lightNames.count(open) ? lightNames[open] : std::vector<std::string>();
    std::map<std::string, figure_light::Base> bases = lightBases.count(open) ? lightBases[open] : std::map<std::string, figure_light::Base>();
    if (names.empty()) // no figure shown: the lights the figures seen so far have
        for (const auto &f : lightNames)
            for (const std::string &n : f.second)
                if (std::find(names.begin(), names.end(), n) == names.end())
                    names.push_back(n);
    LeaveCriticalSection(&lock);
    const Character *ch = nullptr;
    const Costume *co = shown_costume(tree, open, &ch);
    tab_row("Shown figure");
    ImGui::TextUnformatted(open.empty() ? "none (open one in Bonus Features > Figures)" : figure_name(open).c_str());
    if (co) {
        flow(button_width("edit its costume"));
        if (ImGui::SmallButton("edit its costume"))
            jumpCharacter = ch->name, jumpCostume = co->name, log_line(("Figure " + open + " [" + figure_name(open) + "]: edit its costume " + ch->name + "/" + co->name).c_str());
    }
    tab_row("Pose");
    ImGui::BeginDisabled(open.empty());
    if (ImGui::BeginCombo("##pose", borrowed.empty() ? "its own" : pose_label(borrowed).c_str())) {
        std::string want = borrowed;
        if (ImGui::Selectable("its own", borrowed.empty()))
            want.clear();
        for (const PoseSource &p : poses)
            if (p.key != open && ImGui::Selectable((p.label + "##" + p.id()).c_str(), p.id() == borrowed))
                want = p.id();
        ImGui::EndCombo();
        if (want != borrowed) {
            EnterCriticalSection(&lock);
            if (want.empty())
                poseFor.erase(open);
            else
                poseFor[open] = want;
            LeaveCriticalSection(&lock);
            WritePrivateProfileStringA("Figure poses", open.c_str(), want.empty() ? nullptr : want.c_str(), iniPath);
            figure_reload_request("pose");
        }
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Kept for this figure. Another character's pose may leave hands or feet a little off; props stay out.");
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    if (ImGui::TreeNode("Figure details")) { // kept per figure, applied by reloading it when the slider is let go
        figure_height(open);
        ImGui::TreePop();
    }
    if (co) { // a preset this costume wears while a figure shows it
        tab_row("Preset on figures");
        std::string key = ch->name + "/" + co->name;
        char text[128];
        GetPrivateProfileStringA("Figure presets", key.c_str(), "", text, sizeof text, iniPath);
        if (ImGui::BeginCombo("##figurepreset", *text ? text : "(as in the Wardrobe tab)")) {
            std::string want = text;
            if (ImGui::Selectable("(as in the Wardrobe tab)", !*text))
                want.clear();
            if (ImGui::Selectable(kPresetNone, want == kPresetNone))
                want = kPresetNone;
            for (const std::string &name : presets_list(costumeRoot, *ch, *co))
                if (ImGui::Selectable(name.c_str(), name == text))
                    want = name;
            ImGui::EndCombo();
            if (want != text) {
                WritePrivateProfileStringA("Figure presets", key.c_str(), want.empty() ? nullptr : want.c_str(), iniPath);
                if (want.empty())
                    presets_figure_off(*ch, *co);
                else
                    presets_figure_on(costumeRoot, *ch, *co, want);
            }
        }
    }
    tab_row("Hide props");
    bool changed = ImGui::Checkbox("what the figure holds##props", &props);
    tab_row("Hide floor");
    changed |= ImGui::Checkbox("the floor it stands on##floor", &scenery);
    if (changed) {
        EnterCriticalSection(&lock);
        hideProps = props, hideScenery = scenery;
        LeaveCriticalSection(&lock);
        WritePrivateProfileStringA("Figures", "HideProps", props ? "1" : "0", iniPath);
        WritePrivateProfileStringA("Figures", "HideScenery", scenery ? "1" : "0", iniPath);
        figure_reload_request("props or floor");
    }
    figures_draw_light();
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    if (ImGui::TreeNode("Light details")) { // presets and each light, applied with the Apply button above
        light_presets();
        light_header();
        for (const std::string &name : names)
            light_row(name, bases.count(name) ? bases[name] : figure_light::Base());
        for (const auto &[name, base] : stage_lights()) // the viewer's own lights, while a figure shows
            light_row(name, base);
        ImGui::TreePop();
    }
    for (const Character &c : tree)
        figures_draw(c), npc_wears_draw(c);
    ImGui::EndTable();
}
bool figures_take_jump(std::string &character, std::string &costume) {
    if (jumpCharacter.empty())
        return false;
    character = jumpCharacter, costume = jumpCostume;
    jumpCharacter.clear();
    return true;
}
// Every Present: a costume with a figure preset wears it while a figure of it shows, and its own look again after.
void figures_presets_frame(const std::string &costumeRoot, const std::vector<Character> &tree) {
    static unsigned frame = 0, away = 0;
    static std::string wearing; // "character/costume" wearing its figure preset
    if (++frame % 15)
        return;
    find_poses();
    EnterCriticalSection(&lock);
    std::string open = figure_reload_viewing() ? openFigure : "";
    LeaveCriticalSection(&lock);
    const Character *ch = nullptr;
    const Costume *co = shown_costume(tree, open, &ch);
    std::string key = co ? ch->name + "/" + co->name : "";
    char text[128] = "";
    if (co)
        GetPrivateProfileStringA("Figure presets", key.c_str(), "", text, sizeof text, iniPath);
    if (*text && wearing != key) {
        presets_figure_on(costumeRoot, *ch, *co, text);
        wearing = key, away = 0;
        log_line(("Figure preset " + key + ": " + text).c_str());
    } else if (!wearing.empty() && wearing != key && ++away > 4) { // about a second without it: its own look again
        size_t slash = wearing.find('/');
        const Character *was = nullptr;
        if (const Costume *k = find_costume(tree, wearing.substr(0, slash), wearing.substr(slash + 1), &was))
            presets_figure_off(*was, *k);
        wearing.clear();
    } else if (wearing == key)
        away = 0;
}
std::string game_main_model(const std::string &key) {
    static std::map<std::string, std::string> known; // render thread
    auto hit = known.find(key);
    return hit != known.end() ? hit->second : (known[key] = main_model(archiveFolder + key));
}
bool figure_shows(const std::string &figure, const std::string &character, const std::string &costume) {
    EnterCriticalSection(&lock);
    bool hit = std::any_of(figures.begin(), figures.end(), [&](const Figure &f) {
        return f.key == lower(figure + ".arc") && !_stricmp(f.character.c_str(), character.c_str()) && !_stricmp(f.choice.c_str(), costume.c_str());
    });
    LeaveCriticalSection(&lock);
    return hit;
}
std::string figures_shown() {
    if (!figure_reload_viewing())
        return "";
    EnterCriticalSection(&lock);
    std::string open = openFigure;
    LeaveCriticalSection(&lock);
    return open;
}
