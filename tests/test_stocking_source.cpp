#include <cassert>
#include <filesystem>
#include <chrono>
#include <iostream>
#include "../src/stockings_gen.h"
#include "../src/stocking_model.h"
namespace fs=std::filesystem;
static void packed(const fs::path& p,const std::vector<uint8_t>& data,int w=0,int h=0) {
 std::vector<uint8_t>b;uint32_t head[3]={(uint32_t)data.size(),(uint32_t)w,(uint32_t)h};
 const uint8_t* raw=(uint8_t*)head;b.insert(b.end(),raw,raw+(w?12:4));auto z=stocking_model::pack(data);b.insert(b.end(),z.begin(),z.end());
 assert(stocking_gen::write_all(p.string(),b));
}
static std::vector<uint8_t> normal(int size,uint8_t x,uint8_t y) {
 std::vector<uint8_t>b(44+(size/4)*(size/4)*16);memcpy(b.data(),"TEX\0",4);b[4]=0x70;b[8]=1;b[9]=1;b[12]=b[14]=size;
 uint32_t format=0x35545844,offset=44;memcpy(b.data()+20,&format,4);memcpy(b.data()+40,&offset,4);
 uint8_t xs[16],ys[16],block[16];memset(xs,x,16);memset(ys,y,16);nm_encode_block(xs,ys,block);
 for(size_t i=44;i<b.size();i+=16) memcpy(b.data()+i,block,16);return b;
}
static std::vector<uint8_t> colour(int size,uint8_t r,uint8_t g,uint8_t b,float scale) {
 std::vector<uint8_t> rgb(size*size*3);for(size_t i=0;i<rgb.size();i+=3) {rgb[i]=r;rgb[i+1]=g;rgb[i+2]=b;}
 std::vector<uint8_t> blocks;dxt1_rows(rgb.data(),size,size/4,blocks);const float scales[4]={scale,scale,scale,1};
 return tex_dxt1(size,size,0x22,scales,blocks,half_size(rgb,size,size));
}
int main() {
 fs::path root=fs::temp_directory_path()/("wardrobe-source-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 fs::create_directories(root/"patterns/test");fs::create_directory(root/"out");
 packed(root/"skin_bm.z",std::vector<uint8_t>(8*8*3,0),8,8);packed(root/"skin_mm.z",std::vector<uint8_t>(4*4*3,0),4,4);
 auto ref=normal(8,128,128);packed(root/"nm_skin.z",ref);
 packed(root/"patterns/test/cover.z",std::vector<uint8_t>(64,0));packed(root/"patterns/test/shade.z",std::vector<uint8_t>(64,255));
 packed(root/"patterns/test/gloss.z",std::vector<uint8_t>(16,0));packed(root/"patterns/test/nm.z",ref);
 StockingJob j;j.folder=root.string();j.out=(root/"out").string();j.material="test";j.width=j.height=8;j.diffuseScale=0.6667f;
 j.source[0]=colour(4,80,120,160,.5f);j.source[1]=colour(4,32,64,96,1);j.source[2]=normal(4,180,100);
 assert(generate_stocking(j,[](int){}));
 std::vector<uint8_t>b,rgb;TexInfo t;assert(stocking_gen::read_all(j.out+"/bm.tex",b)&&tex_parse(b.data(),b.size(),t));
 decode_level(b.data()+t.offsets[0],t.width,t.height,true,rgb);
 assert(std::abs(rgb[0]-60)<9 && std::abs(rgb[1]-90)<9 && std::abs(rgb[2]-120)<9);
 assert(stocking_gen::read_all(j.out+"/nm.tex",b)&&tex_parse(b.data(),b.size(),t));uint8_t x[16],y[16];nm_decode_block(b.data()+t.offsets[0],x,y);
 assert(std::abs(x[0]-180)<6 && std::abs(y[0]-100)<6);
 assert(stocking_gen::read_all(j.out+"/mm.tex",b)&&tex_parse(b.data(),b.size(),t));decode_level(b.data()+t.offsets[0],t.width,t.height,true,rgb);
 assert(std::abs(rgb[0]-32)<9 && std::abs(rgb[1]-64)<9 && std::abs(rgb[2]-96)<9);
 j.source[2].resize(10);assert(!generate_stocking(j,[](int){}));
 fs::remove_all(root);std::cout<<"stocking variant source: ok\n";
}
