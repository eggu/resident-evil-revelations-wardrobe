// c++ -std=c++17 tests/test_model_swap.cpp -o build/test_model_swap && build/test_model_swap
#include <cassert>
#include <cstdio>
#include "../src/model_swap.h"
static void put(std::vector<uint8_t>& b,size_t p,uint32_t v){memcpy(b.data()+p,&v,4);}
// A MOD with `joints` joints (records and matrices from 0x80), a bone map tail, then texture names.
static std::vector<uint8_t> mod(int joints, std::vector<std::string> names, uint8_t tail = 0) {
    size_t skeleton = joints * 152, tex = 0x80 + skeleton + 0x100;
    std::vector<uint8_t> b(tex+names.size()*64+16);
    memcpy(b.data(),"MOD\0",4);b[4]=0x9c;b[6]=(uint8_t)joints;
    put(b,0x20,(uint32_t)names.size());put(b,0x2c,0x80);put(b,0x34,(uint32_t)tex);
    for(size_t i=0;i<skeleton;i++) b[0x80+i]=(uint8_t)i;
    for(size_t i=0;i<0x100;i++) b[0x80+skeleton+i]=tail;
    for(size_t i=0;i<names.size();i++) memcpy(b.data()+tex+i*64,names[i].data(),names[i].size());
    return b;
}
int main() {
    auto loaded=mod(3,{"a_BM","a_NM","b_BM"});
    assert(model_swap::textures(loaded)==(std::vector<std::string>{"a_BM","a_NM","b_BM"}));
    auto fresh=mod(3,{"b_BM","a_BM","c_BM"},9);fresh.push_back(7); // other bone maps, meshes and textures: fine
    assert(model_swap::swappable(loaded,fresh) && model_swap::new_textures(loaded,fresh)==std::vector<std::string>{"c_BM"});
    assert(!model_swap::swappable(loaded,mod(4,{"a_BM"})));          // another joint count
    auto moved=mod(3,{"a_BM"});moved[0x80+3*24+5]^=1;
    assert(!model_swap::swappable(loaded,moved));                     // a joint matrix changed
    assert(!model_swap::swappable(loaded,std::vector<uint8_t>(0x40)) && !model_swap::swappable(std::vector<uint8_t>(),loaded));
    auto tag=model_swap::tagged_path("pawn\\pl\\pl21\\model\\pl2100",fresh);
    assert(tag.size()==std::string("pawn\\pl\\pl21\\model\\pl2100").size()+11 && tag!=model_swap::tagged_path("pawn\\pl\\pl21\\model\\pl2100",loaded));
    for(size_t n=0;n<loaded.size();n+=3){std::vector<uint8_t> cut(loaded.begin(),loaded.begin()+n);model_swap::swappable(cut,loaded);model_swap::swappable(loaded,cut);}
    puts("test_model_swap passed");
}
