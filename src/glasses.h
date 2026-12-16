// Hides a costume's glasses in its MOD: their meshes keep their counts but every strip index becomes the first one, so
// they draw nothing. A glasses mesh is one whose material's diffuse texture is listed (lens first, then the frame's
// textures; a texture-less material right after a listed one is its companion pass) and that lies entirely in a box
// around the lens. The frame's textures also cover other meshes (Business: shoes, chest, a hand item), and the eyes
// sit inside the box: the texture list keeps the eyes, the box keeps the rest. Pure, for tests/test_glasses.cpp.
#pragma once
#include <algorithm>
#include <cfloat>
#include "stocking_model.h"
namespace glasses {
// Margins around the lens (model units, about cm): temples reach back to the ears and the frame rims stand out.
static const float kSide = 2.5f, kHeight = 1.2f, kBack = 12, kFront = 0.5f;
struct Box { float lo[3] = {FLT_MAX, FLT_MAX, FLT_MAX}, hi[3] = {-FLT_MAX, -FLT_MAX, -FLT_MAX}; };
// The box of a mesh's vertices; false when the mesh does not fit the file.
inline bool mesh_box(const std::vector<uint8_t>& b, size_t entry, Box& box) {
    using namespace stocking_model;
    size_t vo=word(b,0x3c), io=word(b,0x44), stride=b[entry+8], vb=word(b,entry+20), start=word(b,entry+28), count=word(b,entry+32);
    if(stride<6 || io>b.size() || start>(b.size()-io)/2 || count>(b.size()-io-start*2)/2) return false;
    float lo[3],hi[3];memcpy(lo,b.data()+0x60,12);memcpy(hi,b.data()+0x70,12);
    for(size_t k=0;k<count;k++) {
        size_t v=vo+vb+(size_t)half(b,io+(start+k)*2)*stride;
        if(v>b.size() || b.size()-v<6) return false;
        for(int a=0;a<3;a++) {
            float p=lo[a]+(int16_t)half(b,v+a*2)/32767.0f*(hi[a]-lo[a]);
            box.lo[a]=std::min(box.lo[a],p), box.hi[a]=std::max(box.hi[a],p);
        }
    }
    return true;
}
// A costume's glasses textures: its stockings data's [Glasses] list when it has one, else the ones known here (as
// tools/leg_costumes.py lists them), so the glasses can be hidden without any stockings data.
inline std::vector<std::string> textures_for(const std::vector<std::string>& listed, const std::string& character, const std::string& costume) {
    if(!listed.empty()) return listed;
    if(character=="sheva" && costume=="Business")
        return {"pawn\\pl\\pl21\\model\\pl0f00_megane_BM","pawn\\pl\\pl21\\model\\pl0f00_suit_BM","pawn\\pl\\pl21\\model\\pl0f00_Eqip_BM"};
    return {};
}
// The model's index section as the game copies it into its index buffer: 16-bit indices from the header's offset to the end.
inline std::vector<uint16_t> indices(const std::vector<uint8_t>& b) {
    size_t io=stocking_model::word(b,0x44);
    std::vector<uint16_t> out;
    if(b.size()<0x80 || memcmp(b.data(),"MOD\0",4) || io<0x80 || io>b.size()) return out;
    out.resize((b.size()-io)/2);
    if(!out.empty()) memcpy(out.data(),b.data()+io,out.size()*2);
    return out;
}
// textures: the lens texture first, then the frame's. Returns how many meshes were hidden; 0 leaves the bytes as they were.
inline int hide(std::vector<uint8_t>& b, const std::vector<std::string>& textures) {
    using namespace stocking_model;
    if(textures.empty() || b.size()<0x80 || memcmp(b.data(),"MOD\0",4) || b[4]!=0x9c) return 0;
    size_t nt=word(b,0x20), to=word(b,0x34), mo=word(b,0x38), io=word(b,0x44), nm=half(b,10), meshes=half(b,8);
    if(to>b.size() || nt>(b.size()-to)/64) return 0;
    size_t mats=to+nt*64;
    if(mats>b.size() || nm>(b.size()-mats)/160 || mo>b.size() || meshes>(b.size()-mo)/52) return 0;
    std::vector<unsigned> listed(textures.size(),0); // 1-based texture numbers, 0: not in the file
    for(size_t i=0;i<nt;i++) {
        std::string name((const char*)b.data()+to+i*64,strnlen((const char*)b.data()+to+i*64,64));
        for(size_t t=0;t<textures.size();t++) if(name==textures[t]) listed[t]=(unsigned)i+1;
    }
    if(!listed[0]) return 0;
    std::vector<int> kind(nm,0); // 1 lens, 2 frame or a listed material's companion
    for(size_t m=0;m<nm;m++) {
        unsigned diffuse=word(b,mats+m*160+24);
        if(diffuse && diffuse==listed[0]) kind[m]=1;
        else if(diffuse && std::find(listed.begin()+1,listed.end(),diffuse)!=listed.end()) kind[m]=2;
        else if(!diffuse && m && kind[m-1]) kind[m]=2;
    }
    Box lens;bool found=false;
    for(size_t i=0;i<meshes;i++) { size_t p=mo+i*52;unsigned m=half(b,p+2);
        if(m<nm && kind[m]==1) { if(!mesh_box(b,p,lens)) return 0; found=true; } }
    if(!found) return 0;
    float side=std::max(std::fabs(lens.lo[0]),std::fabs(lens.hi[0]))+kSide;
    Box keep;keep.lo[0]=-side,keep.hi[0]=side,keep.lo[1]=lens.lo[1]-kHeight,keep.hi[1]=lens.hi[1]+kHeight,keep.lo[2]=lens.lo[2]-kBack,keep.hi[2]=lens.hi[2]+kFront;
    std::vector<size_t> hits;
    for(size_t i=0;i<meshes;i++) {
        size_t p=mo+i*52;unsigned m=half(b,p+2);Box box;
        if(m>=nm || !kind[m] || !word(b,p+32) || !mesh_box(b,p,box)) continue;
        bool inside=true;
        for(int a=0;a<3;a++) inside=inside && box.lo[a]>=keep.lo[a] && box.hi[a]<=keep.hi[a];
        if(inside) hits.push_back(p);
    }
    for(size_t p:hits) {
        size_t at=io+(size_t)word(b,p+28)*2, count=word(b,p+32);
        for(size_t k=1;k<count;k++) memcpy(b.data()+at+k*2,b.data()+at,2);
    }
    return (int)hits.size();
}
}
