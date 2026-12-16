// The generated stockings' cache (stocking_cache.h): the presets' looks and one more per costume, kMaxLooks in all.
#include <windows.h>
#include "stocking_cache.h"
#include "stockings_state.h"

static const size_t kMaxLooks = 40;
static std::vector<std::string> folders_in(const std::string &dir) {
    std::vector<std::string> out;
    WIN32_FIND_DATAA d;
    HANDLE h = FindFirstFileA((dir + "\\*").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE)
        return out;
    do
        if ((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && d.cFileName[0] != '.')
            out.push_back(d.cFileName);
    while (FindNextFileA(h, &d));
    FindClose(h);
    return out;
}
static uint64_t remove_look(const std::string &folder) { // bytes freed (its body\\ maps too)
    uint64_t bytes = 0;
    WIN32_FIND_DATAA d;
    HANDLE h = FindFirstFileA((folder + "\\*").c_str(), &d);
    if (h != INVALID_HANDLE_VALUE) {
        do
            if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && DeleteFileA((folder + "\\" + d.cFileName).c_str()))
                bytes += d.nFileSizeLow;
            else if ((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && d.cFileName[0] != '.')
                bytes += remove_look(folder + "\\" + d.cFileName);
        while (FindNextFileA(h, &d));
        FindClose(h);
    }
    if (!RemoveDirectoryA(folder.c_str()))
        log_line(("Stockings cache: could not remove " + folder).c_str());
    return bytes;
}
// The specs the costume's saved presets wear (their Stockings= lines).
std::vector<std::string> preset_specs(const Layer &l) {
    std::vector<std::string> out;
    std::vector<uint8_t> text;
    if (!read_file(l.folder.substr(0, l.folder.find_last_of('\\')) + "\\_presets.ini", text))
        return out;
    std::string all(text.begin(), text.end());
    for (size_t at = all.find("Stockings="); at != std::string::npos; at = all.find("Stockings=", at + 1)) {
        size_t end = all.find_first_of("\r\n", at);
        std::string spec = all.substr(at + 10, end == std::string::npos ? std::string::npos : end - at - 10);
        if (!spec.empty())
            out.push_back(spec);
    }
    return out;
}
// Their looks' folders.
static std::vector<std::string> preset_looks(const Layer &l) {
    std::vector<std::string> out;
    for (const std::string &spec : preset_specs(l))
        out.push_back(stocking_spec_folder(look_cache_key(l), spec));
    return out;
}
static uint64_t used_time(const std::string &folder) {
    WIN32_FILE_ATTRIBUTE_DATA info;
    if (!GetFileAttributesExA((folder + "\\bm.tex").c_str(), GetFileExInfoStandard, &info))
        return 0;
    return ((uint64_t)info.ftLastWriteTime.dwHighDateTime << 32) | info.ftLastWriteTime.dwLowDateTime;
}
void mark_used(const std::string &folder) { // the least recently worn go first
    HANDLE f = CreateFileA((folder + "\\bm.tex").c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return;
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    SetFileTime(f, nullptr, nullptr, &now);
    CloseHandle(f);
}
static std::vector<CacheLook> all_looks() {
    std::vector<CacheLook> out;
    std::vector<std::string> seen;
    for (const Layer &l : layers) {
        if (has(seen, l.folder))
            continue;
        seen.push_back(l.folder);
        for (const std::string &name : folders_in(l.folder + "\\presets")) {
            std::string path = l.folder + "\\presets\\" + name;
            CacheLook look{path, used_time(path), job.state == JobRunning && job.work.out == path};
            for (const Layer &w : layers)
                look.worn = look.worn || w.shownFolder == look.path || (!w.spec.empty() && !w.cacheKey.empty() && spec_folder(w, w.spec) == look.path);
            out.push_back(look);
        }
    }
    return out;
}
// The panel's "Clear the cache": every look nobody wears now.
std::string clear_looks() {
    uint64_t bytes = 0;
    int n = 0;
    for (const CacheLook &look : all_looks())
        if (!look.worn)
            bytes += remove_look(look.path), n++;
    char text[96];
    snprintf(text, sizeof text, "Removed %d generated looks (%.0f MB).", n, bytes / 1048576.0);
    log_line(("Stockings cache: " + std::string(text)).c_str());
    return text;
}
// After a look is made: the costume's other unsaved look goes, then the oldest beyond kMaxLooks.
void prune_looks(const Layer &l) {
    if (l.cacheKey.empty())
        return;
    std::vector<std::string> keep = preset_looks(l);
    keep.push_back(stocking_spec_folder(look_cache_key(l), l.spec));
    if (!l.shownFolder.empty())
        keep.push_back(l.shownFolder.substr(l.shownFolder.find_last_of('\\') + 1));
    for (const std::string &name : cache_prune(folders_in(l.folder + "\\presets"), look_cache_key(l), keep))
        remove_look(l.folder + "\\presets\\" + name);
    for (const std::string &path : cache_overflow(all_looks(), kMaxLooks))
        remove_look(path);
}
