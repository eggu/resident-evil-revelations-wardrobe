// c++ -std=c++17 tests/test_glasses.cpp -o build/test_glasses && build/test_glasses
#include <cassert>
#include <cstdio>
#include "../src/glasses.h"
#include "../src/figure_flow.h"
static void put(std::vector<uint8_t>& b,size_t p,uint32_t n){memcpy(b.data()+p,&n,4);}
static void put16(std::vector<uint8_t>& b,size_t p,int v){b[p]=(uint8_t)v;b[p+1]=(uint8_t)(v>>8);}
int main() {
    // Textures: 1 lens, 2 frame, 3 eyes. Materials: 0 lens, 1 frame, 2 frame companion (no texture), 3 eyes, 4 eyes companion.
    // Meshes (3 vertices each, own indices): 0 lens, 1 frame temple behind it, 2 companion pass, 3 eyes in the box,
    // 4 eyes' companion in the box, 5 frame-textured shoe far below.
    std::vector<uint8_t> b(0x1000);memcpy(b.data(),"MOD\0",4);b[4]=0x9c;b[8]=6;b[10]=5;
    put(b,0x20,3);put(b,0x34,0x80);size_t mats=0x80+3*64;put(b,0x38,mats+5*160);put(b,0x3c,0xa00);put(b,0x44,0xe00);
    float lo[3]={-100,-100,-100},hi[3]={100,100,100};memcpy(b.data()+0x60,lo,12);memcpy(b.data()+0x70,hi,12);
    const char* names[3]={"lens","frame","eyes"};
    for(int i=0;i<3;i++) memcpy(b.data()+0x80+i*64,names[i],strlen(names[i]));
    unsigned diffuse[5]={1,2,0,3,0};
    for(int m=0;m<5;m++) put(b,mats+m*160+24,diffuse[m]);
    int mat[6]={0,1,2,3,4,1};
    float at[6][3]={{0,157,9.5f},{2,157,0},{0,157,9},{0,157,8},{0,157,8.2f},{0,5,0}}; // centre of each mesh
    size_t mo=mats+5*160;
    for(int i=0;i<6;i++) {
        size_t p=mo+i*52;put16(b,p+2,mat[i]);b[p+5]=1;b[p+8]=32;put(b,p+20,i*3*32);put(b,p+28,i*3);put(b,p+32,3);
        for(int k=0;k<3;k++) {
            for(int a=0;a<3;a++) put16(b,0xa00+(i*3+k)*32+a*2,(int)((at[i][a]+k*0.3f+100)/200*32767));
            put16(b,0xe00+(i*3+k)*2,k);
        }
    }
    auto patched=b;
    assert(glasses::hide(patched,{"lens","frame"})==3);
    auto strip=[&](const std::vector<uint8_t>& m,int i){return std::vector<uint8_t>(m.begin()+0xe00+i*6,m.begin()+0xe00+i*6+6);};
    for(int i:{0,1,2}) { auto s=strip(patched,i);assert(s[0]==s[2] && s[2]==s[4] && s[1]==s[3] && s[3]==s[5]); }
    for(int i:{3,4,5}) assert(strip(patched,i)==strip(b,i));
    for(size_t i=0;i<b.size();i++) if(i<0xe00 || i>=0xe00+18) assert(patched[i]==b[i]); // only the strips change
    auto shown=glasses::indices(b),hidden=glasses::indices(patched);
    assert(shown.size()==(b.size()-0xe00)/2 && shown[1]==1 && hidden[1]==0 && hidden[9+1]==1); // mesh 0 hidden, mesh 3 kept
    assert(glasses::indices(std::vector<uint8_t>(0x40)).empty());
    patched=b;assert(glasses::hide(patched,{"missing","frame"})==0 && patched==b);
    assert(glasses::hide(patched,{})==0 && patched==b);
    for(size_t n=0;n<b.size();n+=7) { std::vector<uint8_t> cut(b.begin(),b.begin()+n);glasses::hide(cut,{"lens","frame"}); }
    // A costume's glasses: its stockings data's list first, else the known ones (Business needs no stockings data).
    auto business=glasses::textures_for({},"sheva","Business");
    assert(business.size()==3 && business[0]=="pawn\\pl\\pl21\\model\\pl0f00_megane_BM" && business[2]=="pawn\\pl\\pl21\\model\\pl0f00_Eqip_BM");
    assert(glasses::textures_for({"a","b"},"sheva","Business")==std::vector<std::string>({"a","b"}));
    assert(glasses::textures_for({},"sheva","Tribal").empty() && glasses::textures_for({},"chris","Business").empty());
    // The glasses toggle (and a selection) loads the shown figure again when it carries the costume: a figure wearing
    // Business has her model under its own name, which the live model's indices never reach.
    std::vector<std::string> keys={"upl01shebacos3.arc","fig50.arc"};
    assert(figure_carries("fig44",keys,true));          // No.44 composed wearing Business
    assert(figure_carries("fig50",keys,false));         // Business's own figure archive
    assert(!figure_carries("fig44",keys,false));        // another figure, wearing another costume
    assert(!figure_carries("",keys,true) && !figure_carries("",keys,false)); // no figure shown: the live model takes it
    assert(!figure_carries("fig50",{},false));
    puts("test_glasses passed");
}
