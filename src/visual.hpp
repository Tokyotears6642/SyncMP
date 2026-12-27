#pragma once
#include "catalog.hpp"
#include <set>
#include <memory>
#define rwPLUGIN_ID 0x01
#include <rwcore.h>
#include <rpworld.h>

namespace cars {
static_assert(sizeof(void*)==4);
static_assert(offsetof(RpAtomic,geometry)==0x18);
static_assert(offsetof(RwFrame,modelling)==0x10);
// RenderWare entry points from plugin-sdk, GTA SA 1.0 US. No code runs here on other builds.
struct RwApi {
#define API(name,addr) decltype(&name) name##Fn=reinterpret_cast<decltype(&name)>(addr)
    API(RwStreamOpen,0x7ECEF0);
    API(RwStreamClose,0x7ECE20);
    API(RwStreamFindChunk,0x7ED2D0);
    API(RwTexDictionaryStreamRead,0x804C30);
    API(RwTexDictionaryGetCurrent,0x7F3A90);
    API(RwTexDictionarySetCurrent,0x7F3A70);
    API(RwTexDictionaryDestroy,0x7F36A0);
    API(RpClumpStreamRead,0x74B420);
    API(RpClumpDestroy,0x74A310);
    API(RpAtomicClone,0x749E60);
    API(RpClumpAddAtomic,0x74A490);
    API(RpAtomicSetFrame,0x74BF20);
    API(RwFrameGetLTM,0x7F0990);
    API(RwFrameUpdateObjects,0x7F0910);
#undef API
    void (*common)()=reinterpret_cast<void(*)()>(0x4C75A0);
    void (*endCommon)()=reinterpret_cast<void(*)()>(0x4C75C0);
    char* (*node)(RwFrame*)=reinterpret_cast<char*(*)(RwFrame*)>(0x72FB30);
    int (*flags)(RpAtomic*)=reinterpret_cast<int(*)(RpAtomic*)>(0x732370);
    RpAtomic* (*env)(RpAtomic*,void*)=reinterpret_cast<RpAtomic*(*)(RpAtomic*,void*)>(0x4C9410);
    RpMaterial* (*paint)(RpMaterial*,void*)=reinterpret_cast<RpMaterial*(*)(RpMaterial*,void*)>(0x4C8220);
};
inline RwApi rw;
struct Stream {
    RwMemory mem;
    RwStream* stream;
    explicit Stream(Bytes& b):mem{b.data(),b.size()},stream(rw.RwStreamOpenFn(rwSTREAMMEMORY,rwSTREAMREAD,&mem)){}
    ~Stream(){if(stream)rw.RwStreamCloseFn(stream,nullptr);}
    bool find(unsigned kind)const{return stream && rw.RwStreamFindChunkFn(stream,kind,nullptr,nullptr);}
};
struct DictionaryScope {
    RwTexDictionary* old=rw.RwTexDictionaryGetCurrentFn();
    bool usingCommon=false;
    void select(RwTexDictionary* dict){
        rw.RwTexDictionarySetCurrentFn(dict);
        rw.common();
        usingCommon=true;
    }
    ~DictionaryScope(){
        if(usingCommon)rw.endCommon();
        rw.RwTexDictionarySetCurrentFn(old);
    }
};
inline RwFrame* root(RpClump* c){return static_cast<RwFrame*>(c->object.parent);}
inline RwFrame* frame(RpAtomic* a){return static_cast<RwFrame*>(a->object.object.parent);}
inline RwFrame* parent(RwFrame* f){return static_cast<RwFrame*>(f->object.parent);}
inline std::string node(RwFrame* f){
    auto s=rw.node(f);
    return s ? fold(std::string(s,strnlen(s,24))) : "";
}
template<class Fn> void eachAtomic(RpClump* c,Fn cb){
    auto* h=&c->atomicList.link;
    for(auto* p=h->next;p!=h;p=p->next)cb(reinterpret_cast<RpAtomic*>(reinterpret_cast<char*>(p)-offsetof(RpAtomic,inClumpLink)));
}
template<class Fn> void eachFrame(RwFrame* f,Fn& cb){
    cb(f);
    for(auto* sub=f->child;sub;sub=sub->next)eachFrame(sub,cb);
}
inline bool wheel(const std::string& s){return s.starts_with("wheel_")&&s.ends_with("_dummy");}
inline bool movable(const std::string& s) {
    return s.ends_with("_dummy") || s=="wheel_front" || s=="wheel_rear" ||
        s=="forks_front"||s=="forks_rear"||s=="rudder"||s=="moving_rotor"||
        s=="static_rotor"||s=="moving_rotor2"||s=="static_rotor2"||
        s=="prop_static"||s=="prop_blur";
}
inline void visible(RpAtomic* a,bool on){
    auto& flags=a->object.object.flags;
    if(on)flags|=rpATOMICRENDER;else flags&=~rpATOMICRENDER;
}
struct Part {
    std::string name;
    RwFrame* dst;
    RwMatrix bind;
    bool tire;
    // 0 = permanent, 1 = intact, 2 = damaged.
    std::vector<std::pair<RpAtomic*,unsigned>> objects;
    RwFrame* src=nullptr;
    unsigned state=0;
    bool hasDamage=false;
};
struct Restore {void* where; uint32_t value;};
static_assert(sizeof(Restore)==8);

struct Visual {
    RpClump* clump=nullptr;
    RwTexDictionary* dict=nullptr;
    std::vector<Part> parts;
    std::vector<RpMaterial*> mats;
    std::vector<Restore> changes;
    size_t changed=0;
    bool texturesOnly=false;
    std::vector<std::pair<RpMaterial*,RwTexture*>> swapped;
    std::vector<RpAtomic*> upgrades;
    std::vector<RpMaterial*> plates;
    Visual()=default;
    Visual(const Visual&)=delete;
    ~Visual(){
        if(clump)rw.RpClumpDestroyFn(clump);
        if(dict)rw.RwTexDictionaryDestroyFn(dict);
    }
    bool load(const Files& files){
        Bytes d=read(files.dff,32),t=read(files.txd,64);
        return load(d,t,"car",false);
    }
    bool load(Bytes& d,Bytes& t,const std::string& kind,bool txdOnly,bool useCommon=true){
        texturesOnly=txdOnly;
        if((!texturesOnly&&!prepare(d,true))||!prepare(t,false))return false;
        {
            DictionaryScope ctx;
            {Stream in(t); if(!in.find(rwID_TEXDICTIONARY))return false;
             dict=rw.RwTexDictionaryStreamReadFn(in.stream);}
            if(!dict)return false;
            if(texturesOnly)return true;
            if(useCommon)ctx.select(dict);else rw.RwTexDictionarySetCurrentFn(dict);
            Stream in(d); if(!in.find(rwID_CLUMP))return false;
            clump=rw.RpClumpStreamReadFn(in.stream);
        }
        return clump && clump->object.type==rpCLUMP && root(clump) && setup(kind);
    }
    Part* partOf(RwFrame* f){
        for(;f && f!=root(clump);f=parent(f))
            for(auto& p:parts)if(p.dst==f)return &p;
        return nullptr;
    }
    bool setup(const std::string& kind="car"){
        auto collect=[&](RwFrame* f){
            auto name=node(f);
            if(movable(name))parts.push_back({name,f,f->modelling,wheel(name)});
        };
        eachFrame(root(clump),collect);
        RpAtomic* tire=nullptr;
        bool body=false;
        std::set<RpMaterial*> unique;
        eachAtomic(clump,[&](RpAtomic* a){
            RwFrame* f=frame(a);
            if(!f||!a->geometry){visible(a,false);return;}
            auto name=node(f);
            bool hidden=name.find("_vlo")!=name.npos||name.ends_with("_lo")||name.starts_with("extra");
            if(hidden){visible(a,false);return;}
            if(name=="chassis"||name=="chassis_hi"||name=="chassis_ok")body=true;
            auto* part=partOf(f);
            unsigned state=name.find("_dam")!=name.npos ? 2 : name.find("_ok")!=name.npos ? 1 : 0;
            visible(a,state!=2);
            if(part){
                part->objects.emplace_back(a,state);
                if(state==2)part->hasDamage=true;
                if(part->tire&&(!tire||name=="wheel"))tire=a;
            }
            rw.env(a,nullptr);
            auto& list=a->geometry->matList;
            for(int i=0;i<list.numMaterials;++i)if(list.materials[i])unique.insert(list.materials[i]);
        });
        const bool sedan=kind=="car"||kind=="mtruck"||kind=="quad";
        if(unique.empty()||(sedan&&(!body||!tire)))return false;
        int wheels=0;
        for(auto& p:parts)if(p.tire){
            ++wheels;
            if(!p.objects.empty()||!tire)continue;
            auto* copy=rw.RpAtomicCloneFn(tire);
            if(!copy)return false;
            rw.RpAtomicSetFrameFn(copy,p.dst);
            rw.RpClumpAddAtomicFn(clump,copy);
            p.objects.emplace_back(copy,0);
        }
        mats.assign(unique.begin(),unique.end());
        changes.resize(4*mats.size()+1);
        for(auto* m:mats)if(m->texture && !_strnicmp(m->texture->name,"carplate",8))plates.push_back(m);
        return !sedan || wheels>=4;
    }
    void sync(RpClump* current,RwTexture* customPlate=nullptr){
        // The game has already set the plate texture and vehicle colours for this draw.
        RwTexture* plate=nullptr;
        eachAtomic(current,[&](RpAtomic* a){
            if(!a->geometry || !(a->object.object.flags&rpATOMICRENDER))return;
            if(!texturesOnly && (rw.flags(a)&0x800))upgrades.push_back(a);
            auto& ml=a->geometry->matList;
            for(int i=0;i<ml.numMaterials;i++){
                auto* m=ml.materials[i];if(!m||!m->texture)continue;
                auto* n=m->texture->name;
                if(!texturesOnly){if(!_strnicmp(n,"carplate",8))plate=m->texture;continue;}
                auto* rep=reinterpret_cast<decltype(&RwTexDictionaryFindNamedTexture)>(0x7F39F0)(dict,n);
                if(rep && rep!=m->texture){swapped.emplace_back(m,m->texture);m->texture=rep;}
            }
        });
        if(texturesOnly)return;
        if(customPlate)plate=customPlate;
        if(plate)for(auto m:plates){swapped.emplace_back(m,m->texture);m->texture=plate;}
        for(auto& p:parts){p.src=nullptr;p.state=0;}
        // Reacquire every frame. Never retain a borrowed GTA vehicle between draws.
        auto match=[&](RwFrame* f){
            char* name=rw.node(f);
            if(!name || !*name)return;
            for(auto& p:parts)if(!_strnicmp(name,p.name.c_str(),24)){p.src=f;break;}
        };
        eachFrame(root(current),match);
        eachAtomic(current,[&](RpAtomic* a){
            auto* f=frame(a);
            for(auto& p:parts)if(f && p.src==f){
                p.state|=4; // This frame has a counterpart in the game.
                if(a->object.object.flags&rpATOMICRENDER){
                    p.state|=8;
                    p.state|=rw.flags(a)&3;
                }
                break;
            }
        });
        for(auto& p:parts){
            p.dst->modelling=p.bind;
            if(p.src){
                auto& m=p.dst->modelling;
                m=p.src->modelling;
                // Keep the replacement's pivots, use the live orientation and suspension.
                auto z=m.pos.z; m.pos=p.bind.pos;
                if(p.tire)m.pos.z=z;
                m.flags&=~rwMATRIXINTERNALIDENTITY;
            }
            const bool damaged=(p.state&2)&&!(p.state&1)&&p.hasDamage;
            for(auto [a,variant]:p.objects){
                const bool absent=(p.state&12)==4;
                visible(a,!absent&&(variant==0||variant==(damaged?2u:1u)));
            }
            p.src=nullptr;
        }
        root(clump)->modelling=*rw.RwFrameGetLTMFn(root(current));
        rw.RwFrameUpdateObjectsFn(root(clump));
    }
    void colors(){
        if(texturesOnly)return;
        auto* cursor=changes.data();
        for(auto* m:mats)rw.paint(m,&cursor);
        changed=cursor-changes.data();
    }
    void renderUpgrades(){
        for(auto a:upgrades)if(a->renderCallBack)a->renderCallBack(a);
    }
    void reset(){
        upgrades.clear();
        for(auto i=swapped.rbegin();i!=swapped.rend();++i)i->first->texture=i->second;
        swapped.clear();
        while(changed){auto& e=changes[--changed];std::memcpy(e.where,&e.value,4);}
    }
};
}


