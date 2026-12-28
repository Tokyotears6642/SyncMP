#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Standalone pose reader. No game calls, streaming requests or model loading.
namespace syncmp::animpreview {
struct Frame {
    struct Joint {float x,y,z;int parent;};
    std::vector<Joint> joints;
    float duration=0,time=0;
};

namespace detail {
using Bytes=std::span<const unsigned char>;
using Buffer=std::vector<unsigned char>;
using Path=std::filesystem::path;
using Text=std::string_view;
using U32=std::uint32_t;

// Little-endian, unaligned fields. Each caller validates the enclosing record.
template<class T=U32> inline T field(Bytes data,size_t pos){
    T v;
    std::memcpy(&v,data.data()+pos,sizeof v);
    return v;
}
inline Text label(Bytes data){
    Text s(reinterpret_cast<const char*>(data.data()),data.size());
    return s.substr(0,s.find('\0'));
}
inline std::string lower(Text s){
    std::string result(s);
    for(auto& c:result)if(c>='A'&&c<='Z')c=char(c+'a'-'A');
    return result;
}
inline bool read(std::ifstream& f,Buffer& buf,size_t size){
    buf.resize(size);
    return bool(f.read(reinterpret_cast<char*>(buf.data()),std::streamsize(size)));
}
inline constexpr size_t limit=8*1024*1024;
inline bool archive(const Path& path,Text file,Buffer& buf){
    std::ifstream f(path,std::ios::binary|std::ios::ate);
    const std::streamoff end=f.tellg();
    if(end<8||!f.seekg(0)||!read(f,buf,8)||label(Bytes(buf).first(4))!="VER2")return false;
    auto n=field(buf,4);
    if(!n||n>65536||!read(f,buf,32*n))return false;
    for(U32 i=0;i<n;i++){
        auto entry=Bytes(buf).subspan(i*32,32);
        if(lower(label(entry.subspan(8)))!=file)continue;
        std::streamoff start=std::streamoff(field(entry,0))*2048;
        auto sectors=field<std::uint16_t>(entry,6);
        if(!sectors)sectors=field<std::uint16_t>(entry,4);
        size_t size=sectors*2048u;
        return start>=8+32*n&&size&&size<=limit&&start+size<=end&&f.seekg(start)&&read(f,buf,size);
    }
    return false;
}
inline bool source(const Path& root,Text lib,bool cinematic,Buffer& buf){
    // Only fixed paths under the installation root. lib is an IMG lookup key.
    if(!cinematic&&lib=="ped"){
        std::ifstream f(root/"anim/ped.ifp",std::ios::binary|std::ios::ate);
        const std::streamoff size=f.tellg();
        return size>=36&&size<=limit&&f.seekg(0)&&read(f,buf,size_t(size));
    }
    const auto file=std::string(lib)+".ifp";
    if(cinematic)return archive(root/"anim/cuts.img",file,buf);
    if(lib=="samp")return archive(root/"SAMP/SAMP.img",file,buf);
    return archive(root/"anim/anim.img",file,buf)||archive(root/"models/gta3.img",file,buf);
}

struct Vec {float x,y,z;};
inline Vec operator+(Vec a,Vec b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline Vec operator*(Vec a,float f){return {a.x*f,a.y*f,a.z*f};}
inline float dot(Vec a,Vec b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline Vec cross(Vec a,Vec b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
struct Rotation {
    Vec v;
    float w;
    Rotation operator*(Rotation b)const{return {v*b.w+b.v*w+cross(v,b.v),w*b.w-dot(v,b.v)};}
    Vec apply(Vec p)const{return p+cross(v,p*w+cross(v,p))*2;}
    float product(Rotation b)const{return dot(v,b.v)+w*b.w;}
    Rotation unit()const{
        float inv=1/std::sqrt(product(*this));
        return {v*inv,w*inv};
    }
};
struct Key {Rotation q;float time,height;};
using Track=std::vector<Key>;
inline Key interpolate(const Track& track,float time){
    auto b=std::upper_bound(track.begin(),track.end(),time,[](float t,const Key& k){return t<k.time;});
    if(b==track.begin())return track.front();
    if(b==track.end())return track.back();
    auto& a=*(b-1);
    float t=(time-a.time)/(b->time-a.time);
    // q and -q represent the same orientation. Follow the shorter arc.
    float k=a.q.product(b->q)<0?-t:t;
    Rotation r{a.q.v*(1-t)+b->q.v*k,a.q.w*(1-t)+b->q.w*k};
    return {r.unit(),time,a.height*(1-t)+b->height*t};
}

// Human tracks only. Object rigs can reuse human numeric IDs. Older PED
// sequences can also omit all IDs and use only the name.
struct Bone {U32 id;Text name;};
inline constexpr Bone bones[]={
    {0,"root"},{1,"pelvis"},{2,"spine"},{3,"spine1"},{4,"neck"},{5,"head"},
    {31,"l clavicle"},{32,"l upperarm"},{33,"l forearm"},{34,"l hand"},
    {21,"r clavicle"},{22,"r upperarm"},{23,"r forearm"},{24,"r hand"},
    {41,"l thigh"},{42,"l calf"},{43,"l foot"},
    {51,"r thigh"},{52,"r calf"},{53,"r foot"}
};
using Clip=std::array<Track,std::size(bones)>;
inline int slot(U32 id,Text name){
    if(auto p=name.find(':');p!=Text::npos)name.remove_prefix(p+1);
    name=name.substr(0,name.find("(tag"));
    while(name.starts_with(' '))name.remove_prefix(1);
    if(name.starts_with("normal "))name.remove_prefix(7);
    if(name.starts_with("bip01 "))name.remove_prefix(6);
    if(name=="normal"||name=="fat"||name=="ripped")name="root";
    if(name=="spine 1")name="spine";
    if(name=="spine 2")name="spine1";
    for(int i=0;i<int(std::size(bones));++i)
        if((id==0xffffffffu||bones[i].id==id)&&bones[i].name==name)return i;
    return -1;
}
inline bool keys(Clip& clip,int index,Bytes data,U32 count,bool compressed,bool translation){
    size_t stride=(translation?8:5)*(compressed?2:4);
    if(!count||count>16384||data.size()!=count*stride)return false;
    if(index<0)return true;
    auto& track=clip[index];
    if(!track.empty())return false;
    track.reserve(count);
    for(U32 i=0;i<count;i++,data=data.subspan(stride)){
        Key key{};
        if(compressed){
            auto component=[&](size_t pos){return field<std::int16_t>(data,pos)/4096.f;};
            key.q={{component(0),component(2),component(4)},component(6)};
            key.time=field<std::int16_t>(data,8)/60.f;
            if(index==0&&translation)key.height=field<std::int16_t>(data,14)/1024.f;
        }else{
            // ANPK uses conjugated quaternions and seconds instead of ticks.
            key.q={{-field<float>(data,0),-field<float>(data,4),-field<float>(data,8)},field<float>(data,12)};
            key.time=field<float>(data,stride-4);
            if(index==0&&translation)key.height=field<float>(data,24);
        }
        auto norm=key.q.product(key.q);
        if(!(key.time>=0&&key.time<=3600))return false;
        // Original cuts.img splices occasionally overlap by part of a frame.
        // Some tracks also end with a degenerate duplicate <1 ms after the last pose.
        if(!compressed&&!track.empty()){
            float delta=key.time-track.back().time;
            if(delta<-.025f)return false;
            if(delta<0)key.time=track.back().time;
            if(i+1==count&&delta>=0&&delta<.001f&&!(norm>.25f&&norm<4))break;
        }
        if(!(norm>.25f&&norm<4&&std::abs(key.height)<4096)||
            (!track.empty()&&key.time<track.back().time))return false;
        key.q=key.q.unit();
        track.push_back(key);
    }
    return true;
}
inline bool packed(Bytes data,Text name,Clip& clip){
    if(data.size()<28)return false;
    auto count=field(data,24);
    if(count>4096)return false;
    data=data.subspan(28);
    for(U32 i=0;i<count;++i){
        if(data.size()<36)return false;
        bool selected=lower(label(data.first(24)))==name;
        auto n=field(data,24);
        if(n>256)return false;
        data=data.subspan(36);
        for(U32 j=0;j<n;++j){
            if(data.size()<36)return false;
            auto type=field(data,24),length=field(data,28);
            if((type!=3&&type!=4)||length>16384)return false;
            size_t bytes=length*(type==3?10:16);
            if(bytes>data.size()-36)return false;
            if(selected){
                int index=slot(field(data,32),lower(label(data.first(24))));
                if(!keys(clip,index,data.subspan(36,bytes),length,true,type==4))return false;
            }
            data=data.subspan(36+bytes);
        }
        if(selected)return true;
    }
    return false;
}
inline bool chunk(Bytes& data,Text tag,Bytes& value){
    if(data.size()<8||label(data.first(4))!=tag)return false;
    auto size=field(data,4);
    if(size>data.size()-8)return false;
    auto padded=(size+3u)&~3u;
    if(padded>data.size()-8)return false;
    value=data.subspan(8,size);
    data=data.subspan(8+padded);
    return true;
}
inline bool legacy(Bytes data,Text name,Clip& clip){
    Bytes info,clipName,anim;
    if(!chunk(data,"INFO",info)||info.size()<4)return false;
    auto count=field(info,0);
    if(count>4096)return false;
    for(U32 i=0;i<count;++i){
        if(!chunk(data,"NAME",clipName)||clipName.empty()||clipName.size()>64||
            !chunk(data,"DGAN",anim))return false;
        if(lower(label(clipName))!=name)continue;
        if(!chunk(anim,"INFO",info)||info.size()<4)return false;
        auto n=field(info,0);
        if(n>256)return false;
        for(U32 j=0;j<n;++j){
            Bytes part,bone,frames;
            if(!chunk(anim,"CPAN",part)||!chunk(part,"ANIM",bone)||bone.size()<32)return false;
            U32 id=bone.size()>=44?field(bone,40):0xffffffffu;
            int index=slot(id,lower(label(bone.first(24))));
            if(index<0)continue;
            bool translation=chunk(part,"KRT0",frames);
            if(!translation&&!chunk(part,"KR00",frames))return false;
            if(!keys(clip,index,frames,field(bone,28),false,translation))return false;
        }
        return true;
    }
    return false;
}
inline bool decode(Bytes file,Text name,Clip& clip){
    if(file.size()<8||field(file,4)>file.size()-8)return false;
    auto data=file.subspan(8,field(file,4));
    auto tag=label(file.first(4));
    if(tag=="ANP3")return packed(data,name,clip);
    if(tag=="ANPK")return legacy(data,name,clip);
    return false;
}

// Generic proportions in metres. Translation in the horizontal plane belongs
// to locomotion, so keep the isolated skeleton centred on its pelvis.
inline void project(const Clip& tracks,float time,Frame& out){
    auto rotation=[&](int i){return interpolate(tracks[i],time).q;};
    auto root=interpolate(tracks[0],time);
    auto pelvis=root.q*rotation(1),spine=pelvis*rotation(2),chest=spine*rotation(3);
    auto neck=chest*rotation(4),head=neck*rotation(5);
    out.joints.resize(21);
    int next=0;
    auto add=[&](int parent,Vec delta){
        if(parent>=0){
            auto& p=out.joints[parent];
            delta=delta+Vec{p.x,p.y,p.z};
        }
        out.joints[next++]={delta.x,delta.y,delta.z,parent};
    };
    add(-1,{0,0,.96f+root.height});
    add(0,pelvis.apply({.12f,0,0}));
    add(1,spine.apply({.16f,0,0})+chest.apply({.19f,0,0}));
    add(2,chest.apply({.05f,0,0}));
    add(3,neck.apply({.09f,0,0})+head.apply({.095f,.02f,0}));
    for(int side=0;side<2;++side){
        int b=6+side*4,j=5+side*4;
        auto clavicle=chest*rotation(b),arm=clavicle*rotation(b+1);
        auto forearm=arm*rotation(b+2),hand=forearm*rotation(b+3);
        add(2,clavicle.apply({.19f,0,0}));
        add(j,arm.apply({.295f,0,0}));
        add(j+1,forearm.apply({.265f,0,0}));
        add(j+2,hand.apply({.135f,0,0}));
    }
    for(int side=0;side<2;++side){
        int b=14+side*3,j=13+side*4;
        auto thigh=pelvis*rotation(b),calf=thigh*rotation(b+1),foot=calf*rotation(b+2);
        add(0,pelvis.apply({0,0,side?-.092f:.092f}));
        add(j,thigh.apply({.45f,0,0}));
        add(j+1,calf.apply({.445f,0,0}));
        add(j+2,foot.apply({.07f,.175f,0}));
    }
}
} // namespace detail

class Preview {
    detail::Clip tracks;
    float duration=0;
public:
    bool load(const std::filesystem::path& gtaRoot,int id,const char* lib,const char* name) noexcept {
        using namespace detail;
        duration=0;
        tracks={};
        if(gtaRoot.empty()||!lib||!*lib||!name||!*name||id<1||
           (id>1812&&id<2001)||(id>2040&&id<3001))return false;
        try{
            if(Text(lib).size()>24||Text(name).size()>64)return false;
            auto library=lower(lib);
            if(library.ends_with(".ifp"))library.resize(library.size()-4);
            Buffer data;
            if(!source(gtaRoot,library,id>=3001,data)||!decode(data,lower(name),tracks))return false;
            float length=0;
            bool partial=false;
            for(auto& t:tracks){
                if(t.empty())partial=true;
                else if(t.back().time>length)length=t.back().time;
            }
            if(length<=0||(partial&&id>=3001))return false;
            if(partial){
                // A prop may have a channel named "root" too. Require an
                // anatomical track before filling in any missing joints.
                if(std::none_of(tracks.begin()+1,tracks.end(),[](const Track& t){return !t.empty();}))return false;
                // Upper-body gestures layer over a neutral pose from the same installation.
                Clip idle;
                if(!source(gtaRoot,"ped",false,data)||!decode(data,"idle_stance",idle))return false;
                for(size_t i=0;i<tracks.size();++i)if(tracks[i].empty()){
                    if(idle[i].empty())return false;
                    tracks[i].push_back(idle[i].front());
                }
            }
            if(id>=3001){
                // Cinematic roots use scene coordinates, often far above or below ground.
                float base=tracks[0].front().height;
                for(auto& key:tracks[0])key.height-=base;
            }
            duration=length;
            return true;
        }catch(...){return false;}
    }
    bool sample(float seconds,Frame& out)const noexcept {
        out.duration=out.time=0;
        if(!duration||tracks[0].empty()||!std::isfinite(seconds)){out.joints.clear();return false;}
        try{
            float t=std::fmod(seconds,duration);
            if(t<0)t+=duration;
            detail::project(tracks,t,out);
            out.duration=duration;
            out.time=t;
            return true;
        }catch(...){out.joints.clear();return false;}
    }
};
} // namespace syncmp::animpreview
