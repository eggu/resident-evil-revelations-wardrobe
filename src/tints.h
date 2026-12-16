// Pure tint logic (no Windows calls) so tests/test_tints.cpp can run on the host.
// A tint is an RGB multiplier over a texture's colour scale as its file loads it; alpha stays as loaded.
#pragma once
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

static const float kTintMax = 4;

inline float tint_clamp(float v) { return v < 0 ? 0 : v > kTintMax ? kTintMax : v; }
// The picker shows a normal 0..1 colour; brightness keeps existing HDR multipliers losslessly.
inline float tint_colour(const float rgb[3],float colour[3]) {
    float brightness=std::fmax(rgb[0],std::fmax(rgb[1],rgb[2]));
    for(int i=0;i<3;i++) colour[i]=brightness>0?rgb[i]/brightness:1;
    return brightness;
}
// Opacity mixes the multiplier with 1 (the texture as loaded): 0 keeps the original colours, 1 the full filter.
inline void tint_from_colour(const float colour[3],float brightness,float rgb[3],float opacity=1) {
    for(int i=0;i<3;i++) rgb[i]=tint_clamp(1+(colour[i]*brightness-1)*opacity);
}
// New values keep the chosen colour, including grey/black, separate from brightness; a fifth value is the opacity
// (0..1), absent at 1; a last word "paint" repaints the map's texels (tint_paint.h). Old triples and four-value lines still load.
inline bool tint_controls_parse(const std::string &text, float colour[3], float &brightness, float rgb[3], float *opacity=nullptr, bool *paint=nullptr) {
    float values[5],mix=1; const char *p=text.c_str();int count=0;
    while(count<5) {
        char *end;float v=strtof(p,&end);if(end==p) break;
        if(!std::isfinite(v)) return false;
        values[count++]=v;p=end;
    }
    while(*p==' ' || *p=='\t') p++;
    bool painted=count>=4 && !strcmp(p,"paint");
    if((*p && !painted) || count<3) return false;
    if(paint) *paint=painted;
    if(count==3) {
        for(int i=0;i<3;i++) rgb[i]=tint_clamp(values[i]);
        brightness=tint_colour(rgb,colour);
        if(brightness<=1) {
            for(int i=0;i<3;i++) colour[i]=rgb[i];
            brightness=1;
        }
    } else {
        for(int i=0;i<3;i++) { if(values[i]<0 || values[i]>1) return false;colour[i]=values[i]; }
        if(values[3]<0 || values[3]>kTintMax) return false;
        if(count==5 && (values[4]<0 || values[4]>1)) return false;
        brightness=values[3];mix=count==5?values[4]:1;tint_from_colour(colour,brightness,rgb,mix);
    }
    if(opacity) *opacity=mix;
    return true;
}
inline std::string tint_controls_format(const float colour[3],float brightness,float opacity=1,bool paint=false) {
    char value[112];
    if(paint) snprintf(value,sizeof value,"%.6f %.6f %.6f %.6f %.6f paint",colour[0],colour[1],colour[2],brightness,opacity<0?0:opacity);
    else if(opacity<1) snprintf(value,sizeof value,"%.6f %.6f %.6f %.6f %.6f",colour[0],colour[1],colour[2],brightness,opacity<0?0:opacity);
    else snprintf(value,sizeof value,"%.6f %.6f %.6f %.6f",colour[0],colour[1],colour[2],brightness);
    return value;
}

inline std::string tint_format(const float rgb[3]) {
    char text[64];
    snprintf(text, sizeof text, "%.3f %.3f %.3f", rgb[0], rgb[1], rgb[2]);
    return text;
}
// The scale to put on the live texture: the loaded scale times the tint, alpha as loaded.
inline void tint_apply(const float base[4], const float rgb[3], float out[4]) {
    for (int i = 0; i < 3; i++)
        out[i] = base[i] * rgb[i];
    out[3] = base[3];
}
// INI section of a costume's tints; keys are texture names, values "r g b".
inline std::string tint_section(const std::string &character, const std::string &costume) { return "Tint " + character + "/" + costume; }
// Splits a "key=value" line as GetPrivateProfileSection returns it.
inline bool ini_pair(const std::string &line, std::string &key, std::string &value) {
    size_t eq = line.find('=');
    if (eq == std::string::npos || eq == 0)
        return false;
    key = line.substr(0, eq), value = line.substr(eq + 1);
    return true;
}
// A texture the panel offers: a costume's colour (base) map. Every texture in a diffuse slot of the player models is
// named *_BM; the rest (_NM normals, _MM/_CM masks, _DM/_HQ details) change lighting, not colour, and effect\ maps are
// not the costume's.
inline bool tint_texture(const std::string &path) {
    // Revelations' costume maps are model\chara\pl\... and model\chara\np\... (O'Brian and the others), *_BM.
    size_t n = path.size();
    return (path.compare(0, 15, "model\\chara\\pl\\") == 0 || path.compare(0, 15, "model\\chara\\np\\") == 0) && n > 3 && path[n - 3] == '_' &&
           (path[n - 2] | 32) == 'b' && (path[n - 1] | 32) == 'm';
}
// The textures a MOD's materials draw as their diffuse (colour) map (texture index at material+24, 1-based),
// effect maps aside; empty when it is not a MOD this reads. Mods name their maps freely (path\to_textures\ShevaBodyBM, HAIRD),
// and keep the game's *_BM maps in the archive unused, so the panel lists what the models draw.
inline std::vector<std::string> diffuse_textures(const std::vector<uint8_t> &b) {
    auto word = [&](size_t p) { uint32_t v = 0; if (p + 4 <= b.size()) memcpy(&v, b.data() + p, 4); return v; };
    std::vector<std::string> out;
    if (b.size() < 0x80 || memcmp(b.data(), "MOD\0", 4) || b[4] != 0x9c)
        return out;
    size_t nt = word(0x20), to = word(0x34), nm = b[10] | (b[11] << 8);
    if (to > b.size() || nt > (b.size() - to) / 64 || nm > (b.size() - to - nt * 64) / 160)
        return out;
    for (size_t m = 0; m < nm; m++) {
        size_t t = word(to + nt * 64 + m * 160 + 24);
        if (!t || t > nt)
            continue;
        const char *p = (const char *)b.data() + to + (t - 1) * 64;
        std::string name(p, strnlen(p, 64));
        if (name.compare(0, 7, "effect\\") && std::find(out.begin(), out.end(), name) == out.end())
            out.push_back(name);
    }
    return out;
}
// Length of the folder (through its last backslash) every path shares, to show the rest as the texture's name.
inline size_t common_folder(const std::vector<std::string> &paths) {
    if (paths.empty())
        return 0;
    size_t n = paths[0].size();
    for (const std::string &p : paths) {
        size_t i = 0;
        while (i < n && i < p.size() && p[i] == paths[0][i])
            i++;
        n = i;
    }
    size_t slash = paths[0].rfind('\\', n ? n - 1 : 0);
    return slash == std::string::npos ? 0 : slash + 1;
}
