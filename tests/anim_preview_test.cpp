#include "anim_preview.hpp"
#include "animation_library.hpp"
#include <cassert>
#include <iostream>
#include <limits>

using namespace syncmp::animpreview;
using syncmp::copyanim::Kind;

static void parserTest(){
    // Synthetic one-bone ANP3. No game files needed for malformed-input tests.
    using namespace syncmp::animpreview::detail;
    Buffer bytes(36+36+36+20,0);
    auto write=[&](size_t offset,U32 value){std::memcpy(bytes.data()+offset,&value,4);};
    std::memcpy(bytes.data(),"ANP3",4);
    write(4,U32(bytes.size()-8));write(32,1);
    std::memcpy(bytes.data()+36,"TEST",4);
    write(60,1);write(64,20);write(68,1);
    std::memcpy(bytes.data()+72,"Spine",5);
    write(96,3);write(100,2);write(104,2);
    write(114,4096);write(124,(60u<<16)|0xf000u);
    Clip tracks;
    assert(decode(bytes,"test",tracks)&&tracks[2].size()==2);
    auto mid=interpolate(tracks[2],.5f);
    assert(std::abs(mid.q.w-1)<.0001f&&mid.time==.5f);
    auto rejected=[&](){Clip other;return !decode(bytes,"test",other);};
    write(100,0xffffffff);assert(rejected());
    write(100,2);write(114,0);assert(rejected());
    write(114,4096);write(124,0xffff1000);assert(rejected());
    write(124,0x003c1000);
    while(bytes.size()>8){
        bytes.pop_back();write(4,U32(bytes.size()-8));assert(rejected());
    }
    // Legacy cutscene joins can overlap slightly, and a final duplicate
    // sometimes has an unusable rotation. Larger reversals must be rejected.
    float legacyKeys[][5]={{0,0,0,1,0},{0,0,0,1,1},{0,0,0,1,.985f},{0,0,0,0,1.0003f}};
    Bytes raw(reinterpret_cast<const unsigned char*>(legacyKeys),sizeof legacyKeys);
    Clip cut;
    assert(keys(cut,1,raw,4,false,false));
    assert(cut[1].size()==3&&cut[1].back().time==1);
    legacyKeys[2][4]=.3f;
    assert(!keys(cut,2,raw,4,false,false));
    assert(!keys(cut,3,raw.first(19),1,false,false));
    legacyKeys[0][4]=std::numeric_limits<float>::quiet_NaN();
    assert(!keys(cut,4,raw.first(20),1,false,false));
}
static void checkFrame(const Frame& frame){
    assert(frame.joints.size()==21&&frame.duration>0);
    assert(frame.time>=0&&frame.time<frame.duration);
    for(int i=0;i<21;++i){
        auto p=frame.joints[i];
        assert(std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z));
        if(!i){assert(p.parent==-1);continue;}
        assert(p.parent>=0&&p.parent<i);
        auto a=frame.joints[p.parent];
        float x=a.x-p.x,y=a.y-p.y,z=a.z-p.z;
        assert(x*x+y*y+z*z<=.46f*.46f);
    }
}
int main(int argc,char** argv){
    parserTest();
    Preview p;
    Frame f;
    assert(!p.sample(0,f));
    if(argc<2)return 0; // Optional integration pass against the supplied installation.
    std::filesystem::path root=argv[1];
    assert(p.load(root,1189,"ped.ifp","IDLE_stance")&&p.sample(0,f));
    checkFrame(f);
    assert(f.joints[4].z>1.5f&&f.joints[4].z<1.9f);
    assert(f.joints[5].x<f.joints[9].x&&std::abs(f.joints[16].z)<.2f);
    assert(!p.sample(std::numeric_limits<float>::infinity(),f)&&f.joints.empty());
    assert(p.load(root,1266,"PED","WALK_player")&&p.sample(0,f));
    assert(std::abs(f.duration-1.2f)<.001f);
    float knee=f.joints[14].y;
    assert(p.sample(f.duration*.5f,f)&&std::abs(knee-f.joints[14].y)>.1f);
    assert(p.sample(f.duration,f)&&f.time==0&&std::abs(f.joints[14].y-knee)<.001f);
    assert(p.load(root,1169,"PED","handsup")&&p.sample(.56f,f));
    assert(f.joints[8].z>f.joints[4].z&&f.joints[12].z>f.joints[4].z);
    assert(p.load(root,1238,"PED","seat_idle")&&p.sample(0,f)&&f.joints[0].z<.6f);
    assert(p.load(root,1812,"SAMP","FishingIdle")&&p.sample(.1f,f));
    assert(!p.load(root,1,"PED","absent")&&!p.sample(0,f)&&f.joints.empty());
    assert(!p.load(root,0,"PED","walk_player")&&!p.load(root,1,nullptr,nullptr));
    int person=0,adult=0,cinematic=0,objects=0;
    for(auto& g:syncmp::copyanim::catalog){
        if(!p.load(root,g.id,g.lib,g.name)){
            if(g.kind==Kind::person||g.kind==Kind::adult)std::cout<<"skip "<<g.id<<" "<<g.name<<"\n";
            continue;
        }
        if(g.kind==Kind::object){++objects;std::cout<<"object "<<g.id<<"\n";}
        if(g.kind==Kind::person)++person;
        if(g.kind==Kind::adult)++adult;
        if(g.kind==Kind::cinematic)++cinematic;
        for(float t:{0.f,.15f,1.f,10.f,-.05f}){
            assert(p.sample(t,f));
            checkFrame(f);
        }
    }
    std::cout<<"poses "<<person<<" / additional "<<adult<<" / cinematic "<<cinematic<<" / objects "<<objects<<std::endl;
    // Stock installation excludes one finger/toe clip and six face-only poses.
    assert(person==1715&&adult==40&&cinematic==548&&objects==0);
}
