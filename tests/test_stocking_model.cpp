#include <cassert>
#include <iostream>
#include "../src/stocking_model.h"
#include "../src/hand_sheen.h"
static void put(std::vector<uint8_t>&b,size_t p,uint32_t n){memcpy(b.data()+p,&n,4);}
static uint32_t at(const std::vector<uint8_t>&b,size_t p){return stocking_model::word(b,p);}
// Covered hands drawn with a diffuse map alone get a specular map (hand_sheen.h): Clubbin's materials 16 and 17.
static void hand_sheen_checks() {
 using namespace hand_sheen;
 assert(specular_name("pawn\\pl\\pl13\\model\\pl0100_08Hand_BM")=="pawn\\pl\\pl13\\model\\pl0100_08Hand_MM");
 assert(specular_name("hand_NM").empty() && specular_name("BM").empty() && specular_name(std::string(70,'a')+"_BM").empty());
 // Textures: 1 hand, 2 arm, 3 arm MM. Materials: 0 hand (diffuse only), 1 arm (diffuse, normal, specular), 2 hand of
 // another kind (word1 0x84), 3 hand with a normal map already. Header offsets as the game's: textures, materials,
 // meshes, vertices, second buffer, indices.
 const size_t to=0xb0,nt=3,nm=4,mo=to+nt*64+nm*160,vo=mo+52,v2o=vo+64,io=v2o+16,size=io+12;
 std::vector<uint8_t> b(size,0);memcpy(b.data(),"MOD\0",4);b[4]=0x9c;b[8]=1;b[10]=nm;
 put(b,0x20,nt);put(b,0x34,to);put(b,0x38,mo);put(b,0x3c,vo);put(b,0x40,v2o);put(b,0x44,io);
 const char* names[3]={"x\\Hand_BM","x\\Arm_BM","x\\Arm_MM"};
 for(int i=0;i<3;i++) memcpy(b.data()+to+i*64,names[i],strlen(names[i]));
 size_t mats=to+nt*64;
 uint32_t words[4][4]={{0x8140c043,0x83,1,0x13},{0x8140c043,0x4483,2,0x17b},{0x89420043,0x84,1,0x14},{0x8140c043,0x83,1,0x13}};
 for(int m=0;m<4;m++){put(b,mats+m*160,words[m][0]);put(b,mats+m*160+4,words[m][1]);put(b,mats+m*160+12,words[m][3]);put(b,mats+m*160+24,words[m][2]);}
 put(b,mats+160+32,3);put(b,mats+3*160+28,2); // the arm's specular; the last hand's normal map
 for(size_t i=mo;i<size;i++) b[i]=(uint8_t)(i*7+1); // meshes, buffers and indices: any bytes, moved as they are
 assert(materials(b,"x\\hand_bm")==std::vector<unsigned>({0}));
 auto c=b;assert(add(c,"x\\Hand_BM","x\\Hand_MM")==1 && c.size()==b.size()+64);
 assert(at(c,0x20)==4 && at(c,0x34)==to && at(c,0x38)==mo+64 && at(c,0x3c)==vo+64 && at(c,0x40)==v2o+64 && at(c,0x44)==io+64);
 assert(!memcmp(c.data()+to+3*64,"x\\Hand_MM",10) && c[to+3*64+10]==0);
 size_t cm=mats+64;
 assert(at(c,cm+4)==kSheenKind && at(c,cm+12)==kSheenShader && at(c,cm+32)==4 && at(c,cm)==0x8140c043 && at(c,cm+24)==1 && at(c,cm+28)==0);
 for(size_t i=0;i<mats;i++) assert(c[i]==b[i] || (i>=0x20 && i<0x48)); // the header's counts and offsets alone
 for(size_t i=0;i<b.size()-mats;i++) { size_t m=(i)/160,f=i%160; bool changed=i<nm*160 && m==0 && ((f>=4&&f<8)||(f>=12&&f<16)||(f>=32&&f<36));
   assert(changed || c[cm+i]==b[mats+i]); }
 assert(materials(c,"x\\Hand_BM").empty() && add(c,"x\\Hand_BM","x\\Hand_MM")==0); // done once
 // A model that names the map already takes its number; none of the kind, or a bad name, leaves the bytes.
 c=b;memcpy(c.data()+to+2*64,"x\\Hand_MM\0",10);assert(add(c,"x\\Hand_BM","x\\Hand_MM")==1 && c.size()==b.size() && at(c,mats+32)==3);
 c=b;assert(add(c,"x\\Arm_BM","x\\Arm2_MM")==0 && c==b);
 c=b;assert(add(c,"x\\Hand_BM","")==0 && add(c,"x\\Hand_BM",std::string(64,'n'))==0 && c==b);
 c=b;put(c,0x40,0);assert(add(c,"x\\Hand_BM","x\\Hand_MM")==1 && at(c,0x40)==0); // no second buffer: its offset stays 0
 c=b;put(c,0x44,(uint32_t)size+4);assert(add(c,"x\\Hand_BM","x\\Hand_MM")==0 && c.size()==b.size()); // offsets past the file
 for(size_t n=0;n<b.size();n+=5){c.assign(b.begin(),b.begin()+n);materials(c,"x\\Hand_BM");add(c,"x\\Hand_BM","x\\Hand_MM");}
 // The archive's specular TEX: half the diffuse's size, DXT1 with mips, at the skin level; added once.
 auto tex=skin_tex(1024,512);TexInfo t;
 assert(tex_parse(tex.data(),tex.size(),t) && t.width==512 && t.height==256 && t.mips==10 && t.format==0x31545844u);
 assert(skin_tex(8,8).empty() && skin_tex(16000,512).empty());
 auto diffuse=skin_tex(64,32); // stands for the hands' diffuse TEX (64x32 makes a 32x16 map)
 auto packedDiffuse=stocking_model::pack(diffuse);
 ArcEntry d;d.path="x\\Hand_BM",d.type=kTexType,d.packed=packedDiffuse.size(),d.size=diffuse.size(),d.sizeField=0x40000000u|(uint32_t)diffuse.size();
 ArcEntry e;std::vector<uint8_t> packed,inflated;
 assert(archive_entry({d},packedDiffuse.data(),"x\\Hand_BM","x\\Hand_MM",e,packed));
 assert(e.path=="x\\Hand_MM" && e.type==kTexType && e.offset==0 && e.packed==packed.size() && (e.sizeField>>29)==2 && (e.sizeField&0x1fffffff)==e.size);
 assert(zlib_inflate(packed.data(),packed.size(),e.size,inflated) && tex_parse(inflated.data(),inflated.size(),t) && t.width==16 && t.height==8);
 ArcEntry m=d;m.path="x\\hand_mm";
 assert(!archive_entry({d,m},packedDiffuse.data(),"x\\Hand_BM","x\\Hand_MM",e,packed) && has_texture({d,m},"x\\Hand_MM"));
 assert(!archive_entry({d},packedDiffuse.data(),"x\\Other_BM","x\\Other_MM",e,packed) && !has_texture({d},"x\\Hand_MM"));
 std::vector<ArcPiece> pieces{{d,packedDiffuse.data()}};
 assert(archive_entry({d},packedDiffuse.data(),"x\\Hand_BM","x\\Hand_MM",e,packed));pieces.push_back({e,packed.data()});
 auto arc=arc_write(pieces);auto read=arc_entries(arc.data(),arc.size());
 assert(read.size()==2 && read[1].path=="x\\Hand_MM" && zlib_inflate(arc.data()+read[1].offset,read[1].packed,read[1].size,inflated) && tex_parse(inflated.data(),inflated.size(),t));
}
int main() {
 std::vector<uint8_t>b(0x300);memcpy(b.data(),"MOD\0",4);b[4]=0x9c;b[8]=1;b[10]=1;
 put(b,0x20,1);put(b,0x34,0x80);put(b,0x38,0x160);put(b,0x3c,0x1a0);put(b,0x44,0x220);
 memcpy(b.data()+0x80,"leg",4);put(b,0xc0+24,1);
 b[0x160+5]=1;b[0x160+8]=32;put(b,0x160+32,3);
 b[0x220+2]=1;b[0x220+4]=2;b[0x1c0]=1;b[0x1e0+2]=1;
 float f[3]={0.3f,6.5f,0.8f};memcpy(b.data()+0xc0+68,f,12);
 stocking_model::Model m;assert(stocking_model::compatible(b,b,"leg",m));
 auto changed=b;assert(stocking_model::patch_business(changed,m));
 for(size_t i=0;i<b.size();i++) if(i<0xc0+68 || i>=0xc0+80) assert(b[i]==changed[i]);
 assert(stocking_model::compatible(b,changed,"leg",m));
 changed=b;changed[0x1a0+24]=1;assert(!stocking_model::compatible(b,changed,"leg",m));
 changed=b;changed[0x220+4]=1;assert(!stocking_model::compatible(b,changed,"leg",m));
 assert(!stocking_model::compatible(b,b,"missing",m));
 for(size_t n=0;n<b.size();n++){changed.assign(b.begin(),b.begin()+n);stocking_model::inspect(changed,"leg",m);}
 // Same sampled UV-to-world surface despite a small bounding-box change is allowed; a displaced leg is not.
 changed=b;float extent=1;memcpy(changed.data()+0x70,&extent,4);memcpy(changed.data()+0x74,&extent,4);
 changed[0x1c0]=255;changed[0x1c1]=127;changed[0x1e0+2]=255;changed[0x1e0+3]=127;
 changed[0x1c0+25]=0x3c;changed[0x1e0+27]=0x3c;
 auto plane=changed;extent=1.1f;memcpy(changed.data()+0x74,&extent,4);
 assert(stocking_model::compatible(plane,changed,"leg",m));
 extent=10;memcpy(changed.data()+0x74,&extent,4);assert(!stocking_model::compatible(plane,changed,"leg",m));
 // A mod that leaves out part of the costume's leg texture (a strap) still fits; legs where the costume has none, a moved
 // leg, or too little left do not.
 { struct S { bool on=false; float p[3]={0,0,0}; }; std::vector<S> a(1000),c;
   for(int i=0;i<400;i++) a[i].on=true;
   c=a;for(int i=300;i<400;i++) c[i].on=false;assert(stocking_model::surface_fits(a,c));
   c=a;c[500].on=true;assert(!stocking_model::surface_fits(a,c));
   c=a;c[10].p[1]=1;assert(!stocking_model::surface_fits(a,c));
   c=a;for(int i=150;i<400;i++) c[i].on=false;assert(!stocking_model::surface_fits(a,c)); }
 std::vector<uint8_t> unpacked;auto z=stocking_model::pack(b);assert(zlib_inflate(z.data(),z.size(),b.size(),unpacked)&&unpacked==b);
 std::vector<uint8_t> large(140000,42);z=stocking_model::pack(large);assert(zlib_inflate(z.data(),z.size(),large.size(),unpacked)&&unpacked==large);
 hand_sheen_checks();
 std::cout<<"stocking model: ok\n";
}
