#pragma once
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace syncmp::copyanim {
struct Gesture { int id; const char *lib, *name; };
inline constexpr Gesture gestures[] = {
#include "gesture_ids.inc"
};
inline constexpr const Gesture* lookup(int id){
    for(auto& g:gestures)if(g.id==id)return &g;
    return nullptr;
}
constexpr float radius=15.0f;
constexpr int nearest=-1, invalid=-2;
inline int parse(std::string_view s){
    while(!s.empty()&&(s.front()==' '||s.front()=='\t'))s.remove_prefix(1);
    while(!s.empty()&&(s.back()==' '||s.back()=='\t'))s.remove_suffix(1);
    if(s.empty())return nearest;
    unsigned id=0;
    const auto end=s.data()+s.size();
    auto result=std::from_chars(s.data(),end,id);
    return result.ec==std::errc{}&&result.ptr==end&&id<=1003?int(id):invalid;
}
struct Sample {
    int player=-1, anim=0, area=-1;
    float x=0,y=0,z=0;
    bool valid=false, loop=false;
};
struct Pick {
    Sample target{};
    float best=radius*radius;
    void consider(const Sample& me,const Sample& other,int requested,bool info){
        if(!other.valid || other.area!=me.area || other.player<0)return;
        if(requested!=nearest&&requested!=other.player)return;
        if(other.player==me.player&&(!info||requested==nearest))return;
        float x=me.x-other.x,y=me.y-other.y,z=me.z-other.z,d=x*x+y*y+z*z;
        if(!std::isfinite(d)||d>best||(d==best&&target.valid))return;
        target=other;best=d;
    }
};
// Keep only the gesture. A streamed player, ped or nickname never outlives a command.
struct Clip {const Gesture* gesture=nullptr;bool loop=false;};
struct Playback {
    Clip pending{},last{};
    int active=0,previous=0;
    bool confirmed=false,stopRequested=false;
    uint64_t deadline=0;
    void forget(){active=previous=0;confirmed=stopRequested=false;pending={};deadline=0;}
    void begin(Clip clip,int before,uint64_t now){
        forget();last=clip;active=clip.gesture->id;previous=before;deadline=now+1400;
    }
    // A different task (server animation, respawn, etc.) takes precedence.
    bool owns(int current,uint64_t now){
        if(!active)return false;
        if(current==active){confirmed=true;return true;}
        if(!confirmed&&current==previous&&now<deadline)return false;
        forget();return false;
    }
};
inline bool canStart(int id){
    return !id||lookup(id)||id==1181||id==1182||id==1189||id==1275||
        id==1224||id==1231||id==1246||id==1257||id==1266;
}
void configure(const wchar_t* ini);
void commands();
void tick(bool menuOpen);
void reset();
}
