#pragma once
#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>

namespace syncmp::copyanim {
enum class Kind { person, object, adult, cinematic };
struct Gesture { int id; const char *lib, *name; Kind kind; };
inline constexpr Gesture catalog[] = {
#include "anim_catalog.inc"
};
inline constexpr int defaults[] = {
#include "gesture_ids.inc"
};
inline constexpr int nativeCount=1812, extraFirst=2001, extraEnd=2040, cutFirst=3001;
static_assert(std::size(catalog)==1812+40+974);
inline constexpr const Gesture* identify(int id){
    if(id>=1&&id<=nativeCount)return &catalog[id-1];
    if(id>=extraFirst&&id<=extraEnd)return &catalog[nativeCount+id-extraFirst];
    if(id>=cutFirst&&id<cutFirst+974)return &catalog[nativeCount+40+id-cutFirst];
    return nullptr;
}
inline constexpr bool adult(const Gesture& g){
    return g.kind==Kind::adult||(g.id>=1470&&g.id<=1489)||(g.id>=992&&g.id<=994);
}
// A catalog number is not an on-foot permission. Internal IDs never come from
// network packets. Only the local menu and a matching live hierarchy use them.
inline constexpr bool standard(const Gesture& g){
    return g.kind==Kind::adult||(g.kind==Kind::person&&std::binary_search(std::begin(defaults),std::end(defaults),g.id));
}
inline constexpr bool optional(const Gesture& g){
    // Optional prop-dependent sequences. No movement, weapons or game tasks.
    return g.kind==Kind::person&&((g.id>=383&&g.id<=384)||(g.id>=925&&g.id<=931)||
        (g.id>=841&&g.id<=842)||(g.id>=851&&g.id<=852)||(g.id>=606&&g.id<=608));
}
struct Rules {
    std::array<signed char,extraEnd+1> changes{};
    bool apply(std::string_view line){
        if(line.size()<2||(line.front()!='+'&&line.front()!='-'))return false;
        int n=0;
        auto end=line.data()+line.size();
        auto r=std::from_chars(line.data()+1,end,n);
        auto g=identify(n);
        if(r.ec!=std::errc{}||r.ptr!=end||!g||(!standard(*g)&&!optional(*g)))return false;
        changes[n]=line.front()=='+'?1:-1;return true;
    }
    bool enabled(const Gesture& g)const{
        if(g.id<1||g.id>extraEnd)return false;
        const int rule=changes[g.id];
        return rule==0?standard(g):rule==1&&(standard(g)||optional(g));
    }
};
inline Rules rules;
inline const Gesture* lookup(int id){
    auto g=identify(id);
    return g&&rules.enabled(*g)?g:nullptr;
}
struct Special {int code;const char* name;int pose;};
// These are wire codes, not ordinal values from a particular SDK enum.
// Equivalents are visual only. Never copy inventory, flags or player state.
inline constexpr Special actions[]={
    {0,"Sin accion",0},{1,"Agachado",0},{2,"Jetpack",0},{3,"Entrando a un vehiculo",0},
    {4,"Saliendo de un vehiculo",0},{5,"Baile 1",405},{6,"Baile 2",1745},
    {7,"Baile 3",1778},{8,"Baile 4",1811},{10,"Manos arriba",1169},
    {11,"Telefono",1215},{12,"Sentado",1238},{13,"Guardar telefono",0},
    {20,"Beber cerveza",16},{21,"Fumar",1464},{22,"Beber vino",16},{23,"Beber Sprunk",16},
    {24,"Esposado",0},{25,"Cargar objeto",0},{68,"Orinar",984}
};
inline constexpr const Special* special(int code){
    for(auto& a:actions)if(a.code==code)return &a;
    return nullptr;
}
inline constexpr bool dance(int id){
    return (id>=403&&id<=415)||(id>=1713&&id<=1811);
}
inline int equivalent(int code,int synced){
    auto a=special(code);
    if(!a||!a->pose)return 0;
    if(code>=5&&code<=8&&dance(synced)&&lookup(synced)){
        int family=synced<=415?5:6+(synced-1713)/33;
        if(family==code)return synced;
    }
    return a->pose;
}
inline bool repeat(const Gesture& g){
    std::string_view name(g.name);
    return name.find("loop")!=name.npos||name.find("LOOP")!=name.npos||name.find("Loop")!=name.npos||
        g.id==1169||g.id==1215||g.id==1238||g.id==1812||g.id==1184||g.id==1186;
}
inline std::string label(const Gesture& g){return std::string(g.lib)+" / "+g.name;}
inline std::string actionName(int code){
    auto a=special(code);
    return std::string(a?a->name:"Accion desconocida")+" ("+std::to_string(code)+")";
}
inline int parseCatalog(std::string_view arg){
    auto a=arg.find_first_not_of(" \t");if(a==arg.npos)return 0;
    auto end=arg.data()+arg.find_last_not_of(" \t")+1;
    int id=0;auto r=std::from_chars(arg.data()+a,end,id);
    return r.ec==std::errc{}&&r.ptr==end&&identify(id)?id:0;
}
}
