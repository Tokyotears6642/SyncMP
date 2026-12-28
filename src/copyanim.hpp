#pragma once
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>

#include "animation_library.hpp"
namespace syncmp::copyanim {
constexpr float radius=15.0f;
constexpr int nearest=-1, invalid=-2, maxId=1003;
inline int parse(std::string_view s){
    while(!s.empty()&&(s.front()==' '||s.front()=='\t'))s.remove_prefix(1);
    while(!s.empty()&&(s.back()==' '||s.back()=='\t'))s.remove_suffix(1);
    if(s.empty())return nearest;
    unsigned id=0;
    const auto end=s.data()+s.size();
    auto result=std::from_chars(s.data(),end,id);
    return result.ec==std::errc{}&&result.ptr==end&&id<=maxId?int(id):invalid;
}
enum class Issue { none, self, offline, unloaded, timeout, position, area, outOfRange, empty,
    onFoot, action, moving, missing, neutral, restricted, unknown };
struct Sample {
    int player=-1, anim=0, area=-1;
    float x=0,y=0,z=0;
    bool valid=false, loop=false;
    Issue issue=Issue::unloaded;
    int specialCode=0;
    bool derived=false;
};
inline bool neutral(int id){
    return id==1181||id==1182||id==1189||id==1275||
        id==1224||id==1231||id==1246||id==1257||id==1266;
}
inline bool missing(int id){return id==0||id==0xffff;}
inline Issue classify(const Sample& s){
    if(s.issue!=Issue::none)return s.issue;
    if(s.specialCode&&!equivalent(s.specialCode,s.anim))return Issue::action;
    if(missing(s.anim))return Issue::missing;
    if(neutral(s.anim))return Issue::neutral;
    if(!identify(s.anim)||(!s.derived&&s.anim>nativeCount))return Issue::unknown;
    return lookup(s.anim)?Issue::none:Issue::restricted;
}
inline void resolveSpecial(Sample& s){
    if(!s.specialCode||s.issue!=Issue::none)return;
    int pose=equivalent(s.specialCode,s.anim);
    if(!pose){s.issue=Issue::action;return;}
    if(pose!=s.anim){s.anim=pose;s.loop=repeat(*identify(pose));s.derived=true;}
}
inline float distance2(const Sample& a,const Sample& b){
    float x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;
    return x*x+y*y+z*z;
}
inline Issue reach(const Sample& me,const Sample& target,float d){
    if(!target.valid)return target.issue;
    if(target.area!=me.area)return Issue::area;
    if(!std::isfinite(d))return Issue::position;
    return d>radius*radius?Issue::outOfRange:Issue::none;
}
// An on-foot update sometimes carries only the idle underneath a scripted
// gesture. Never override an explicit animation, action or out-of-range player.
inline bool needsVisible(const Sample& me,const Sample& s){
    return s.issue==Issue::none&&(missing(s.anim)||neutral(s.anim))&&
        reach(me,s,distance2(me,s))==Issue::none;
}
struct Visible {
    float weight=0;
    int id=0;
    bool loop=false;
    template<class Match> void consider(float amount,float delta,unsigned flags,Match match){
        if(!std::isfinite(amount)||amount<0.5f||!(delta>=0.f))return;
        int candidate=match();if(!candidate)return;
        // A background non-copyable layer should not hide a visible gesture.
        if(id&&((lookup(id)!=nullptr)!=(lookup(candidate)!=nullptr))){
            if(lookup(id))return;
        }else if(amount<=weight)return;
        weight=amount;id=candidate;loop=(flags&2)!=0;
    }
};
struct Result {Sample target{}; Issue issue=Issue::empty;};
// Resolve a numeric ID exactly once, without requiring a nickname or a scoreboard.
// Only the argument-free command searches other slots. Retain a nearby reason
// to explain a failed copy even when nobody is playing an eligible gesture.
template<class Read> Result selectTarget(const Sample& me,int requested,bool info,Read read){
    if(requested==me.player)return {me,info?classify(me):Issue::self};
    Result answer;
    float best=radius*radius;
    bool found=false;
    for(int id=requested==nearest?0:requested;id<=(requested==nearest?maxId:requested);++id){
        if(id==me.player)continue;
        Sample s{};s.player=id;
        read(id,&s,&me);
        float d=distance2(me,s);
        Issue where=reach(me,s,d);
        if(where!=Issue::none){
            if(requested!=nearest)return {s,where};
            continue;
        }
        auto issue=classify(s);
        bool usable=info||issue==Issue::none;
        if((found&&!usable)||(usable==found&&answer.target.valid&&d>=best))continue;
        answer={s,issue};best=d;found=usable;
    }
    return answer;
}
inline std::string explain(const Result& result){
    if(result.issue==Issue::empty)return "No hay otros jugadores visibles a 15 m en tu misma zona.";
    if(result.issue==Issue::self)return "No puedes copiarte a ti mismo. Usa /animinfo con tu ID.";
    auto who="Jugador "+std::to_string(result.target.player)+" | ";
    auto anim="Animacion "+std::to_string(result.target.anim);
    auto g=identify(result.target.anim);
    switch(result.issue){
    case Issue::offline:return who+"No esta conectado.";
    case Issue::unloaded:return who+"SA-MP aun no cargo al personaje en tu pantalla.";
    case Issue::timeout:return who+"Sin actualizaciones de SA-MP. Espera a que vuelva a sincronizar.";
    case Issue::position:return who+"No se pudo leer su posicion.";
    case Issue::area:return who+"Esta en otro interior.";
    case Issue::outOfRange:return who+"Esta a mas de 15 metros.";
    case Issue::onFoot:return who+"Debe estar vivo y a pie.";
    case Issue::action:return who+actionName(result.target.specialCode)+" | Estado especial. Solo consulta.";
    case Issue::moving:return who+"Espera a que este en el suelo.";
    case Issue::missing:return who+"No se detecto una animacion para copiar.";
    case Issue::neutral:return who+anim+" "+(g?label(*g):"")+" | Reposo o movimiento.";
    case Issue::restricted:return who+anim+" "+(g?label(*g):"")+(g&&g->kind==Kind::object?
        " | Es de un objeto.":" | No habilitada para copiar a pie.");
    case Issue::unknown:return who+anim+" no reconocida para copiar por SyncMP.";
    default:return who+"No se pudo leer la animacion.";
    }
}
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
    return missing(id)||neutral(id)||lookup(id);
}
void configure(const wchar_t* ini);
void commands();
void playId(int id,bool loop);
void tick(bool menuOpen);
void reset();
}
