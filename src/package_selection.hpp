#pragma once
#include "library.hpp"
#include "menu.hpp"
#include "packs.hpp"
#include <stdexcept>

namespace syncmp {
inline bool canExport(const Asset& a) {
    return !a.plate && !a.nick.empty() && a.nick!="*" && !a.txd.empty() &&
        (a.cat=="skins" || a.cat=="vehicles" || a.cat=="weapons" || a.cat=="accessories");
}

// Resolve UI keys against the active library, never treat form fields as input paths.
inline packs::ExportRequest selectedFiles(const Library& library,const ui::PackDraft& draft){
    packs::ExportRequest request{draft.nick,draft.name,draft.author,draft.version};
    const auto owner=fold(draft.nick);
    if(draft.keys.empty())throw std::runtime_error("Elegí al menos un recurso.");
    for(const auto& key:draft.keys){
        auto it=library.all.find(key);
        if(it==library.all.end() || !canExport(it->second) || fold(it->second.nick)!=owner)
            throw std::runtime_error("Cambió la biblioteca. Revisá la selección del personaje.");
        const auto& a=it->second;
        std::string category=a.cat;
        category[0]=char(category[0]-'a'+'A');
        auto name=a.name;
        // Old custom_models cars use Nick_sultan.dff instead of Vehicles/sultan.dff.
        if(a.cat=="vehicles" && !library.known.contains(fold(name)))name=std::to_string(a.id);
        std::replace(name.begin(),name.end(),' ','_');
        const auto stem=category+"/"+name;
        if(!a.dff.empty())request.files.push_back({stem+".dff",a.dff});
        request.files.push_back({stem+".txd",a.txd});
        if(a.cat=="accessories" && !a.ini.empty())request.files.push_back({stem+".ini",a.ini});
    }
    if(!draft.cover.empty()){
        auto it=library.covers.find(draft.cover);
        if(it==library.covers.end())throw std::runtime_error("Recargá el catálogo y elegí una portada disponible.");
        request.preview=it->second.first;
    }
    return request;
}
}
