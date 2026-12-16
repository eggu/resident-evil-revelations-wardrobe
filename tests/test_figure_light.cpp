// c++ -std=c++17 tests/test_figure_light.cpp -o build/test_figure_light && build/test_figure_light
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include "../src/figure_light.h"
#include "../src/stockings_gen.h"
static void put(std::vector<uint8_t>& d,size_t p,uint32_t v){memcpy(d.data()+p,&v,4);}
static void entry(std::vector<uint8_t>& d,int i,int type,int sub,int count,uint32_t parent,uint32_t name,uint32_t value){
    size_t o=0x14+i*24;d[o]=(uint8_t)type;d[o+1]=(uint8_t)sub;d[o+2]=(uint8_t)count;put(d,o+4,parent);put(d,o+8,name);put(d,o+20,value);
}
static float at(const std::vector<uint8_t>& d,size_t p){float f;memcpy(&f,d.data()+p,4);return f;}
int main() {
    // 0 InfiniteLight node: 1 mColor (2 keys), 2 mDir (a vector: stays); 3 HemiSphere node: 4 mRevColor; 5 Bloom node: 6 mColor (stays)
    std::vector<uint8_t> d(0x400);memcpy(d.data(),"SDL\0",4);d[6]=7;put(d,0x10,0x300);
    const char* names="mColor\0mDir\0mRevColor\0";memcpy(d.data()+0x300,names,22);
    entry(d,0,2,0,0,0,0,0);put(d,0x14+12,figure_light::kInfinite);
    entry(d,1,7,21,2,0,0,0x200);entry(d,2,7,20,1,0,7,0x220);
    entry(d,3,2,0,0,0,0,0);put(d,0x14+3*24+12,figure_light::kHemisphere);
    entry(d,4,7,20,1,3,12,0x240);
    entry(d,5,2,0,0,0,0,0);put(d,0x14+5*24+12,0x12345678);
    entry(d,6,7,21,1,5,0,0x260);
    for(size_t p=0x200;p<0x270;p+=4){float f=2;memcpy(d.data()+p,&f,4);}
    auto before=d;
    assert(figure_light::scale(d,0.5f)==3); // two mColor keys and the mRevColor
    for(size_t p:{0x200,0x204,0x208,0x210,0x214,0x218,0x240,0x244,0x248}) assert(at(d,p)==1);
    for(size_t p:{0x20c,0x21c,0x24c}) assert(at(d,p)==2);                       // alpha
    for(size_t p=0x220;p<0x230;p+=4) assert(at(d,p)==2);                        // a direction
    for(size_t p=0x260;p<0x270;p+=4) assert(at(d,p)==2);                        // another class's colour
    for(size_t p=0;p<0x200;p++) assert(d[p]==before[p]);
    auto cut=before;put(cut,0x14+24+20,0x3f8);assert(figure_light::scale(cut,0.5f)==1); // a track past the end is skipped
    for(size_t n=0;n<before.size();n+=5){std::vector<uint8_t> part(before.begin(),before.begin()+n);figure_light::scale(part,0.5f);}
    // In memory, offsets may have become addresses within the data: the same values are found. Addresses are 32-bit
    // in the game; a 64-bit host cannot put one in the file's fields, so this runs on a 32-bit build only.
    if (sizeof(void*)==4) {
        auto mem=before;
        uintptr_t base=(uintptr_t)mem.data();
        put(mem,0x14+24+20,(uint32_t)(base+0x200));put(mem,0x14+24+4,(uint32_t)(base+0x14)); // mColor's values and parent as addresses
        assert(figure_light::scale(mem.data(),mem.size(),0.5f)==3 && at(mem,0x200)==1 && at(mem,0x220)==2);
    }
    // In an archive: the scheduler is packed again, everything else copied.
    auto z=stocking_model::pack(before);
    ArcEntry e;e.path="id\\figdata\\fig01\\fig_light";e.type=figure_light::kSchedulerType;e.packed=z.size();e.size=before.size();e.sizeField=0x40000000u|(uint32_t)before.size();
    auto arc=arc_write({{e,z.data()}});
    auto lit=figure_light::patch(arc,0.5f);
    auto entries=arc_entries(lit.data(),lit.size());
    std::vector<uint8_t> back;
    assert(entries.size()==1 && entries[0].sizeField==e.sizeField && zlib_inflate(lit.data()+entries[0].offset,entries[0].packed,entries[0].size,back));
    assert(at(back,0x200)==1 && at(back,0x20c)==2);
    assert(figure_light::patch(arc,1).empty());
    // Each light by its own setting (the node's name; these test nodes are all named "mColor"), and a pose swapped in.
    figure_light::Lights own{{"mColor",{2,{1,0.5f,0}}}};
    auto one=before;assert(figure_light::scale(one,1,&own)==3 && at(one,0x200)==4 && at(one,0x204)==2 && at(one,0x208)==0);
    assert((figure_light::names(arc)==std::vector<std::string>{"mColor"}));
    { // What a bound live unit is given: stage lights ignore the level; a turned direction stays unit length.
        figure_light::Base st;st.has=1;st.colours=1;st.colour[0][0]=1;st.colour[0][1]=0.6f;st.colour[0][2]=0.6f;
        st.v[0]=0.5625f;st.v[1]=0.6875f;st.v[2]=0.4593f; // top01_light00's InfiniteLight (the viewer's stage)
        figure_light::Light s;s.k=3;
        auto v=figure_light::live(st,s,0.5f,true);
        assert(v.colours==1 && v.colour[0][0]==3 && std::fabs(v.colour[0][1]-1.8f)<1e-5f && v.hasDir);
        assert(std::fabs(v.dir[0]-0.5625f)<1e-3f && std::fabs(v.dir[1]-0.6875f)<1e-3f);
        auto f=figure_light::live(st,s,0.5f,false);assert(std::fabs(f.colour[0][0]-1.5f)<1e-5f); // a figure light takes the level
        s.yaw=90;s.rgb[2]=0;auto t=figure_light::live(st,s,1,true);
        assert(t.colour[0][2]==0 && std::fabs(t.dir[0]*t.dir[0]+t.dir[1]*t.dir[1]+t.dir[2]*t.dir[2]-1)<1e-4f && std::fabs(t.dir[0]-0.5625f)>0.1f);
        figure_light::Base pt;pt.has=2;pt.colours=1;pt.colour[0][0]=1;pt.v[0]=80;
        assert(!figure_light::live(pt,s,1,true).hasDir); // a point light keeps its place
        figure_light::Base hemi;hemi.has=1;hemi.colours=3;hemi.colour[1][1]=2;hemi.v[1]=1;
        assert(figure_light::live(hemi,figure_light::Light(),0.5f,false).colour[1][1]==1); // ground colour too
    }
    { // The stage point light kept: the top menu's points carry groups 1 2 1 1 (unit order); fig44's character group 6.
        std::vector<uint32_t> menu{1,2,1,1};
        assert(figure_light::stage_point(6,menu)==1);   // group 2 shares a bit with 6: in game the only one that lit fig44
        assert(figure_light::stage_point(8,menu)==-1);  // fig38's character (8): no stage point reaches it
        assert(figure_light::stage_point(9,menu)==0);   // two bits: the first that shares one
        assert(figure_light::stage_point(0,menu)==-1 && figure_light::stage_point(64,menu)==-1 && figure_light::stage_point(6,{})==-1);
        std::vector<uint32_t> moved{1,1,1,2};assert(figure_light::stage_point(6,moved)==3); // by group, not by place in the list
    }
    std::vector<uint8_t> lmt{'L','M','T',0,1,2,3};auto pz=stocking_model::pack(std::vector<uint8_t>{'L','M','T',0});
    ArcEntry p;p.path="id\\figdata\\fig01\\fig01";p.type=figure_light::kPoseType;p.packed=pz.size();p.size=4;p.sizeField=0x40000004u;
    auto both=arc_write({{e,z.data()},{p,pz.data()}});
    figure_light::Finish fin;fin.pose=lmt;
    auto posed=figure_light::finish(both,fin);
    auto pe=arc_entries(posed.data(),posed.size());
    assert(pe.size()==2 && pe[1].size==lmt.size() && pe[1].sizeField==(0x40000000u|7) && zlib_inflate(posed.data()+pe[1].offset,pe[1].packed,pe[1].size,back) && back==lmt);
    // Hiding: plain model units with mScale; the stand's named om0019..., anything else a prop. Names: 0 "om0019_1",
    // 9 "mScale", 16 "pl00_wp02".
    {
        std::vector<uint8_t> v(0x300);memcpy(v.data(),"SDL\0",4);v[6]=4;put(v,0x10,0x280);memcpy(v.data()+0x280,"om0019_1\0mScale\0pl00_wp02\0",26);
        entry(v,0,2,0,0,0,0,0);put(v,0x14+12,figure_light::kModelUnit);        // the stand
        entry(v,1,7,20,1,0,9,0x200);
        entry(v,2,2,0,0,0,16,0);put(v,0x14+2*24+12,figure_light::kModelUnit);  // a prop
        entry(v,3,7,20,1,2,9,0x210);
        for(size_t p=0x200;p<0x220;p+=4){float f=1;memcpy(v.data()+p,&f,4);}
        auto w=v;assert(figure_light::hide(w,true,false)==1 && at(w,0x200)==1 && at(w,0x210)==0);
        w=v;assert(figure_light::hide(w,false,true)==1 && at(w,0x200)==0 && at(w,0x210)==1);
    }
    // Turning a light: mDir (name offset 7 "mDir") of the Infinite light, yaw 90 degrees: (0,0,1) -> (1,0,0).
    {
        auto t2=before;float dir[4]={0,0,1,0};memcpy(t2.data()+0x220,dir,16);
        figure_light::Lights turn{{"mColor",{1,{1,1,1},90,0}}};
        figure_light::scale(t2,1,&turn);
        assert(std::fabs(at(t2,0x220)-1)<1e-5 && std::fabs(at(t2,0x228))<1e-5);
    }
    // Where each light is: the Infinite light's mDir (the test nodes are all named "mColor"; the first found is kept).
    {
        auto t3=before;float dir[4]={0.6f,0.8f,0,0};memcpy(t3.data()+0x220,dir,16);
        auto tz=stocking_model::pack(t3);ArcEntry te=e;te.packed=tz.size();
        auto b=figure_light::bases(arc_write({{te,tz.data()}}));
        assert(b.size()==1 && b["mColor"].has==1 && b["mColor"].v[0]==0.6f && b["mColor"].v[1]==0.8f);
        float x=0,y=0,z=1;figure_light::turn(x,y,z,0,90); // tilted up as far as it goes
        assert(y>0.99f && std::fabs(std::sqrt(x*x+y*y+z*z)-1)<1e-5);
    }
    // Height: the first character's mOffsetPos y (name offset 0 "pl00_00", 8 "mOffsetPos", 19 "mPos"), every key, and
    // nothing else; a second character stays.
    {
        std::vector<uint8_t> v(0x300);memcpy(v.data(),"SDL\0",4);v[6]=5;put(v,0x10,0x280);memcpy(v.data()+0x280,"pl00_00\0mOffsetPos\0mPos\0",24);
        entry(v,0,2,0,0,0,0,0);put(v,0x14+12,figure_light::kActor);
        entry(v,1,7,20,2,0,8,0x200);   // two keys
        entry(v,2,7,20,1,0,19,0x220);  // another vector of it
        entry(v,3,2,0,0,0,0,0);put(v,0x14+3*24+12,figure_light::kActor);
        entry(v,4,7,20,1,3,8,0x240);
        for(size_t p=0x200;p<0x250;p+=4){float f=1;memcpy(v.data()+p,&f,4);}
        auto w=v;assert(figure_light::height(w,2.5f)==2 && at(w,0x204)==3.5f && at(w,0x214)==3.5f);
        for(size_t p=0;p<w.size();p++) assert(w[p]==v[p] || p==0x204 || p==0x205 || p==0x206 || p==0x207 || (p>=0x214 && p<0x218));
        w=v;assert(figure_light::height(w,0)==0 && w==v);
    }
    // On a real figure (when the game's archives are here): fig01's scenes, lifted by 1.5, differ from the game's only in
    // the first character's mOffsetPos y.
    {
        std::string dir=getenv("RE5_ARCHIVES")?getenv("RE5_ARCHIVES"):""; // the game's nativePC_MT/Image/Archive
        std::vector<uint8_t> fig;
        if(stocking_gen::read_all(dir+"/fig01.arc",fig)) {
            figure_light::Finish f;f.height=1.5f;
            auto made=figure_light::finish(fig,f);
            auto was=arc_entries(fig.data(),fig.size()),now=arc_entries(made.data(),made.size());
            assert(was.size()==now.size());
            int scenes=0;
            for(size_t i=0;i<was.size();i++) {
                std::vector<uint8_t> x,y;
                assert(zlib_inflate(fig.data()+was[i].offset,was[i].packed,was[i].size,x) && zlib_inflate(made.data()+now[i].offset,now[i].packed,now[i].size,y) && x.size()==y.size());
                if(x==y) continue;
                auto cast=figure_light::actors(x);
                assert(was[i].type==figure_light::kSchedulerType && !cast.empty() && cast[0].offsets==1);
                size_t yAt=cast[0].offsetAt+4;
                for(size_t p=0;p<x.size();p++) assert(x[p]==y[p] || (p>=yAt && p<yAt+4));
                assert(at(y,yAt)==at(x,yAt)+1.5f);
                scenes++;
            }
            assert(scenes==2); // fig_main and fig_model
            auto b=figure_light::bases(fig);
            assert(b["InfiniteLight"].has==1 && b["HemiSphereLight"].has==1 && b["HemiSphereLight"].v[1]==1 && b["PointLight"].has==2 && b["PointLight"].v[1]==109);
            printf("fig01: height in %d scenes\n",scenes);
        }
        // The characters' light groups as the game's figures have them (scan of fig_main, 2026-11-22).
        for(auto [name,want]:std::vector<std::pair<const char*,uint32_t>>{{"fig44",6},{"fig50",6},{"fig38",8},{"fig51",2},{"fig52",2}}) {
            std::vector<uint8_t> a;
            if(!stocking_gen::read_all(dir+"/"+name+".arc",a)) continue;
            uint32_t lit=figure_light::lit_group(a);
            printf("%s: lit group %u\n",name,lit);
            assert(lit==want);
        }
    }
    puts("test_figure_light passed");
}
