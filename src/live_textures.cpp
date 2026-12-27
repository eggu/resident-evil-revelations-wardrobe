// Live textures for Revelations: a texture file put into the game's loaded texture of that name, so a Repaint change
// shows at once (RE5 Wardrobe's live_textures.cpp, by way of RERev2 Wardrobe's, on Revelations' resource manager).
//   sGameResource [0x11e00fc] (vtable 0x1095d54, an sResource; its slot 0x30 jumps to 0x9b2680) finds a loaded
//   resource with 0x9b2680 (dti, path, flags): flag 0x80 finds only, the result counted (+0x48); 0x9b10b0 (slot 0x38)
//   drops it. An entry marked failed (+0x50 bit 0x10) or dropped by its owner (bit 0x40) is taken out of the table by
//   any request, a find-only one too, as the game's own requests do: a texture in use is never taken out.
//   rTexture (DTI 0x11e0a98, vtable 0x10c7568) holds its texture object (vtable 0x10db494, 0x50 bytes) at +0xd4
//   (0xa108b6), which holds the IDirect3DTexture9 at +0x34 (0xd35067), made on sRender's device. The same chain as
//   Revelations 2's.
// The loader drops top mips by the quality setting, so each file level goes to the live level of its size. Levels
// are filled in place (LockRect): texture objects may share one Direct3D texture, so it is never swapped for another.
// Revelations has no colour scale on textures; texture_scale keeps RE5's interface by putting the scale on the texels
// (live_rules.h), from the level contents as they were before any scale.
// The executable is wrapped (SteamStub), so the code is checked on the first Present, once.
#include <windows.h>
#include <map>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include "live_rules.h"
#include "wardrobe.h"

IDirect3DDevice9 *liveDevice; // render thread, valid during Present
static const uintptr_t kResourceManager = 0x11e00fc, kResourceFind = 0x9b2680, kResourceRelease = 0x9b10b0;
static const uintptr_t kTextureDti = 0x11e0a98, kTextureVtable = 0x10c7568, kObjectVtable = 0x10db494;
static const unsigned kFindOnly = 0x80, kTextureObject = 0xd4, kObjectTexture = 0x34, kObjectSize = 0x50;
typedef BYTE *(__attribute__((thiscall)) *FindFn)(void *manager, void *dti, const char *path, unsigned flags);
typedef void(__attribute__((thiscall)) *ReleaseFn)(void *manager, BYTE *resource);
struct Anchor {
    uintptr_t address;
    size_t size;
    const char *bytes;
};
static const Anchor kAnchors[] = {
    {0x9b2687, 9, "\x6a\x40\x8b\xf1\x8b\x4c\x24\x5c\x8d"}, // find (dti, path, flags), past its first 5 bytes (Refresh hooks them)
    {0x9b2745, 8, "\x8b\x44\x24\x5c\x84\xc0\x79\x0c"},                                 // flag 0x80: found only
    {0x9b10b0, 10, "\x53\x56\x8b\xf1\x32\xdb\x57\x38\x5e\x1c"},                         // release (resource)
    {0x9b10ce, 7, "\x8b\x7c\x24\x10\xff\x4f\x48"},                                     // drops the count at +0x48
    {0x4010c2, 6, "\x8b\x0d\xfc\x00\x1e\x01"},                                         // the game's manager pointer
    {0xa108b6, 6, "\x89\xb1\xd4\x00\x00\x00"},                                         // rTexture +0xd4: texture object
    {0xd35067, 3, "\x89\x4e\x34"},                                                     // object +0x34: Direct3D texture
    {0xd35325, 6, "\xc7\x06\x94\xb4\x0d\x01"},                                         // the object's vtable
    {0x10c7578, 4, "\x70\x01\xa1\x00"},                                                 // rTexture vtable: its getDTI
};
static int state = 0; // 0 not checked, 1 ready, -1 off
static void *d3dTextureVtable;
bool liveReady = false;

template <size_t N> static bool code_as_known(const Anchor (&anchors)[N], const char *what) {
    for (const Anchor &a : anchors)
        if (!readable((void *)a.address, a.size) || memcmp((void *)a.address, a.bytes, a.size)) {
            char line[128];
            snprintf(line, sizeof line, "%s off: game code differs at %#x (changes show at the next load)", what, (unsigned)a.address);
            log_line(line);
            return false;
        }
    return true;
}
static bool check() {
    if (!code_as_known(kAnchors, "Live textures"))
        return false;
    IDirect3DTexture9 *probe = nullptr; // the vtable every Direct3D texture of this device has
    if (FAILED(liveDevice->CreateTexture(4, 4, 1, 0, D3DFMT_DXT1, D3DPOOL_MANAGED, &probe, nullptr)) || !probe)
        return log_line("Live textures off: no test texture"), false;
    d3dTextureVtable = *(void **)probe;
    probe->Release();
    log_line("Live textures ready");
    return true;
}
bool live_ready() {
    if (!state && liveDevice)
        state = check() ? 1 : -1, liveReady = state == 1;
    return state == 1 && liveDevice;
}
void install_live() {} // checked on the first Present (live_ready)

// The loaded rTexture of a name (release it with release()), and its Direct3D texture; null when not loaded or a
// link of the chain is not what it should be.
static void release(BYTE *resource) { ((ReleaseFn)kResourceRelease)(*(void **)kResourceManager, resource); }
static BYTE *find_texture(const std::string &path, IDirect3DTexture9 *&texture) {
    texture = nullptr;
    void *manager = live_ready() ? *(void **)kResourceManager : nullptr;
    BYTE *resource = manager ? ((FindFn)kResourceFind)(manager, (void *)kTextureDti, path.c_str(), kFindOnly) : nullptr;
    if (!resource)
        return nullptr;
    BYTE *object = readable(resource, kTextureObject + 4) && *(uintptr_t *)resource == kTextureVtable ? *(BYTE **)(resource + kTextureObject) : nullptr;
    IDirect3DTexture9 *t = object && readable(object, kObjectSize) && *(uintptr_t *)object == kObjectVtable ? *(IDirect3DTexture9 **)(object + kObjectTexture) : nullptr;
    if (t && readable(t, 4) && *(void **)t == d3dTextureVtable && t->GetType() == D3DRTYPE_TEXTURE)
        texture = t;
    return resource;
}
IDirect3DTexture9 *game_texture(const std::string &path) {
    IDirect3DTexture9 *texture;
    if (BYTE *resource = find_texture(path, texture))
        release(resource);
    return texture;
}
bool texture_ready(const std::string &path) { return game_texture(path) != nullptr; }

// What this has put on a live texture: the scale on its texels and, once a scale other than 1 is put, every level's
// blocks without it. Render thread only. Keys lower case: the game's names vary in case.
struct LiveLook {
    IDirect3DTexture9 *texture = nullptr;
    float scale[4] = {1, 1, 1, 1};
    std::vector<std::vector<uint8_t>> base; // per live level; empty while the scale is 1
};
static std::map<std::string, LiveLook> looks;
static std::string key_of(std::string s) {
    for (char &ch : s)
        ch = (char)tolower((unsigned char)ch);
    return s;
}
static LiveLook &look_of(const std::string &path, IDirect3DTexture9 *texture) {
    LiveLook &l = looks[key_of(path)];
    if (l.texture != texture) // loaded anew: the file's texels, no scale
        l = LiveLook(), l.texture = texture;
    return l;
}
static bool dxt1(D3DFORMAT f) { return f == D3DFMT_DXT1; }
// Writes `size` bytes of blocks into live level `level`, times the look's scale.
static bool write_level(IDirect3DTexture9 *texture, int level, const LiveLook &l, const uint8_t *data, size_t size) {
    D3DSURFACE_DESC desc;
    D3DLOCKED_RECT lock;
    if (FAILED(texture->GetLevelDesc(level, &desc)))
        return false;
    LevelRows r = level_rows((uint32_t)desc.Format, (int)desc.Width, (int)desc.Height, size);
    if (!r.rows) // a level kept short: as it is
        return true;
    std::vector<uint8_t> shown;
    scaled_level(data, r.rows * r.bytes, dxt1(desc.Format), l.scale, shown);
    if (FAILED(texture->LockRect(level, &lock, nullptr, 0)))
        return false;
    for (size_t y = 0; y < r.rows; y++)
        memcpy((BYTE *)lock.pBits + y * lock.Pitch, shown.data() + y * r.bytes, std::min(r.bytes, (size_t)lock.Pitch));
    texture->UnlockRect(level);
    return true;
}
// Reads a live level's blocks.
static bool read_level(IDirect3DTexture9 *texture, int level, std::vector<uint8_t> &out) {
    D3DSURFACE_DESC desc;
    D3DLOCKED_RECT lock;
    if (FAILED(texture->GetLevelDesc(level, &desc)))
        return false;
    size_t full = tex_level_size((uint32_t)desc.Format, (int)desc.Width, (int)desc.Height), rows = ((desc.Height ? desc.Height : 1) + 3) / 4;
    if (!full || FAILED(texture->LockRect(level, &lock, nullptr, D3DLOCK_READONLY)))
        return false;
    out.resize(full);
    for (size_t y = 0; y < rows; y++)
        memcpy(out.data() + y * (full / rows), (BYTE *)lock.pBits + y * lock.Pitch, std::min(full / rows, (size_t)lock.Pitch));
    texture->UnlockRect(level);
    return true;
}
static std::vector<std::pair<int, int>> level_sizes(IDirect3DTexture9 *texture, uint32_t format) {
    std::vector<std::pair<int, int>> sizes;
    D3DSURFACE_DESC desc;
    for (DWORD i = 0; i < texture->GetLevelCount() && SUCCEEDED(texture->GetLevelDesc(i, &desc)) && (uint32_t)desc.Format == format; i++)
        sizes.emplace_back((int)desc.Width, (int)desc.Height);
    return sizes;
}
// One file level onto the live level of its size (a level the game dropped: nothing to do).
static bool put_file_level(IDirect3DTexture9 *texture, LiveLook &l, const std::vector<std::pair<int, int>> &sizes, int width, int height, const uint8_t *data, size_t size) {
    int i = live_level_of(width, height, sizes);
    if (i == -1)
        return true;
    if (i < 0)
        return false;
    if (!l.base.empty())
        l.base[i].assign(data, data + size);
    static bool told = false; // once a session: what the first texture written is like (lookup, pool, dropped mips)
    D3DSURFACE_DESC desc;
    if (!told && SUCCEEDED(texture->GetLevelDesc(0, &desc))) {
        char line[200];
        snprintf(line, sizeof line, "Live: first texture written: pool %d, %u levels from %ux%u; file level %dx%d is live level %d", (int)desc.Pool,
                 (unsigned)texture->GetLevelCount(), desc.Width, desc.Height, width, height, i);
        log_line(line);
        told = true;
    }
    return write_level(texture, i, l, data, size);
}
bool put_level(const std::string &path, int level, uint32_t format, int width, int height, const uint8_t *data, size_t size) {
    (void)level;
    IDirect3DTexture9 *texture;
    BYTE *resource = find_texture(path, texture);
    bool done = false;
    if (texture && (format == 0x31545844 || format == 0x35545844)) {
        std::vector<std::pair<int, int>> sizes = level_sizes(texture, format);
        done = sizes.size() == texture->GetLevelCount() && put_file_level(texture, look_of(path, texture), sizes, width, height, data, size);
    }
    if (resource)
        release(resource);
    return done;
}
bool put_texture(const std::string &path, const TexInfo &t, const uint8_t *file) {
    IDirect3DTexture9 *texture;
    BYTE *resource = find_texture(path, texture);
    bool done = texture != nullptr;
    if (texture) {
        std::vector<std::pair<int, int>> sizes = level_sizes(texture, t.format);
        LiveLook &l = look_of(path, texture);
        done = sizes.size() == texture->GetLevelCount() && live_level_of(t.width, t.height, sizes) != -2;
        for (int k = 0; done && k < t.mips; k++)
            done = put_file_level(texture, l, sizes, t.width >> k, t.height >> k, file + t.offsets[k], t.sizes[k]);
        if (!done) {
            char line[400];
            snprintf(line, sizeof line, "Live: %s not put: its levels or format differ from the file (%dx%d, %d levels)", path.c_str(), t.width, t.height, t.mips);
            log_line(line);
        }
    }
    if (resource)
        release(resource);
    return done;
}
bool texture_scale(const std::string &path, const float *set, float *get) {
    IDirect3DTexture9 *texture;
    BYTE *resource = find_texture(path, texture);
    if (!texture) {
        if (resource)
            release(resource);
        return false;
    }
    LiveLook &l = look_of(path, texture);
    memcpy(get, l.scale, sizeof l.scale);
    if (set && memcmp(set, l.scale, sizeof l.scale)) {
        bool ok = true;
        if (l.base.empty()) { // the texels as shown now are without a scale
            l.base.resize(texture->GetLevelCount());
            for (size_t i = 0; ok && i < l.base.size(); i++)
                ok = read_level(texture, (int)i, l.base[i]);
        }
        if (ok) {
            memcpy(l.scale, set, sizeof l.scale);
            for (size_t i = 0; i < l.base.size(); i++)
                write_level(texture, (int)i, l, l.base[i].data(), l.base[i].size());
        } else {
            l.base.clear();
            log_line(("Live: " + path + ": its levels do not read, no tint").c_str());
        }
    }
    release(resource);
    return true;
}
// ponytail: stockings' model index swap (RE5 rModel +0xa8) is not traced on Revelations' rModel; not loaded.
int put_model_indices(const std::string &, const std::vector<uint16_t> &, const std::vector<uint16_t> &) { return -2; }
// Render thread only (the stockings and parts frames), so no lock. Keys lower case: the game's names vary in case.
// The live object is kept with the file: a texture loaded anew since (a scene load) is the archive's again.
struct Source {
    std::string file;
    IDirect3DTexture9 *object = nullptr;
    unsigned serial = 0;
};
static std::map<std::string, Source> sources;
static std::string lower_key(std::string s) {
    for (char &ch : s)
        ch = (char)tolower((unsigned char)ch);
    return s;
}
void set_texture_source(const std::string &path, const std::string &file) {
    Source &source = sources[lower_key(path)];
    source.file = file, source.object = game_texture(path), source.serial++;
}
std::string texture_source(const std::string &path, unsigned *serial) {
    auto it = sources.find(lower_key(path));
    bool current = it != sources.end() && it->second.object && it->second.object == game_texture(path);
    if (serial)
        *serial = it == sources.end() ? 0 : it->second.serial;
    return current ? it->second.file : "";
}
bool loaded_texture(const Costume &co, const std::string &path, std::vector<uint8_t> &tex) {
    std::vector<std::string> keys = costume_keys(co);
    for (const std::string &key : keys) {
        std::string file;
        EnterCriticalSection(&redirectLock);
        for (const auto &entry : loaded)
            if (entry.first == key)
                file = entry.second;
        LeaveCriticalSection(&redirectLock);
        std::vector<uint8_t> archive;
        if (file.empty() || !read_file(file, archive))
            continue;
        for (const ArcEntry &e : arc_entries(archive.data(), archive.size()))
            if (e.type == kTexType && !_stricmp(e.path.c_str(), path.c_str()))
                return zlib_inflate(archive.data() + e.offset, e.packed, e.size, tex);
    }
    // Not in the costume's own archives: another one the game read holds it (Excella's figure is her NPC body,
    // uEm85Excella). Their tables say which; only that one is read.
    std::vector<std::string> others;
    EnterCriticalSection(&redirectLock);
    for (const auto &entry : loaded)
        if (std::find(keys.begin(), keys.end(), entry.first) == keys.end() && std::find(others.begin(), others.end(), entry.second) == others.end())
            others.push_back(entry.second);
    LeaveCriticalSection(&redirectLock);
    for (const std::string &file : others)
        for (const ArcEntry &e : archive_table(file))
            if (e.type == kTexType && !_stricmp(e.path.c_str(), path.c_str())) {
                std::vector<uint8_t> archive;
                return read_file(file, archive) && e.offset + e.packed <= archive.size() && zlib_inflate(archive.data() + e.offset, e.packed, e.size, tex);
            }
    return false;
}

// ---- Models ----
// rModel (DTI 0x11e0ea4, vtable 0x10c86b8): its loader 0xa7c750 makes the vertex buffer (+0xa8, an object with the
// IDirect3DVertexBuffer9 at +0x20, managed and write-only) and reads the file's vertices into it as they are, then the
// index buffer (+0xa4). The same offsets as Resident Evil 6's. Another body shape is other vertices alone (shape.h).
static const uintptr_t kModelDti = 0x11e0ea4, kModelVtable = 0x10c86b8, kVertexObjectVtable = 0x10db9e0;
static const unsigned kModelVertices = 0x90, kModelIndices = 0x94, kModelVertexBytes = 0xa0, kModelIndexObject = 0xa4, kModelVertexObject = 0xa8, kObjectBuffer = 0x20;
static const Anchor kModelAnchors[] = {
    {0x10c86c8, 4, "\x00\xc0\xa7\x00"},             // rModel vtable: its getDTI
    {0xa7c8b8, 6, "\x89\x86\x90\x00\x00\x00"}, // +0x90: vertex count
    {0xa7c8ce, 6, "\x89\x96\x94\x00\x00\x00"}, // +0x94: index count
    {0xa7c8c2, 6, "\x89\x8e\xa0\x00\x00\x00"}, // +0xa0: vertex bytes
    {0xa7ccb3, 6, "\x89\x86\xa8\x00\x00\x00"}, // +0xa8: vertex buffer object
    {0xd358c9, 6, "\xc7\x06\xe0\xb9\x0d\x01"}, // the object's vtable
};
static void *d3dVertexVtable;
static bool models_ready() {
    static int models = 0; // 0 not checked, 1 ready, -1 off
    if (!live_ready())
        return false;
    IDirect3DVertexBuffer9 *probe = nullptr;
    if (!models) {
        models = -1;
        if (code_as_known(kModelAnchors, "Live body shape") && SUCCEEDED(liveDevice->CreateVertexBuffer(32, D3DUSAGE_WRITEONLY, 0, D3DPOOL_MANAGED, &probe, nullptr)) && probe)
            d3dVertexVtable = *(void **)probe, probe->Release(), models = 1;
    }
    return models == 1;
}
static BYTE *find_model(const std::string &path) {
    void *manager = models_ready() ? *(void **)kResourceManager : nullptr;
    return manager ? ((FindFn)kResourceFind)(manager, (void *)kModelDti, path.c_str(), kFindOnly) : nullptr;
}
// Loaded to the end: the loader makes the index buffer once the vertices are read.
static bool model_whole(BYTE *m) { return readable(m, kModelVertexObject + 4) && *(uintptr_t *)m == kModelVtable && *(BYTE **)(m + kModelIndexObject) && *(BYTE **)(m + kModelVertexObject); }
LiveModel live_model(const std::string &path) {
    if (!models_ready())
        return LiveModel::Off;
    BYTE *m = find_model(path);
    const bool whole = m && model_whole(m);
    if (m)
        release(m);
    return whole ? LiveModel::Loaded : LiveModel::Missing;
}
// The loaded model's vertices replaced; empty, or why not.
std::string put_vertices(const std::string &path, uint32_t vertices, uint32_t indices, const std::vector<uint8_t> &data) {
    BYTE *m = find_model(path);
    if (!m)
        return "not loaded";
    std::string why;
    if (!model_whole(m))
        why = "not a loaded model";
    else if (*(uint32_t *)(m + kModelVertices) != vertices || *(uint32_t *)(m + kModelIndices) != indices || *(uint32_t *)(m + kModelVertexBytes) != data.size())
        why = "another model is loaded under that name";
    else {
        BYTE *object = *(BYTE **)(m + kModelVertexObject);
        auto *buffer = readable(object, kObjectBuffer + 4) && *(uintptr_t *)object == kVertexObjectVtable ? *(IDirect3DVertexBuffer9 **)(object + kObjectBuffer) : nullptr;
        D3DVERTEXBUFFER_DESC desc{};
        void *rows = nullptr;
        if (!buffer || !readable(buffer, 4) || *(void **)buffer != d3dVertexVtable || FAILED(buffer->GetDesc(&desc)) || desc.Pool != D3DPOOL_MANAGED || desc.Size < data.size())
            why = "its vertex buffer is not as expected";
        else if (FAILED(buffer->Lock(0, (UINT)data.size(), &rows, 0)) || !rows)
            why = "the vertex buffer does not lock";
        else {
            memcpy(rows, data.data(), data.size());
            buffer->Unlock();
        }
    }
    release(m);
    return why;
}
