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
    API(RpClumpRender,0x749B20);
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
    int (*modelId)(RpAtomic*)=reinterpret_cast<int(*)(RpAtomic*)>(0x732250);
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
// A plain "wheel_dummy" can group all four wheels. Only the actual
// wheel positions take an instance of the tire geometry.
inline bool wheel(const std::string& s){
    return s=="wheel_rf_dummy" || s=="wheel_lf_dummy" ||
           s=="wheel_rb_dummy" || s=="wheel_lb_dummy" ||
           s=="wheel_rm_dummy" || s=="wheel_lm_dummy";
}
inline bool damagePanel(const std::string& s){
    return s=="bonnet_dummy" || s=="boot_dummy" || s=="windscreen_dummy" ||
           s=="bump_front_dummy" || s=="bump_rear_dummy" ||
           s=="door_lf_dummy" || s=="door_rf_dummy" || s=="door_lr_dummy" || s=="door_rr_dummy";
}
inline void alignPanel(RwFrame* f){
    // GTA collapses the intact/damaged mesh onto its animated pivot. Keep
    // the frame names for state tracking but avoid applying its offset twice.
    auto& m=f->modelling;
    m.right={1,0,0};m.up={0,1,0};m.at={0,0,1};m.pos={};
    m.flags=rwMATRIXTYPEORTHONORMAL | rwMATRIXINTERNALIDENTITY;
}
inline bool movable(const std::string& s) {
    return (s.ends_with("_dummy") && s!="chassis_dummy") || s=="wheel_front" || s=="wheel_rear" ||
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
    float diameter=0;
    void scaleWheel(WheelSizes sizes){
        const float target=name=="wheel_rf_dummy"||name=="wheel_lf_dummy"?sizes.front:sizes.rear;
        if(!tire || !target || !diameter)return;
        auto& m=dst->modelling;
        auto length=[](RwV3d v){return std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);};
        // The live matrix can already carry a wheel upgrade's scale. Normalize
        // once against the replacement mesh, retaining spin, steering and tilt.
        const float actual=diameter*std::max(length(m.up),length(m.at));
        if(!(actual>.01f))return;
        const float k=target/actual;
        if(!(k>=.45f && k<=2.2f) || std::abs(k-1.f)<.06f)return;
        for(auto v:{&m.right,&m.up,&m.at}){v->x*=k;v->y*=k;v->z*=k;}
        m.flags&=~(rwMATRIXTYPEMASK|rwMATRIXINTERNALIDENTITY);
    }
};
// If Mod Loader already supplies this wheel, its live transform contains
// the intended scale. Compare the mesh once per shared pair per draw, without
// keeping pointers to the game's geometry across frames.
struct WheelMatch {
    const RpGeometry *source=nullptr,*donor=nullptr;
    bool equal=false;
    bool matches(const RpGeometry* a,const RpGeometry* b){
        if(!a||!b || a->numVertices<3 || a->numVertices>65535 ||
           a->numVertices!=b->numVertices || a->numTriangles!=b->numTriangles ||
           !a->morphTarget || !b->morphTarget || !a->morphTarget->verts || !b->morphTarget->verts)return false;
        if(source==a && donor==b)return equal;
        source=a;donor=b;
        equal=std::memcmp(a->morphTarget->verts,b->morphTarget->verts,
                          size_t(a->numVertices)*sizeof(RwV3d))==0;
        return equal;
    }
};
inline float wheelDiameter(const RpGeometry* g){
    if(!g || !g->morphTarget || !g->morphTarget->verts ||
        g->numVertices<3 || g->numVertices>65535)return 0;
    const auto* v=g->morphTarget->verts;
    float ymin=v->y,ymax=ymin,zmin=v->z,zmax=zmin;
    for(int i=1;i<g->numVertices;++i){
        ymin=std::min(ymin,v[i].y);ymax=std::max(ymax,v[i].y);
        zmin=std::min(zmin,v[i].z);zmax=std::max(zmax,v[i].z);
    }
    const float y=ymax-ymin,z=zmax-zmin;
    return y>.1f && z>.1f && y<4 && z<4 && std::abs(y-z)<.15f*std::max(y,z)?std::max(y,z):0;
}
struct Restore {void* where; uint32_t value;};
static_assert(sizeof(Restore)==8);

// The renderer already set up the world lights. Only mirror GTA's vehicle
// material initialization and environment map strength on the replacement.
struct VehicleLighting {
    using Setup = RpAtomic* (__cdecl*)(RpAtomic*);
    using Light = float (__thiscall*)(void*, bool);
    using Coeff = RpMaterial* (__cdecl*)(RpMaterial*,void*);
    Setup setup=nullptr;
    Light level=nullptr;
    Coeff coefficient=nullptr;
    int last=-1;
    // plugin-sdk, 1.0 US: CustomPipeAtomicSetup, GetLightingFromCol,
    // SetEnvMapCoeffCB. The latter takes a scaled integer as its user data.
    static VehicleLighting game(){
        return {reinterpret_cast<Setup>(0x5DA610),reinterpret_cast<Light>(0x5447B0),
                reinterpret_cast<Coeff>(0x4C88B0)};
    }
    void update(float ambient,const std::vector<RpMaterial*>& materials){
        if(!coefficient || !std::isfinite(ambient) || ambient<0.f || ambient>8.f)return;
        // Same thousandths as CVehicleModelInfo::SetEnvMapCoeff.
        const int value=int(ambient*.4f*1000.f);
        if(value==last)return;
        for(auto* m:materials)coefficient(m,reinterpret_cast<void*>(uintptr_t(value)));
        last=value;
    }
};
struct Visual {
    VehicleLighting lighting;
    RpClump* clump=nullptr;
    RwTexDictionary* dict=nullptr;
    std::vector<Part> parts;
    std::vector<RpMaterial*> mats;
    std::vector<Restore> changes;
    size_t changed=0;
    bool texturesOnly=false;
    std::vector<std::pair<RpMaterial*,RwTexture*>> swapped;
    WheelSizes sizes;
    std::vector<RpAtomic*> glass;
    std::vector<RpMaterial*> translucent,solid;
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
        Part* tireSource=nullptr;
        bool body=false;
        std::set<RpMaterial*> unique;
        std::vector<RpAtomic*> renderables;
        eachAtomic(clump,[&](RpAtomic* a){
            RwFrame* f=frame(a);
            if(!f||!a->geometry){visible(a,false);return;}
            auto name=node(f);
            bool hidden=name.find("_vlo")!=name.npos||name.ends_with("_lo")||name.starts_with("extra");
            if(hidden){visible(a,false);return;}
            if(name=="chassis"||name=="chassis_hi"||name=="chassis_ok")body=true;
            // Some exporters name the main mesh body or buda. Only accept a
            // real mesh directly under chassis_dummy, never a moving part.
            if((name=="body" || name=="buda") && parent(f) &&
               node(parent(f))=="chassis_dummy" && a->geometry->numVertices>=3 &&
               a->geometry->numTriangles>0 && a->geometry->matList.numMaterials>0)
                body=true;
            auto* part=partOf(f);
            unsigned state=name.find("_dam")!=name.npos ? 2 : name.find("_ok")!=name.npos ? 1 : 0;
            visible(a,state!=2);
            if(part){
                part->objects.emplace_back(a,state);
                if(state==2)part->hasDamage=true;
                if(part->tire && state!=2 && (!tire||name=="wheel")){tire=a;tireSource=part;}
            }
            renderables.push_back(a);
            auto& list=a->geometry->matList;
            bool transparent=false;
            for(int i=0;i<list.numMaterials;++i)if(auto m=list.materials[i]){
                unique.insert(m);
                if(m->color.alpha>0 && m->color.alpha<255)transparent=true;
            }
            if(transparent)glass.push_back(a);
        });
        const bool sedan=kind=="car"||kind=="mtruck"||kind=="quad";
        if(unique.empty()||(sedan&&(!body||!tire)))return false;
        // Configure original atomics only. Wheel clones inherit the pipeline
        // and share materials with the source. Never edit the native clump.
        if(sedan && std::count_if(parts.begin(),parts.end(),[](const Part& p){return p.tire;})<4)return false;
        if(kind=="car")for(auto& part:parts)if(damagePanel(part.name)){
            for(auto [a,variant]:part.objects)
                if(variant && parent(frame(a))==part.dst)alignPanel(frame(a));
        }
        for(auto* a:renderables){
            if(lighting.setup)lighting.setup(a);
            rw.env(a,nullptr);
        }
        // GTA collapses the main wheel onto its dummy before cloning it.
        // Leaving the original on the child applies a second transform to RF only.
        if(sedan && frame(tire)!=tireSource->dst && node(frame(tire))=="wheel")
            rw.RpAtomicSetFrameFn(tire,tireSource->dst);
        const bool glassWheel=tire && std::find(glass.begin(),glass.end(),tire)!=glass.end();
        for(auto& p:parts)if(p.tire){
            if(p.objects.empty()&&tire){
                auto* copy=rw.RpAtomicCloneFn(tire);
                if(!copy)return false;
                rw.RpAtomicSetFrameFn(copy,p.dst);
                rw.RpClumpAddAtomicFn(clump,copy);
                p.objects.emplace_back(copy,0);
                if(glassWheel)glass.push_back(copy);
            }
            for(auto [a,variant]:p.objects)if(variant!=2)
                p.diameter=std::max(p.diameter,wheelDiameter(a->geometry));
        }
        mats.assign(unique.begin(),unique.end());
        for(auto m:mats){
            if(m->color.alpha==255)solid.push_back(m);
            else if(m->color.alpha)translucent.push_back(m);
        }
        changes.resize(4*mats.size()+1);
        for(auto* m:mats)if(m->texture && !_strnicmp(m->texture->name,"carplate",8))plates.push_back(m);
        return true;
    }
    void sync(RpClump* current,RwTexture* customPlate=nullptr){
        // The game has already set the plate texture and vehicle colours for this draw.
        RwTexture* plate=nullptr;
        eachAtomic(current,[&](RpAtomic* a){
            if(!a->geometry || !(a->object.object.flags&rpATOMICRENDER))return;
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
            for(auto& p:parts)if(!p.src&&!_strnicmp(name,p.name.c_str(),24)){p.src=f;break;}
        };
        eachFrame(root(current),match);
        WheelMatch wheels;
        eachAtomic(current,[&](RpAtomic* a){
            auto* f=frame(a);
            // Some loaders leave _ok / _dam or a tuned wheel on a child node.
            // Prefer the nearest matching animated parent in either hierarchy.
            for(;f&&f!=root(current);f=parent(f))for(auto& p:parts)if(p.src==f){
                p.state|=4; // This frame has a counterpart in the game.
                if(a->object.object.flags&rpATOMICRENDER){
                    p.state|=8;
                    p.state|=rw.flags(a)&3;
                    if(p.tire)for(auto [obj,variant]:p.objects){
                        if(variant!=2 && wheels.matches(a->geometry,obj->geometry)){
                            p.state|=16; // Keep GTA's scale for this matching wheel.
                            break;
                        }
                    }
                }
                return;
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
            if(!(p.state&16))p.scaleWheel(sizes);
            const bool damaged=(p.state&2)&&!(p.state&1)&&p.hasDamage;
            for(auto [a,variant]:p.objects){
                const bool absent=(p.state&12)==4;
                visible(a,!absent&&(variant==0||variant==(damaged?2u:1u)));
            }
        }
        root(clump)->modelling=*rw.RwFrameGetLTMFn(root(current));
        rw.RwFrameUpdateObjectsFn(root(clump));
    }
    void lightFor(void* car){
        if(car && !texturesOnly && lighting.level)lighting.update(lighting.level(car,false),mats);
    }
    void colors(){
        if(texturesOnly)return;
        auto* cursor=changes.data();
        for(auto* m:mats)rw.paint(m,&cursor);
        changed=cursor-changes.data();
    }
    void previewPose(){
        for(auto& p:parts){
            auto& m=p.dst->modelling;
            m=p.bind;
            if(p.tire && p.name.starts_with("wheel_l") && m.right.x>0){
                for(auto v:{&m.right,&m.up}){v->x=-v->x;v->y=-v->y;v->z=-v->z;}
                m.flags&=~rwMATRIXINTERNALIDENTITY;
            }
            p.scaleWheel(sizes);
            for(auto [a,variant]:p.objects)visible(a,variant!=2);
        }
    }
    void reset(){
        for(auto& p:parts)p.src=nullptr;
        for(auto i=swapped.rbegin();i!=swapped.rend();++i)i->first->texture=i->second;
        swapped.clear();
        while(changed){auto& e=changes[--changed];std::memcpy(e.where,&e.value,4);}
    }
};
}


