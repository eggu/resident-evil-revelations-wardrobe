// The figure viewer's lights, dimmed. Every figure archive carries its own schedulers (id\figdata\figNN\fig_light and
// fig_main, SDL files) whose light nodes hold colour tracks; their RGB is scaled in place (alpha, directions and the
// tone map stay), so a figure is lit like the same figure at a lower intensity. Pure, for tests/test_figure_light.cpp.
//
// SDL: "SDL\0", u16 version, u16 entry count, ..., u32 string table offset at 0x10; entries of 24 bytes from 0x14:
// u8 type, u8 sub, u16 key count, u32 parent entry, u32 name (string offset), u32, u32 key offset, u32 value offset.
// An object node (type 2) has its class hash at +12. A colour track (type 7, sub 21) holds count RGBA floats; a
// hemisphere light's ground colour (mRevColor) is a vector (type 7, sub 20) of the same 16 bytes.
#pragma once
#include <algorithm>
#include <cmath>
#include <map>
#include "stocking_model.h"
namespace figure_light {
static const uint32_t kSchedulerType = 0x4c0db839, kPoseType = 0x76820d81; // a figure's pose: id\figdata\figNN\figNN, an LMT
// One light's setting by its node's name (HemiSphereLight, Infinit_main, Infinit_Back...): a factor on its strength and
// one per colour channel, on top of the overall level, and a turn of its direction (mDir) round the vertical (yaw) and
// up or down (pitch), in degrees.
struct Light { float k = 1, rgb[3] = {1, 1, 1}, yaw = 0, pitch = 0; };
static const uint32_t kModelUnit = 0x45a468ee; // a figure scene's plain model: its stand and backdrop, or a prop
static const char *const kStand = "om0019";      // the stand's units are named after its model
using Lights = std::map<std::string, Light>;
static const uint32_t kInfinite = 0x5982031d, kHemisphere = 0x60c10879, kPoint = 0x49a43f8e;
// A light direction turned round the vertical by `yaw` and up or down by `pitch` (degrees), its length kept.
inline void turn(float& x, float& y, float& z, float yaw, float pitch) {
    float len=std::sqrt(x*x+y*y+z*z);
    if(!(len>0)) return;
    float az=std::atan2(x,z)+yaw*3.14159265f/180, el=std::asin(std::clamp(y/len,-1.0f,1.0f))+pitch*3.14159265f/180;
    el=std::clamp(el,-1.55f,1.55f);
    x=len*std::cos(el)*std::sin(az),y=len*std::sin(el),z=len*std::cos(el)*std::cos(az);
}
// Scales the light colours of one SDL file (each light also by its own setting, if any); returns how many colour values
// were scaled (0: not an SDL this reads). `d` may be the copy a loaded scheduler keeps in memory: `size` is how far it
// may be read, and its offsets may have become addresses within it; anything that is neither is skipped. `found`, if
// given, receives the lights' names in order.
inline int scale(uint8_t* d, size_t size, float k, const Lights* lights = nullptr, std::vector<std::string>* found = nullptr) {
    auto raw=[&](size_t p) { uint32_t v=0; if(p+4<=size) memcpy(&v,d+p,4); return v; };
    auto word=[&](size_t p) { uint32_t v=raw(p); uintptr_t base=(uintptr_t)d; return v<size?(size_t)v:v-base<size?(size_t)(v-base):SIZE_MAX; };
    auto half=[&](size_t p) { return p+2<=size?(unsigned)(d[p]|(d[p+1]<<8)):0u; };
    if(size<0x14 || memcmp(d,"SDL\0",4)) return 0;
    size_t n=half(6), strings=word(0x10);
    if(strings>size || n>(size-0x14)/24) return 0;
    auto name=[&](uint32_t at) { size_t p=strings+at; return p<size?std::string((const char*)d+p,strnlen((const char*)d+p,size-p)):std::string(); };
    int count=0;
    for(size_t i=0;i<n;i++) {
        size_t o=0x14+i*24;
        unsigned type=d[o],sub=d[o+1],values=half(o+2);
        size_t parent=raw(o+4),at=word(o+20);
        if(parent>=n && (parent=word(o+4))!=SIZE_MAX) parent=parent>=0x14 && (parent-0x14)%24==0?(parent-0x14)/24:SIZE_MAX;
        if(type!=7 || (sub!=21 && sub!=20) || parent>=n || d[0x14+parent*24]!=2) continue;
        uint32_t cls=raw(0x14+parent*24+12);
        if(cls!=kInfinite && cls!=kHemisphere && cls!=kPoint) continue;
        std::string key=name(word(o+8));
        if(at>size || values>(size-at)/16) continue;
        std::string light=name(word(0x14+parent*24+8));
        Light own;
        if(lights && lights->count(light)) own=lights->at(light);
        if(sub==20 && key=="mDir" && (own.yaw!=0 || own.pitch!=0)) { // turned as asked, its length kept
            for(size_t v=0;v<values;v++) {
                float x,y,z;memcpy(&x,d+at+v*16,4);memcpy(&y,d+at+v*16+4,4);memcpy(&z,d+at+v*16+8,4);
                turn(x,y,z,own.yaw,own.pitch);
                memcpy(d+at+v*16,&x,4);memcpy(d+at+v*16+4,&y,4);memcpy(d+at+v*16+8,&z,4);
            }
            count+=(int)values;
            continue;
        }
        if(!(sub==21 && key=="mColor") && !(sub==20 && key=="mRevColor")) continue;
        if(found && std::find(found->begin(),found->end(),light)==found->end()) found->push_back(light);
        for(size_t v=0;v<values;v++) for(int c=0;c<3;c++) {
            float f;memcpy(&f,d+at+v*16+c*4,4);
            if(std::isfinite(f)) f*=k*own.k*own.rgb[c];
            memcpy(d+at+v*16+c*4,&f,4);
        }
        count+=(int)values;
    }
    return count;
}
inline int scale(std::vector<uint8_t>& d, float k, const Lights* lights = nullptr) { return scale(d.data(), d.size(), k, lights); }
// The lights a figure archive's fig_light scheduler names, in order.
inline std::vector<std::string> names(const std::vector<uint8_t>& arc) {
    std::vector<std::string> out;
    for(const ArcEntry& e:arc_entries(arc.data(),arc.size())) {
        std::vector<uint8_t> data;
        if(e.type==kSchedulerType && e.path.size()>9 && !e.path.compare(e.path.size()-9,9,"fig_light") && zlib_inflate(arc.data()+e.offset,e.packed,e.size,data))
            scale(data.data(),data.size(),1,nullptr,&out);
    }
    return out;
}
// Where a light of a figure's fig_light (or fig_main: the stage's lights) is, as its scheduler first has it: the
// direction towards it (mDir; a hemisphere light's sky) or, for a point light, its place (mPos); and its colour
// (mColor; a hemisphere's ground colour mRevColor second) unscaled. Neither place nor direction: `has` is 0.
struct Base { int has = 0; float v[3] = {0, 0, 0}; int colours = 0; float colour[2][3] = {}; }; // has: 1 a direction, 2 a place
inline std::map<std::string, Base> bases(const std::vector<uint8_t>& arc) {
    std::map<std::string, Base> out;
    for(const ArcEntry& e:arc_entries(arc.data(),arc.size())) {
        std::vector<uint8_t> d;
        bool light=e.path.size()>9 && !e.path.compare(e.path.size()-9,9,"fig_light"), stage=e.path.size()>8 && !e.path.compare(e.path.size()-8,8,"fig_main");
        if(e.type!=kSchedulerType || !(light || stage) || !zlib_inflate(arc.data()+e.offset,e.packed,e.size,d)) continue;
        auto raw=[&](size_t p) { uint32_t v=0; if(p+4<=d.size()) memcpy(&v,d.data()+p,4); return v; };
        size_t size=d.size(), n=size<0x14?0:d[6]|(d[7]<<8), strings=raw(0x10);
        if(size<0x14 || memcmp(d.data(),"SDL\0",4) || strings>size || n>(size-0x14)/24) continue;
        auto name=[&](size_t a) { size_t p=strings+a; return p<size?std::string((const char*)d.data()+p,strnlen((const char*)d.data()+p,size-p)):std::string(); };
        for(size_t i=0;i<n;i++) {
            size_t o=0x14+i*24, parent=raw(o+4), at=raw(o+20);
            if(d[o]!=7 || (d[o+1]!=20 && d[o+1]!=21) || !(d[o+2]|(d[o+3]<<8)) || parent>=n || d[0x14+parent*24]!=2 || at>size || size-at<12) continue;
            uint32_t cls=raw(0x14+parent*24+12);
            if(cls!=kInfinite && cls!=kHemisphere && cls!=kPoint) continue;
            std::string key=name(raw(o+8));
            Base& b=out[name(raw(0x14+parent*24+8))];
            if(d[o+1]==21 && key=="mColor" && !(b.colours&1)) b.colours|=1, memcpy(b.colour[0],d.data()+at,12);
            if(d[o+1]==20 && key=="mRevColor" && !(b.colours&2)) b.colours|=2, memcpy(b.colour[1],d.data()+at,12);
            int has=d[o+1]!=20 ? 0 : key=="mDir" && cls!=kPoint ? 1 : key=="mPos" && cls==kPoint ? 2 : 0;
            if(has && !b.has) b.has=has, memcpy(b.v,d.data()+at,12);
        }
    }
    return out;
}
// What a bound live light unit is given: its colour(s), the archive's times the level (not a stage light's) and its
// setting's strength and channels, and for a direction light its direction turned by the setting, unit length.
struct Live { int colours = 0; float colour[2][3] = {}; bool hasDir = false; float dir[3] = {}; };
inline Live live(const Base& b, const Light& s, float level, bool stage) {
    Live out; out.colours=b.colours;
    float k=(stage?1:level)*s.k;
    for(int part=0;part<2;part++) for(int c=0;c<3;c++) out.colour[part][c]=b.colour[part][c]*k*s.rgb[c];
    if(b.has!=1) return out;
    float d[3]={b.v[0],b.v[1],b.v[2]};
    turn(d[0],d[1],d[2],s.yaw,s.pitch);
    float len=std::sqrt(d[0]*d[0]+d[1]*d[1]+d[2]*d[2]);
    if(!(len>0)) return out;
    out.hasDir=true;
    for(int c=0;c<3;c++) out.dir[c]=d[c]/len;
    return out;
}
// Hides a scene's plain model units (their mScale to 0): scenery (the floor, om0019 and its pieces in every figure) and/or
// props (any other: what the figure holds). Returns how many were hidden. The figure is parented to the floor and takes
// its transform, so the floor itself is hidden with floorless() instead.
inline int hide(std::vector<uint8_t>& sdl, bool props, bool scenery) {
    uint8_t* d=sdl.data(); size_t size=sdl.size();
    auto raw=[&](size_t p) { uint32_t v=0; if(p+4<=size) memcpy(&v,d+p,4); return v; };
    if((!props && !scenery) || size<0x14 || memcmp(d,"SDL\0",4)) return 0;
    size_t n=d[6]|(d[7]<<8), strings=raw(0x10);
    if(strings>size || n>(size-0x14)/24) return 0;
    auto name=[&](uint32_t a) { size_t p=strings+a; return p<size?std::string((const char*)d+p,strnlen((const char*)d+p,size-p)):std::string(); };
    int hidden=0;
    for(size_t u=0;u<n;u++) {
        size_t o=0x14+u*24;
        if(d[o]!=2 || raw(o+12)!=kModelUnit) continue;
        bool stand=!name(raw(o+8)).compare(0,6,kStand);
        if(stand ? !scenery : !props) continue;
        std::vector<size_t> scales;
        for(size_t i=0;i<n;i++) {
            size_t c=0x14+i*24;
            if(i==u || raw(c+4)!=u || d[c]==2 || d[c]==1) continue; // its own properties only
            if(name(raw(c+8))=="mScale" && d[c]==7 && d[c+1]==20) scales.push_back(c);
        }
        for(size_t c:scales) {
            size_t at=raw(c+20), values=d[c+2]|(d[c+3]<<8);
            if(at>size || values>(size-at)/16) continue;
            for(size_t v=0;v<values;v++) for(int k=0;k<3;k++) { float zero=0; memcpy(d+at+v*16+k*4,&zero,4); }
        }
        hidden+=!scales.empty();
    }
    return hidden;
}
// A figure scene's characters (units of kActor): the model each draws and the motion of the figure's LMT it holds, at
// which frame (the first entries of mMotion's mMotionNo and mFrame). Two-character figures keep both in one LMT. A
// character is parented to the stand (mpParent) and placed on it by mOffsetPos: its keys (offsetAt, `offsets` of them)
// are where height() lifts it; figures already use its y for that (fig15 0.5, fig23 -0.7, fig27 -13).
static const uint32_t kActor = 0x3292cecc;
struct Actor { std::string unit, model; uint32_t motion = 0; float frame = 0; size_t motionAt = 0, frameAt = 0, offsetAt = 0, offsets = 0; uint32_t lightGroup = 0; };
inline std::vector<Actor> actors(const std::vector<uint8_t>& sdl) {
    const uint8_t* d=sdl.data(); size_t size=sdl.size();
    auto raw=[&](size_t p) { uint32_t v=0; if(p+4<=size) memcpy(&v,d+p,4); return v; };
    std::vector<Actor> out;
    if(size<0x14 || memcmp(d,"SDL\0",4)) return out;
    size_t n=d[6]|(d[7]<<8), strings=raw(0x10);
    if(strings>size || n>(size-0x14)/24) return out;
    auto name=[&](size_t a) { size_t p=strings+a; return p<size?std::string((const char*)d+p,strnlen((const char*)d+p,size-p)):std::string(); };
    for(size_t u=0;u<n;u++) {
        if(d[0x14+u*24]!=2 || raw(0x14+u*24+12)!=kActor) continue;
        Actor a; a.unit=name(raw(0x14+u*24+8));
        for(size_t i=0;i<n;i++) {
            size_t c=0x14+i*24;
            if(i==u || raw(c+4)!=u) continue;
            std::string key=name(raw(c+8));
            if(key=="mpModel" && d[c]==11) a.model=name(raw(raw(c+20))+4); // a resource: its type, then its path
            if(key=="mLightGroup" && d[c]==6 && (d[c+2]|(d[c+3]<<8)) && raw(c+20)<=size-4) a.lightGroup=raw(raw(c+20));
            if(key=="mOffsetPos" && d[c]==7 && d[c+1]==20) {
                size_t at=raw(c+20), count=d[c+2]|(d[c+3]<<8);
                if(at<=size && count<=(size-at)/16) a.offsetAt=at, a.offsets=count;
            }
            if(key!="mMotion" || d[c]!=5) continue;
            for(size_t j=0;j<n;j++) {
                size_t m=0x14+j*24;
                if(raw(m+4)!=i || (d[m+2]|(d[m+3]<<8))==0 || raw(m+20)+4>size) continue;
                std::string k=name(raw(m+8));
                if(k=="mMotionNo") a.motionAt=raw(m+20), a.motion=raw(a.motionAt);
                if(k=="mFrame") { a.frameAt=raw(m+20); uint32_t f=raw(a.frameAt); memcpy(&a.frame,&f,4); }
            }
        }
        out.push_back(a);
    }
    return out;
}
// The light groups a figure's characters are lit by: every bit of their mLightGroup (fig_main). Groups are bit masks: a
// light lights a model when its mGroup shares a bit with the model's mLightGroup (figures carry light groups such as
// 125 and 127). 0: none found.
inline uint32_t lit_group(const std::vector<uint8_t>& arc) {
    uint32_t lit=0;
    for(const ArcEntry& e:arc_entries(arc.data(),arc.size())) {
        std::vector<uint8_t> d;
        if(e.type!=kSchedulerType || e.path.size()<8 || e.path.compare(e.path.size()-8,8,"fig_main") || !zlib_inflate(arc.data()+e.offset,e.packed,e.size,d)) continue;
        for(const Actor& a:actors(d)) lit|=a.lightGroup;
    }
    return lit;
}
// Which of the viewer's stage point lights (the top menu's, by their mGroup) lights the figure: the first whose group
// shares a bit with `lit`. -1: none.
inline int stage_point(uint32_t lit, const std::vector<uint32_t>& pointGroups) {
    for(size_t i=0;i<pointGroups.size();i++) if(pointGroups[i]&lit) return (int)i;
    return -1;
}
// What a figure archive is made with: the light level and each light's setting, a pose (another figure's LMT,
// unpacked, and which of its motions at which frame its first character takes) and what to hide.
// `height` lifts the first character on its stand, in model units.
struct Finish { float k = 1; Lights lights; std::vector<uint8_t> pose; uint32_t motion = 0; float frame = 0, height = 0; bool hideProps = false, hideScenery = false; };
// Lifts a scene's first character by `by` (each key of its mOffsetPos y); returns how many keys moved.
inline int height(std::vector<uint8_t>& sdl, float by) {
    std::vector<Actor> cast=actors(sdl);
    if(by==0 || cast.empty()) return 0;
    for(size_t v=0;v<cast[0].offsets;v++) {
        float y; memcpy(&y,sdl.data()+cast[0].offsetAt+v*16+4,4);
        y+=by; memcpy(sdl.data()+cast[0].offsetAt+v*16+4,&y,4);
    }
    return (int)cast[0].offsets;
}
inline std::vector<uint8_t> finish(const std::vector<uint8_t>& arc, const Finish& f) {
    float k=f.k; const Lights& lights=f.lights; const std::vector<uint8_t>& pose=f.pose;
    std::vector<ArcEntry> entries=arc_entries(arc.data(),arc.size());
    std::vector<std::vector<uint8_t>> packed;
    std::vector<ArcPiece> pieces;
    packed.reserve(entries.size()+1);
    bool lit=k!=1 || !lights.empty();
    int changed=0;
    for(const ArcEntry& e:entries) {
        std::vector<uint8_t> data;
        bool posed=!pose.empty() && e.type==kPoseType;
        bool scene=e.type==kSchedulerType && e.path.find("\\figdata\\")!=std::string::npos && (lit || f.hideProps || f.hideScenery);
        if(e.type==kSchedulerType && (!pose.empty() || f.height!=0) && e.path.find("\\figdata\\")!=std::string::npos) scene=true;
        if(scene && zlib_inflate(arc.data()+e.offset,e.packed,e.size,data)) {
            int n=lit?scale(data,k,&lights):0;
            n+=height(data,f.height);
            n+=hide(data,f.hideProps,false); // the floor is hidden in its own archive (floorless): the figure stands on it
            if(!pose.empty()) { // the first character takes the borrowed motion and frame
                std::vector<Actor> cast=actors(data);
                if(!cast.empty() && cast[0].motionAt && cast[0].frameAt) {
                    memcpy(data.data()+cast[0].motionAt,&f.motion,4), memcpy(data.data()+cast[0].frameAt,&f.frame,4);
                    n++;
                }
            }
            scene=n>0;
        }
        if(posed || scene) {
            changed++;
            packed.push_back(stocking_model::pack(posed?pose:data));
            ArcEntry replaced=e;replaced.offset=0;replaced.packed=packed.back().size();
            if(posed) replaced.size=pose.size(),replaced.sizeField=(e.sizeField&0xe0000000u)|(uint32_t)pose.size();
            pieces.push_back({replaced,packed.back().data()});
            continue;
        }
        pieces.push_back({e,arc.data()});
    }
    return changed?arc_write(pieces):std::vector<uint8_t>();
}
inline std::vector<uint8_t> patch(const std::vector<uint8_t>& arc, float k) { Finish f; f.k = k; return finish(arc, f); }
// The floor's archive (uOm0019.arc) with its model drawn as a point: the bounding box the int16 positions are scaled into
// (0x60 low, 0x70 high) closed to its low corner. Its joints and transforms stay, so a figure on it keeps its place.
inline std::vector<uint8_t> floorless(const std::vector<uint8_t>& arc) {
    std::vector<ArcEntry> entries=arc_entries(arc.data(),arc.size());
    std::vector<std::vector<uint8_t>> packed;
    std::vector<ArcPiece> pieces;
    packed.reserve(entries.size());
    int changed=0;
    for(const ArcEntry& e:entries) {
        std::vector<uint8_t> data;
        if(e.type==0x58a15856u && zlib_inflate(arc.data()+e.offset,e.packed,e.size,data) && data.size()>0x80 && !memcmp(data.data(),"MOD\0",4)) {
            memcpy(data.data()+0x70,data.data()+0x60,12);
            packed.push_back(stocking_model::pack(data));
            ArcEntry replaced=e;replaced.offset=0;replaced.packed=packed.back().size();
            pieces.push_back({replaced,packed.back().data()});
            changed++;
            continue;
        }
        pieces.push_back({e,arc.data()});
    }
    return changed?arc_write(pieces):std::vector<uint8_t>();
}
}
