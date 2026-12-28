#pragma once
#include "animation_library.hpp"
#include <set>
#include <vector>
#include <cstdlib>

namespace syncmp::copyanim {
inline std::string fold(std::string_view s){
    std::string out(s);
    for(auto& c:out){
        if(c=='_'||c=='-')c=' ';
        else if(c>='A'&&c<='Z')c=char(c-'A'+'a');
    }
    return out;
}
inline const char* alias(int id){
    switch(id){
    case 945:return "Saludar";case 1357:return "Reír";case 1238:return "Sentarse";
    case 1215:return "Hablar por teléfono";case 1464:return "Fumar";
    case 405:return "Bailar";case 1169:return "Manos arriba";case 839:return "Reanimar";
    case 353:return "Mirar el reloj";case 1812:return "Pescar";case 471:return "Cansancio";
    case 1184:return "Conversar";case 1745:return "Baile WOP";case 1778:return "Baile G-Funk";
    case 1811:return "Baile Running Man";default:return "";
    }
}
struct Record {
    int key; // Negative keys are special actions in the menu, never animation IDs.
    const Gesture* pose;
    std::string title,lib,search;
    bool playable()const{return pose&&rules.enabled(*pose);}
};
inline Record record(int key){
    auto a=key<0?special(-key):nullptr;
    auto g=identify(a?a->pose:key);
    std::string title=a?a->name:(g?g->name:"");
    if(!a&&g&&*alias(key))title=alias(key);
    std::string lib=a?"ACCIONES":(g?g->lib:"");
    auto term=fold(title+" "+lib+" "+(g?g->name:""));
    if(key==1215)term+=" telefono celular";
    if(key==1357)term+=" reir risa";
    if(g&&dance(g->id))term+=" baile bailar";
    if(g&&adult(*g))term+=" adultos";
    return {key,g,title,lib,term};
}
enum Filter { All, Available, Native, Specials, Adults, Cinema, Objects, Favorites };
struct Browser {
    std::vector<Record> rows;
    std::vector<size_t> results;
    std::set<std::string> libraries;
    std::set<int> favorites;
    void init(){
        if(!rows.empty())return;
        constexpr int first[]={945,1238,1357,405,1215,1464,353,1169,1812,839};
        for(int id:first)rows.push_back(record(id));
        for(auto& g:catalog)if(std::find(std::begin(first),std::end(first),g.id)==std::end(first))rows.push_back(record(g.id));
        for(auto a:actions)if(a.code)rows.push_back(record(-a.code));
        for(auto& row:rows)libraries.insert(row.lib);
    }
    void filter(std::string_view query,int category,const std::string& library){
        results.clear();auto term=fold(query);
        bool numeric=!term.empty()&&term.find_first_not_of("0123456789")==term.npos;
        for(size_t i=0;i<rows.size();++i){
            const auto& row=rows[i];
            if(!library.empty()&&library!=row.lib)continue;
            if(numeric?term!=std::to_string(std::abs(row.key)):row.search.find(term)==std::string::npos)continue;
            auto g=row.pose;
            switch(category){
            case Available:if(!row.playable())continue;break;
            case Native:if(row.key<1||row.key>nativeCount)continue;break;
            case Specials:if(row.key>=0)continue;break;
            case Adults:if(!g||!adult(*g))continue;break;
            case Cinema:if(!g||g->kind!=Kind::cinematic)continue;break;
            case Objects:if(!g||g->kind!=Kind::object)continue;break;
            case Favorites:if(!favorites.contains(row.key))continue;break;
            }
            results.push_back(i);
        }
    }
};
}
