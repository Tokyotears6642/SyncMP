#pragma once
#include "visual.hpp"

namespace cars {
// Keep the game's clump installed throughout CEntity::Render. In particular,
// wheel and spoiler nodes that GTA uses to attach upgrades must stay native.
struct VehicleDraw {
    std::vector<RpAtomic*> hidden;
    RpClump* original=nullptr;

    bool begin(RpClump* current,Visual& donor){
        if(original || !current || !donor.clump || donor.texturesOnly || current==donor.clump)return false;
        eachAtomic(current,[&](RpAtomic* a){
            if(!(a->object.object.flags&rpATOMICRENDER) || !a->geometry)return;
            // Additional parts are rendered once, by GTA. Replacement parts
            // (including aftermarket wheels) may only have a component ID.
            if(rw.flags(a)&0x800)return;
            int id=rw.modelId(a);
            if(id>=1000 && id<=1193){
                for(auto f=frame(a);f&&f!=root(current);f=parent(f)){
                    for(auto& p:donor.parts)if(p.src==f){
                        for(auto [obj,variant]:p.objects)visible(obj,false);
                        return;
                    }
                }
                return;
            }
            hidden.push_back(a);
        });
        if(hidden.empty())return false;
        original=current;
        for(auto a:hidden)visible(a,false);
        return true;
    }
    void end(RpClump* current){
        // A detached component may no longer exist. Only touch live members,
        // never dispatch a callback through a cached upgrade pointer.
        if(original && current==original){
            eachAtomic(current,[&](RpAtomic* a){
                if(!(a->object.object.flags&rpATOMICRENDER) &&
                   std::find(hidden.begin(),hidden.end(),a)!=hidden.end())visible(a,true);
            });
        }
        hidden.clear();original=nullptr;
    }
};

inline RwDevice* gameDevice(){
    static_assert(offsetof(RwGlobals,dOpenDevice)==0x10);
    auto engine=*reinterpret_cast<RwGlobals**>(0xC97B24);
    return engine?&engine->dOpenDevice:nullptr;
}

// Glass and upholstery can be in a single atomic. Sorting atomics alone
// cannot stop the windscreen from writing depth before the dashboard.
struct VehiclePass {
    std::vector<std::pair<RpMaterial*,RwUInt8>> saved;
    void hide(const std::vector<RpMaterial*>& materials){
        saved.clear();
        for(auto m:materials){
            saved.emplace_back(m,m->color.alpha);
            m->color.alpha=0;
        }
    }
    void restore(){
        for(auto [m,a]:saved)m->color.alpha=a;
        saved.clear();
    }
    void render(Visual& car,RwDevice* device){
        if(car.glass.empty() || !device || !device->fpRenderStateGet || !device->fpRenderStateSet){
            rw.RpClumpRenderFn(car.clump);return;
        }
        auto get=device->fpRenderStateGet;
        auto set=[&](RwRenderState state,RwUInt32 value){
            return device->fpRenderStateSet(state,reinterpret_cast<void*>(value));
        };
        RwUInt32 write=0,func=0,ref=0;
        if(!get(rwRENDERSTATEZWRITEENABLE,&write) ||
           !get(rwRENDERSTATEALPHATESTFUNCTION,&func) ||
           !get(rwRENDERSTATEALPHATESTFUNCTIONREF,&ref) || !write){
            rw.RpClumpRenderFn(car.clump);return;
        }
        saved.reserve(std::max(car.translucent.size(),car.solid.size()));
        // Keep the previous cutout threshold for bodywork. Discard only
        // zero-alpha pixels on the second pass, with depth testing intact.
        bool complete=false;
        if(set(rwRENDERSTATEALPHATESTFUNCTION,rwALPHATESTFUNCTIONGREATER)
           && set(rwRENDERSTATEALPHATESTFUNCTIONREF,std::min(ref,254u))){
            hide(car.translucent);
            rw.RpClumpRenderFn(car.clump);
            restore();
            if(set(rwRENDERSTATEZWRITEENABLE,0) && set(rwRENDERSTATEALPHATESTFUNCTIONREF,0)){
                hide(car.solid);
                for(auto a:car.glass)
                    if((a->object.object.flags&rpATOMICRENDER)&&a->renderCallBack)a->renderCallBack(a);
                restore();
                complete=true;
            }
        }
        set(rwRENDERSTATEZWRITEENABLE,write);
        set(rwRENDERSTATEALPHATESTFUNCTIONREF,ref);
        set(rwRENDERSTATEALPHATESTFUNCTION,func);
        // A driver or rendering plugin may reject an individual state.
        // Retry with the original settings so windows are still drawn.
        if(!complete)rw.RpClumpRenderFn(car.clump);
    }
};
}
