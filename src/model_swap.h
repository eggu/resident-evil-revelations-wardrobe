// A variant's model put on the running game in place of the loaded one (live.cpp apply_swap): only when the swap
// keeps everything else the player is bound to (motions, cloth and joints come from shared resources), so the skeleton
// must be byte for byte the same. The model is loaded under a path of its own (the game keeps one resource per path).
// Pure, for tests/test_model_swap.cpp.
#pragma once
#include <algorithm>
#include <string>
#include <vector>
#include "stocking_model.h"
namespace model_swap {
// The texture names a MOD lists; empty when it is not a MOD this reads.
inline std::vector<std::string> textures(const std::vector<uint8_t>& b) {
    using stocking_model::word;
    std::vector<std::string> out;
    if(b.size()<0x80 || memcmp(b.data(),"MOD\0",4) || b[4]!=0x9c) return out;
    size_t n=word(b,0x20), at=word(b,0x34);
    if(at>b.size() || n>(b.size()-at)/64) return out;
    for(size_t i=0;i<n;i++) out.emplace_back((const char*)b.data()+at+i*64,strnlen((const char*)b.data()+at+i*64,64));
    return out;
}
// Whether `fresh` may replace `loaded` on a live player: the same skeleton, i.e. joint count, joint records (24 bytes
// each) and their two matrices (64 bytes each) byte for byte. What follows them (bone maps, groups) belongs to the
// model's own meshes and may differ; so may its textures (new_textures).
inline bool swappable(const std::vector<uint8_t>& loaded, const std::vector<uint8_t>& fresh) {
    using stocking_model::word;
    if(textures(loaded).empty() || textures(fresh).empty()) return false;
    size_t n=stocking_model::half(loaded,6), at=word(loaded,0x2c), size=n*(24+128);
    return n && n==stocking_model::half(fresh,6) && at>=0x80 && word(fresh,0x2c)==at && at+size<=loaded.size() && at+size<=fresh.size() &&
           !memcmp(loaded.data()+at,fresh.data()+at,size);
}
// The textures `fresh` names that `loaded` does not: the game has not loaded them, so they are served with the model.
inline std::vector<std::string> new_textures(const std::vector<uint8_t>& loaded, const std::vector<uint8_t>& fresh) {
    std::vector<std::string> was=textures(loaded), out;
    for(const std::string& t:textures(fresh)) if(std::find(was.begin(),was.end(),t)==was.end()) out.push_back(t);
    return out;
}
// The path the fresh model is loaded under: its own path with a tag from its bytes, so another variant gets another.
inline std::string tagged_path(const std::string& path, const std::vector<uint8_t>& model) {
    uint32_t h=2166136261u;
    for(uint8_t v:model) h=(h^v)*16777619u;
    char tag[16];snprintf(tag,sizeof tag,"_wd%08x",h);
    return path+tag;
}
}
