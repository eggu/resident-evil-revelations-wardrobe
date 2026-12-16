// The character select screen (Raid mode) shows each costume from an archive of its own,
// archive\gui\chara_sel\pl<NNNN>.arc: the costume's model, material and textures under the costume archive's names, and
// the screen's motion and layout. When the costume wears a variant, the variant's own select screen archive is opened
// when it carries one (a mod's nativePC\archive\gui\chara_sel\pl1010.arc: chara_sel_files), else that archive made
// with the variant's model and textures put in (figure_compose in arc.h: same names replaced, the variant's other
// textures added), made once per pair of files and kept in Wardrobe\_cache. A preview shuffle is independent of gameplay.
#include <windows.h>
#include <cstdio>
#include "wardrobe.h"
#include "jill.h"
#include "mod_packages.h"
#include "names.h"

static unsigned fnv(const std::string &text, unsigned h = 2166136261u) {
    for (char c : text)
        h = (h ^ (unsigned char)c) * 16777619u;
    return h;
}
static bool stamp(const std::string &file, unsigned &h) {
    WIN32_FILE_ATTRIBUTE_DATA info;
    if (!GetFileAttributesExA(file.c_str(), GetFileExInfoStandard, &info))
        return false;
    h = fnv(lower(file) + std::to_string(info.nFileSizeLow ^ info.ftLastWriteTime.dwLowDateTime ^ info.ftLastWriteTime.dwHighDateTime), h);
    return true;
}
std::string chara_sel_redirect(const std::string &path, const std::string &key, const std::string &variant) {
    if (variant.empty())
        return "";
    for (const std::string &own : chara_sel_files(variant, costumeRoot, key))
        if (GetFileAttributesA(own.c_str()) != INVALID_FILE_ATTRIBUTES) {
            static std::string told; // once per file: the game opens it at every select screen
            if (told != own)
                log_line(("Select screen model: the variant's own " + own).c_str()), told = own;
            return own;
        }
    unsigned h = 2166136261u;
    if (!stamp(path, h) || !stamp(variant, h))
        return "";
    char name[64];
    snprintf(name, sizeof name, "chara_sel_%s-%08x.arc", key.substr(0, key.size() - 4).c_str(), h);
    std::string folder = costumeRoot + "\\_cache", out = folder + "\\" + name;
    if (GetFileAttributesA(out.c_str()) != INVALID_FILE_ATTRIBUTES)
        return out;
    std::vector<uint8_t> screen, costume, made;
    if (read_file(path, screen) && read_file(variant, costume))
        made = figure_compose(screen, costume);
    CreateDirectoryA(folder.c_str(), nullptr);
    FILE *f = made.empty() ? nullptr : fopen((out + ".tmp").c_str(), "wb");
    bool okay = f && fwrite(made.data(), 1, made.size(), f) == made.size();
    if (f)
        okay = !fclose(f) && okay;
    okay = okay && MoveFileExA((out + ".tmp").c_str(), out.c_str(), MOVEFILE_REPLACE_EXISTING);
    if (okay)
        cache_added(out);
    else
        DeleteFileA((out + ".tmp").c_str());
    log_line((okay ? "Select screen model made: " + out + " from " + variant : "Select screen model not made (the game's is shown): " + variant).c_str());
    return okay ? out : "";
}


// Generated game/preview pairs share a private variant directory. Pin every
// offered pair, including unselected ones, until the next wardrobe scan.
std::vector<std::string> transferFiles; // redirectLock
static bool write_pair_file(const std::string &path, const jill::Bytes &data) {
    if (data.empty())
        return false;
    std::string tmp = path + ".tmp";
    FILE *f = fopen(tmp.c_str(), "wb");
    if (!f)
        return false;
    bool ok = fwrite(data.data(),1,data.size(),f) == data.size();
    ok = fclose(f) == 0 && ok && MoveFileExA(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING);
    if (!ok)
        DeleteFileA(tmp.c_str());
    return ok;
}
static bool make_pair_for(const std::string &source, const std::string &id, bool swim, Variant &v,
                          std::vector<std::string> &pins, jill::Bytes &bytes) {
    unsigned h = fnv(swim ? "swim4" : "transfer3");
    auto compose = [&](const jill::Bytes &base) { return jill::compose(base,bytes,swim); };
    std::string key = "pl"+id+".arc", game = game_archive(key);
    std::string gui = gameRoot+"nativePC\\archive\\gui\\chara_sel\\"+key;
    // Some costumes never show on the select screen (no preview archive): the game archive alone.
    bool preview_too = GetFileAttributesA(gui.c_str()) != INVALID_FILE_ATTRIBUTES;
    if (!stamp(source,h) || !stamp(game,h) || (preview_too && !stamp(gui,h)))
        return false;
    std::string relative = "_cache\\jill\\"+std::to_string(h);
    std::string dir = costumeRoot+"\\"+relative;
    std::string play = dir+"\\"+key, preview = dir+"\\chara_sel\\"+key;
    if (GetFileAttributesA(play.c_str()) == INVALID_FILE_ATTRIBUTES || (preview_too && GetFileAttributesA(preview.c_str()) == INVALID_FILE_ATTRIBUTES)) {
        if (bytes.empty() && !read_file(source,bytes))
            return false;
        CreateDirectoryA((costumeRoot+"\\_cache").c_str(),nullptr);
        CreateDirectoryA((costumeRoot+"\\_cache\\jill").c_str(),nullptr);
        CreateDirectoryA(dir.c_str(),nullptr);
        CreateDirectoryA((dir+"\\chara_sel").c_str(),nullptr);
        jill::Bytes base;
        if (!read_file(game,base) || !write_pair_file(play,compose(base)) ||
            (preview_too && (!read_file(gui,base) || !write_pair_file(preview,compose(base)))))
            return false;
    }
    pins.push_back(play);
    if (preview_too)
        pins.push_back(preview);
    v.mod = relative;
    v.files = {key};
    v.bikini = swim;
    return true;
}
// Each costume's mods are offered on the character's other costumes as "<mod> (<costume name>)" when their bodies share
// a skeleton (jill::compose). ponytail: a mod that never fits is read again at each scan; remember misfits by stamp
// if scans get slow.
void costume_transfers(std::vector<Character> &characters) {
    std::vector<std::string> pins;
    for (Character &ch : characters) {
        std::vector<std::pair<size_t, Variant>> sources; // before any transfer joins the lists
        for (size_t i=0; i<ch.costumes.size(); ++i)
            for (const Variant &v : ch.costumes[i].variants)
                if (lower(v.name)!="original")
                    sources.push_back({i,v});
        for (const auto &[i, v] : sources) {
            Costume &from = ch.costumes[i];
            std::string key = "pl"+from.name+".arc";
            auto f=std::find_if(v.files.begin(),v.files.end(),[&](const std::string &p){return arc_key(p)==key;});
            if (f==v.files.end())
                continue;
            std::string source=variant_dir(costumeRoot,ch.name,from.name,v)+"\\"+*f;
            jill::Bytes bytes;
            bool swim=false;
            for (const auto &e : archive_table(source))
                if (e.type==kTexType && e.size==699124 && lower(e.path)==jill::body("1010")+"_skin_bm")
                    swim=read_file(source,bytes) && jill::bikini(bytes);
            for (size_t j=0; j<ch.costumes.size(); ++j) {
                Costume &host = ch.costumes[j];
                if (j==i)
                    continue;
                Variant copy{v.name+" ("+costume_label(from.name)+")",{}, ""};
                if (make_pair_for(source,host.name,swim,copy,pins,bytes))
                    log_line(("Transfer to "+host.name+": "+add_mod_variant(host,copy)).c_str());
                else
                    log_line(("Transfer to "+host.name+" failed: "+v.name+" ("+from.name+")").c_str());
            }
            auto own=std::find_if(from.variants.begin(),from.variants.end(),[&](const Variant &w){return w.name==v.name;});
            if (swim && own!=from.variants.end() && !make_pair_for(source,from.name,true,*own,pins,bytes))
                log_line("Bikini color map unavailable; keeping original mod");
        }
    }
    EnterCriticalSection(&redirectLock);
    transferFiles.swap(pins);
    LeaveCriticalSection(&redirectLock);
}
