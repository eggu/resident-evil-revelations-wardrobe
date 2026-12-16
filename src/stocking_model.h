// Conservative leg compatibility: the finest mesh's UV/position pairs must be unchanged.
#pragma once
#include <algorithm>
#include <set>
#include <array>
#include <cmath>
#include "arc.h"
namespace stocking_model {
inline uint32_t word(const std::vector<uint8_t>& b, size_t p) { uint32_t v=0; if(p+4<=b.size()) memcpy(&v,b.data()+p,4); return v; }
inline unsigned half(const std::vector<uint8_t>& b,size_t p) { return p+2<=b.size()?b[p]|(b[p+1]<<8):0; }
inline float uvhalf(uint16_t h) {
    float v=(h&1023)/1024.0f;unsigned e=(h>>10)&31;
    if(e==31) return NAN;
    v=e?std::ldexp(1+v,(int)e-15):std::ldexp(v,-14);
    return h&32768?-v:v;
}
struct Sample { bool on=false; float p[3]={}; };
struct Model { std::array<Sample,64*128> surface{}; size_t materials=0; std::vector<unsigned> legs; std::set<std::array<uint16_t,5>> vertices; std::set<std::array<uint16_t,15>> triangles; };
inline bool inspect(const std::vector<uint8_t>& b,const std::string& texture,Model& out) {
    out=Model{};
    if(b.size()<0x80 || memcmp(b.data(),"MOD\0",4) || b[4]!=0x9c) return false;
    size_t nt=word(b,0x20), to=word(b,0x34), mo=word(b,0x38), vo=word(b,0x3c), io=word(b,0x44);
    size_t nm=half(b,10), meshes=half(b,8);
    if(to>b.size() || nt>(b.size()-to)/64) return false;
    out.materials=to+nt*64;
    if(out.materials>b.size() || nm>(b.size()-out.materials)/160 || mo>b.size() || meshes>(b.size()-mo)/52) return false;
    unsigned tex=0;
    for(size_t i=0;i<nt;i++) if(std::string((const char*)b.data()+to+i*64,strnlen((const char*)b.data()+to+i*64,64))==texture) tex=i+1;
    if(!tex) return false;
    for(unsigned i=0;i<nm;i++) if(word(b,out.materials+i*160+24)==tex) out.legs.push_back(i);
    unsigned finest=256;
    for(size_t i=0;i<meshes;i++) { size_t p=mo+i*52; if(std::find(out.legs.begin(),out.legs.end(),half(b,p+2))!=out.legs.end()) finest=std::min(finest,(unsigned)b[p+5]); }
    for(size_t i=0;i<meshes;i++) {
        size_t p=mo+i*52;
        if(std::find(out.legs.begin(),out.legs.end(),half(b,p+2))==out.legs.end() || b[p+5]!=finest) continue;
        if(b[p+8]!=32 || (b[p+9]!=0 && b[p+9]!=8)) return false;
        size_t start=word(b,p+28), count=word(b,p+32), vb=word(b,p+20), uv=b[p+9]?28:24;
        if(io>b.size() || start>(b.size()-io)/2 || count>(b.size()-io-start*2)/2) return false;
        std::vector<std::array<uint16_t,5>> strip;
        for(size_t k=0;k<count;k++) {
            size_t v=vo+vb+(size_t)half(b,io+(start+k)*2)*32;
            if(v>b.size() || b.size()-v<32) return false;
            std::array<uint16_t,5> vertex={(uint16_t)half(b,v),(uint16_t)half(b,v+2),(uint16_t)half(b,v+4),(uint16_t)half(b,v+uv),(uint16_t)half(b,v+uv+2)};
            out.vertices.insert(vertex);strip.push_back(vertex);
            if(k>=2) {
                std::array<std::array<uint16_t,5>,3> tri={strip[k-2],strip[k-1],strip[k]};
                std::sort(tri.begin(),tri.end());
                if(tri[0]!=tri[1] && tri[1]!=tri[2]) {
                    std::array<uint16_t,15> key;for(int j=0;j<3;j++) std::copy(tri[j].begin(),tri[j].end(),key.begin()+j*5);
                    out.triangles.insert(key);
                    float uv[3][2],pos[3][3];
                    for(int j=0;j<3;j++) {
                        for(int axis=0;axis<2;axis++) { uv[j][axis]=uvhalf(tri[j][axis+3]);if(!std::isfinite(uv[j][axis]) || std::fabs(uv[j][axis])>4) return false; }
                        for(int axis=0;axis<3;axis++) { float lo,hi;memcpy(&lo,b.data()+0x60+axis*4,4);memcpy(&hi,b.data()+0x70+axis*4,4);
                            pos[j][axis]=lo+(int16_t)tri[j][axis]/32767.0f*(hi-lo);if(!std::isfinite(pos[j][axis])) return false;
                        }
                        pos[j][0]=std::fabs(pos[j][0]);
                    }
                    float area=(uv[1][0]-uv[0][0])*(uv[2][1]-uv[0][1])-(uv[2][0]-uv[0][0])*(uv[1][1]-uv[0][1]);
                    if(std::fabs(area)>1e-9f) {
                        int x0=std::max(0,(int)(std::min({uv[0][0],uv[1][0],uv[2][0]})*64)),x1=std::min(63,(int)(std::max({uv[0][0],uv[1][0],uv[2][0]})*64));
                        int y0=std::max(0,(int)(std::min({uv[0][1],uv[1][1],uv[2][1]})*128)),y1=std::min(127,(int)(std::max({uv[0][1],uv[1][1],uv[2][1]})*128));
                        for(int y=y0;y<=y1;y++) for(int x=x0;x<=x1;x++) {
                            float u=(x+.5f)/64-uv[0][0],v=(y+.5f)/128-uv[0][1];
                            float b1=(u*(uv[2][1]-uv[0][1])-(uv[2][0]-uv[0][0])*v)/area;
                            float b2=((uv[1][0]-uv[0][0])*v-u*(uv[1][1]-uv[0][1]))/area;
                            if(b1<0 || b2<0 || b1+b2>1) continue;
                            Sample now;now.on=true;for(int axis=0;axis<3;axis++) now.p[axis]=pos[0][axis]*(1-b1-b2)+pos[1][axis]*b1+pos[2][axis]*b2;
                            auto& old=out.surface[y*64+x];if(!old.on || now.p[1]>old.p[1]) old=now;
                        }
                    }
                }
            }
        }
    }
    return !out.triangles.empty();
}
// Sampled UV-to-surface agreement at 64x128 (increase density for finer model edits). The candidate's leg texels must
// lie where the costume's do; texels only the costume draws (a part the mod left out, e.g. Clubbin's thigh strap on the
// leg texture) are allowed, as long as the candidate keeps at least half of them.
template <class Samples> inline bool surface_fits(const Samples& original,const Samples& target) {
    unsigned covered=0,matched=0;
    for(size_t i=0;i<original.size() && i<target.size();i++) {
        const auto& a=original[i];const auto& b=target[i];
        if(b.on && !a.on) return false; // leg where the costume has none: other legs
        covered+=a.on;
        if(a.on && b.on) { matched++;for(int axis=0;axis<3;axis++) if(std::fabs(a.p[axis]-b.p[axis])>0.5f) return false; }
    }
    return matched>100 && matched*2>=covered;
}
inline bool compatible(const std::vector<uint8_t>& ref,const std::vector<uint8_t>& candidate,const std::string& texture,Model& target) {
    Model original;
    if(!inspect(ref,texture,original) || !inspect(candidate,texture,target)) return false;
    if(!memcmp(ref.data()+0x60,candidate.data()+0x60,32) && original.triangles==target.triangles) return true;
    return surface_fits(original.surface,target.surface);
}
// Zlib stored blocks: model changes are tiny; no new compression dependency in the ASI.
inline std::vector<uint8_t> pack(const std::vector<uint8_t>& b) {
    std::vector<uint8_t> z={0x78,0x01}; uint32_t a=1,c=0;
    for(uint8_t v:b) { a=(a+v)%65521; c=(c+a)%65521; }
    for(size_t p=0;p<b.size();) { unsigned n=(unsigned)std::min<size_t>(65535,b.size()-p); z.push_back(p+n==b.size()); z.push_back(n); z.push_back(n>>8); z.push_back(~n); z.push_back((~n)>>8); z.insert(z.end(),b.begin()+p,b.begin()+p+n); p+=n; }
    uint32_t sum=(c<<16)|a; for(int i=3;i>=0;i--) z.push_back(sum>>(i*8)); return z;
}
inline bool patch_business(std::vector<uint8_t>& b,const Model& m) {
    bool changed=false;
    for(unsigned i:m.legs) { size_t p=m.materials+i*160+68; float f[3]; memcpy(f,b.data()+p,12);
        // Only the two verified Business parameter triples; leave all other materials intact.
        if((f[0]==0.3f && f[1]==6.5f && f[2]==0.8f) || (f[0]==0 && f[1]==20 && f[2]==0.09f)) {
            const float want[3]={0,20,0.09f}; changed|=memcmp(f,want,12)!=0; memcpy(b.data()+p,want,12);
        }
    } return changed;
}
}
