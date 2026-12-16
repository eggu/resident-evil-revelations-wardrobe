// Host integration check: check_jill <game root> <pl<id>.arc>... dresses each of the character's costumes in each archive.
#include <fstream>
#include <cassert>
#include <iostream>
#include "../src/jill.h"
#include "../src/parts.h"
using namespace jill;
static Bytes read(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    assert(in);
    return Bytes(std::istreambuf_iterator<char>(in), {});
}
int main(int argc, char **argv) {
    assert(argc > 2);
    for (int i=2; i<argc; ++i) {
        Bytes src = read(argv[i]);
        bool swim = bikini(src);
        auto from_entries = arc_entries(src.data(),src.size());
        std::string source = body_id(from_entries);
        assert(!source.empty());
        for (std::string id : kRevCostumes) {
            if (id[2]!=source[2] || (id==source && !swim)) continue;
            for (bool gui : {false,true}) {
                std::ifstream probe(std::string(argv[1])+"/nativePC/archive/"+(gui?"gui/chara_sel/":"game/chara/pl/pl"+id+"/")+"pl"+id+".arc");
                if (!probe) { std::cout << id << " gui=" << gui << " missing" << std::endl; continue; }
                auto dst = read(std::string(argv[1])+"/nativePC/archive/"+(gui?"gui/chara_sel/":"game/chara/pl/pl"+id+"/")+"pl"+id+".arc");
                auto out = compose(dst,src,swim);
                if (out.empty()) { std::cout << source << " -> " << id << " gui=" << gui << " FAILED" << std::endl; continue; }
                std::string target = body_id(arc_entries(dst.data(),dst.size()));
                auto a = arc_entries(out.data(),out.size());
                auto original = arc_entries(dst.data(),dst.size());
                auto from = arc_entries(src.data(),src.size());
                Bytes lib, mod, sourceModel;
                assert(unpack(out,get(a,mrl,body(target)),lib));
                assert(unpack(out,get(a,kModelType,body(target)),mod));
                assert(unpack(src,get(from,kModelType,body(source)),sourceModel));
                if (swim)
                    assert(split_uv(sourceModel));
                assert(sourceModel==mod);
                for (auto &e : original) {
                    if (e.type==kTexType || e.type==kModelType || e.type==mrl) continue;
                    if (e.type==ctc && lower(e.path)==body(target) && get(from,ctc,body(source))) { // the source body's own physics
                        Bytes mine, theirs;
                        assert(unpack(out,get(a,ctc,e.path),mine) && unpack(src,get(from,ctc,body(source)),theirs) && mine==theirs);
                        continue;
                    }
                    auto copy = get(a,e.type,e.path);
                    assert(copy && copy->packed==e.packed && !memcmp(out.data()+copy->offset,dst.data()+e.offset,e.packed));
                }
                for (unsigned j=0; j<word(lib,12); ++j) {
                    std::string path((char*)lib.data()+word(lib,20)+76*j+12);
                    assert(get(a,kTexType,path));
                    if (target!=source) assert(lower(path).find("pl"+source)==std::string::npos);
                }
                if (swim) {
                    Bytes t;
                    assert(unpack(out,get(a,kTexType,cloth(target)),t) && fingerprint(t)==0x62d10b31u);
                    assert(!get(a,kTexType,body(target)+"_skin_BM"));
                    TexInfo info;
                    assert(tex_parse(t.data(),t.size(),info));
                    auto painted=t, bottom=t, both=t;
                    auto mask=bikini_mask();
                    uint8_t red[3]={230,20,40};
                    assert(recolour_tex(painted,info,red,&mask,1,1,8));
                    uint8_t green[3]={30,200,65};
                    assert(recolour_tex(bottom,info,green,&mask,2,1,8));
                    both=painted;
                    assert(recolour_tex(both,info,green,&mask,2,1,8));
                    unsigned changed=0, changedBottom=0;
                    for (int level=0; level<info.mips; ++level) {
                        int w=info.width>>level, h=info.height>>level;
                        size_t at=info.offsets[level];
                        if (w<8 || h<8) {
                            assert(!memcmp(t.data()+at,painted.data()+at,info.sizes[level]));
                            assert(!memcmp(t.data()+at,both.data()+at,info.sizes[level]));
                            continue;
                        }
                        size_t stride=info.format==0x31545844 ? 8 : 16;
                        for (int y=0;y<h;y+=4)
                            for (int x=0;x<w;x+=4,at+=stride) {
                                if (level==0) {
                                    int label=mask.at(x,y,w,h);
                                    assert(!memcmp(both.data()+at,(label==1 ? painted : bottom).data()+at,stride));
                                    if (label!=1) assert(!memcmp(t.data()+at,painted.data()+at,stride));
                                    if (label!=2) assert(!memcmp(t.data()+at,bottom.data()+at,stride));
                                }
                                if (memcmp(t.data()+at,bottom.data()+at,stride)) {
                                    assert(x<w/2 && y>=h/2);
                                    ++changedBottom;
                                }
                                if (memcmp(t.data()+at,painted.data()+at,stride)) {
                                    assert(x<w/2 && y>=h/2);
                                    ++changed;
                                }
                            }
                    }
                    assert(changed && changedBottom);
                    std::cout << changed << " top, " << changedBottom << " bottom ";
                    // gear labels (tools/rerev_bikini_mask.py): each paints only blocks holding its label
                    LabelMask gear=bikini_mask();
                    assert(bikini_gear_mask(std::string(argv[1])+"/Wardrobe/jill/1010/_parts/pl1010_bikini_BM.z",gear));
                    for (int label=1; label<=10; ++label) {
                        auto g=t;
                        assert(recolour_tex(g,info,red,&gear,label,1,8));
                        unsigned blocks=0;
                        size_t stride=info.format==0x31545844 ? 8 : 16, at=info.offsets[0];
                        for (int y=0;y<info.height;y+=4)
                            for (int x=0;x<info.width;x+=4,at+=stride)
                                if (memcmp(t.data()+at,g.data()+at,stride)) {
                                    bool mine=false;
                                    for (int k=0;k<16;++k)
                                        mine=mine||gear.at(x+k%4,y+k/4,info.width,info.height)==label;
                                    assert(mine);
                                    ++blocks;
                                }
                        assert(blocks);
                        if (label<=2) // the swimsuit quadrant is bikini_mask's own
                            for (int y=0;y<info.height;y+=4)
                                for (int x=0;x<info.width;x+=4)
                                    assert(gear.at(x,y,info.width,info.height)==mask.at(x,y,info.width,info.height) || y<info.height/2 || x>=info.width/2);
                    }
                    std::cout << "gear OK, ";
                }
                std::cout << source << " -> " << id << " gui=" << gui << " OK " << out.size() << std::endl;
            }
        }
    }
}
