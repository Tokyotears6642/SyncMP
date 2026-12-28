#include <windows.h>
#include <array>
#include <filesystem>
#include <fstream>
#include <cstring>
#include "copyanim.hpp"
#include "client.hpp"
#include "startup.hpp"
#include "sampapi/0.3.DL-1/CNetGame.h"
#include "sampapi/0.3.DL-1/CGame.h"
#include "sampapi/0.3.DL-1/CInput.h"
#include "sampapi/0.3.7-R1/CNetGame.h"
#include "sampapi/0.3.7-R1/CGame.h"
#include "sampapi/0.3.7-R1/CInput.h"
#include "sampapi/0.3.7-R3-1/CNetGame.h"
#include "sampapi/0.3.7-R3-1/CGame.h"
#include "sampapi/0.3.7-R3-1/CInput.h"
#include "sampapi/0.3.7-R5-1/CNetGame.h"
#include "sampapi/0.3.7-R5-1/CGame.h"
#include "sampapi/0.3.7-R5-1/CInput.h"

namespace syncmp::copyanim {
namespace {
using namespace sampapi;
struct Session {
    Playback play;
    bool space=false,stopSeen=false,requested=false;
    int mode=-1;
} session;
int preference=-1;
enum class Action { Check,Ask,Play,Release,Stop };
struct Api {
    void (*read)(int,Sample*,const Sample*);
    bool (*perform)(Action,Clip);
    bool (*stopTyped)();
    bool (*hosted)();
};
template<class T> T readField(const void* base,size_t offset){
    return *reinterpret_cast<const T*>(static_cast<const unsigned char*>(base)+offset);
}
// GTA SA 1.0 US, Plugin-SDK CAnimManager and RpAnimBlend. GTA can layer
// gestures on an idle pose. Match the exact hierarchy in its loaded block:
// several dance libraries use identical names. Never keep a game pointer.
const void* animBlock(const Gesture& g){
    return reinterpret_cast<const void*(__cdecl*)(const char*)>(0x4D3940)(g.lib);
}
const void* hierarchyFor(const Gesture& g,uint32_t hash){
    auto block=animBlock(g);
    if(!block||!readField<unsigned char>(block,0x10))return nullptr;
    return reinterpret_cast<const void*(__cdecl*)(uint32_t,const void*)>(0x4D39F0)(hash,block);
}
uint32_t animHash(const char* name){
    return reinterpret_cast<uint32_t(__cdecl*)(const char*)>(0x53CF30)(name);
}
int matchHierarchy(const void* hierarchy){
    // Replacements installed by Mod Loader retain the library and clip name.
    // Resolve against GTA's current block, including updates after streaming.
    using Entry=std::pair<uint32_t,int>;
    static const auto keys=[]{
        std::array<Entry,nativeCount+40> result{};
        for(size_t i=0;i<result.size();++i)result[i]={animHash(catalog[i].name),catalog[i].id};
        std::sort(result.begin(),result.end());
        return result;
    }();
    auto hash=readField<uint32_t>(hierarchy,0);
    auto it=std::lower_bound(keys.begin(),keys.end(),Entry{hash,0});
    for(;it!=keys.end()&&it->first==hash;++it){
        auto g=identify(it->second);
        // Automatic facial layers can accompany a full-strength body gesture.
        // Keep them searchable by explicit ID, never pick one over a body pose.
        if((g->id>=1122&&g->id<=1127)||g->kind==Kind::object||neutral(g->id))continue;
        if(hierarchyFor(*g,hash)==hierarchy)return g->id;
    }
    return 0;
}
void visibleGesture(const void* ped,Sample* out){
    __try {
        // Skip this optional fallback on a different or patched engine layout.
        if(*reinterpret_cast<const uint32_t*>(0x4D15E0)!=0x0424448B||
           *reinterpret_cast<const uint32_t*>(0x4D6AB0)!=0x0424448B||
           *reinterpret_cast<const uint32_t*>(0x4D39F0)!=0x0824548B||
           *reinterpret_cast<const uint32_t*>(0x53CF30)!=0x7C8B5756)return;
        auto clump=readField<const void*>(ped,0x18);
        if(!clump||readField<unsigned char>(clump,0)!=2)return;
        using Association=const void*(__cdecl*)(const void*);
        auto a=reinterpret_cast<Association>(0x4D15E0)(clump);
        Visible best;
        for(int n=0;a&&n<16;++n){
            auto h=readField<const void*>(a,0x14);
            if(h)best.consider(readField<float>(a,0x18),readField<float>(a,0x1c),
                readField<unsigned short>(a,0x2e),[h]{return matchHierarchy(h);});
            a=reinterpret_cast<Association>(0x4D6AB0)(a);
        }
        if(best.id){out->anim=best.id;out->loop=best.loop;out->derived=true;}
    }__except(EXCEPTION_EXECUTE_HANDLER){}
}
template<auto Net,auto Game,auto Input> struct Adapter {
    static auto pool(){auto n=Net();return n&&n->m_pPools?n->GetPlayerPool():nullptr;}
    static bool hosted(){
        __try {
            auto n=Net();
            if(!n)return false;
            // Servers with the Pawn module can opt in via their hostname.
            char name[258]{};
            memcpy(name,n->m_szHostname,257);
            return strstr(name,"[CopyAnim]")||strstr(name,"SARP local | El Castillo del Diablo");
        }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    // Never register /stopanim. Leave it to the server, observing only the
    // command predicate while our own local animation is playing.
    static bool stopTyped(){
        __try {
            auto input=Input();
            if(!input||input->m_nTotalRecall<=0)return false;
            auto* s=input->m_szRecallBufffer[0];
            return (!_strnicmp(s,"/stopanim",9)&&(!s[9]||s[9]==' '))||
                   (!_strnicmp(s,"/pararanim",10)&&(!s[10]||s[10]==' '));
        }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    template<class Pool> static int ownId(Pool* p){
        if constexpr(requires {p->m_nLocalPlayerId;})return p->m_nLocalPlayerId;
        else return p->m_localInfo.m_nId;
    }
    template<bool Local,class Player> static void sample(Player* p,Sample* out,const Sample* viewer){
        if(!p||!p->m_pPed||!p->m_pPed->m_pGamePed)return;
        auto ped=p->m_pPed->m_pGamePed;
        out->issue=Issue::position;
        auto matrix=readField<const unsigned char*>(ped,0x14);
        if(!matrix)return;
        out->x=readField<float>(matrix,0x30);
        out->y=readField<float>(matrix,0x34);
        out->z=readField<float>(matrix,0x38);
        if(!std::isfinite(out->x)||!std::isfinite(out->y)||!std::isfinite(out->z))return;
        out->area=readField<unsigned char>(ped,0x2f);
        out->valid=true;
        if constexpr(!Local){
            if(viewer&&reach(*viewer,*out,distance2(*viewer,*out))!=Issue::none)return;
            // DL-1 has different padding after the on-foot data. Use SA-MP's
            // status accessor and the received packet, never the trailing cache.
            if(p->GetStatus()==2){out->issue=Issue::timeout;return;}
            if(p->m_nState!=17){out->issue=Issue::onFoot;return;}
        }
        if(!(readField<float>(ped,0x540)>0.f)||(readField<unsigned char>(ped,0x46d)&1)){
            out->issue=Issue::onFoot;return;
        }
        auto& data=p->m_onfootData;
        auto anim=data.m_animation;
        if constexpr(Local)anim=p->m_animation;
        out->anim=anim.m_nId;out->loop=anim.m_nLoopA!=0;
        out->specialCode=data.m_nSpecialAction;
        if constexpr(!Local){
            if(!out->specialCode&&special(p->m_nSpecialAction))out->specialCode=p->m_nSpecialAction;
        }
        if constexpr(Local){
            if(out->specialCode){out->issue=Issue::action;return;}
        }
        if(!(std::abs(data.m_speed.z)<0.08f)){out->issue=Issue::moving;return;}
        out->issue=Issue::none;
        if constexpr(!Local){
            if(out->specialCode)resolveSpecial(*out);
            else if(viewer&&needsVisible(*viewer,*out))visibleGesture(ped,out);
        }else if(session.play.active&&(missing(out->anim)||neutral(out->anim))){
            // Some partial and local-only clips never get a SA-MP packet ID.
            Sample live=*out;visibleGesture(ped,&live);
            if(live.derived&&live.anim==session.play.active)*out=live;
        }
    }
    // Each remote slot is isolated so one streaming transition cannot end a search.
    static void read(int id,Sample* out,const Sample* viewer){
        __try {
            auto p=pool();if(!p)return;
            if(id<0){
                out->player=ownId(p);
                if(out->player<0||out->player>maxId)return;
                auto l=p->GetLocalPlayer();
                if(!l||!l->m_bIsActive||l->m_bIsWasted||l->m_bDoesSpectating)return;
                sample<true>(l,out,nullptr);return;
            }
            if(id>maxId||!p->IsConnected(id)){out->issue=Issue::offline;return;}
            sample<false>(p->GetPlayer(id),out,viewer);
        }__except(EXCEPTION_EXECUTE_HANDLER){out->valid=false;out->issue=Issue::unloaded;}
    }
    static bool perform(Action action,Clip clip){
        __try {
            auto game=Game();auto p=pool();auto l=p?p->GetLocalPlayer():nullptr;
            if(!game||!l||!l->m_pPed||!l->m_pPed->m_pGamePed)return false;
            if(action==Action::Stop){
                // Blend into the standard idle once. Never clear unrelated tasks.
                l->m_pPed->PerformAnimation("IDLE_stance","PED",4.1f,0,0,0,0,1);
                return true;
            }
            auto g=clip.gesture;if(!g)return false;
            bool builtin=!strcmp(g->lib,"PED");
            if(action==Action::Check)return builtin||animBlock(*g)!=nullptr;
            if(action==Action::Release){if(!builtin)game->ReleaseAnimation(g->lib);return true;}
            if(!builtin&&!game->IsAnimationLoaded(g->lib)){
                if(action==Action::Ask)game->RequestAnimation(g->lib);
                return false;
            }
            if(action==Action::Play){
                if(!hierarchyFor(*g,animHash(g->name)))return false;
                l->m_pPed->PerformAnimation(g->name,g->lib,4.1f,clip.loop?1:0,0,0,0,0);
            }
            return true;
        }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
};
const Api* api(){
    auto ver=client::version();
#define SYNCMP_ANIM_API(V,Name) if(!strcmp(ver,Name)){using A=Adapter<V::RefNetGame,V::RefGame,V::RefInputBox>;\
    static const Api result{A::read,A::perform,A::stopTyped,A::hosted};return &result;}
    SYNCMP_ANIM_API(v03dl,"0.3.DL-1")
    SYNCMP_ANIM_API(v037r1,"0.3.7-R1")
    SYNCMP_ANIM_API(v037r3,"0.3.7-R3-1")
    SYNCMP_ANIM_API(v037r5,"0.3.7-R5-1")
#undef SYNCMP_ANIM_API
    return nullptr;
}
void release(const Api& a){
    if(session.requested)a.perform(Action::Release,session.play.pending);
    session.requested=false;
}
bool spaceDown(){
    DWORD owner=0;
    GetWindowThreadProcessId(GetForegroundWindow(),&owner);
    return owner==GetCurrentProcessId()&&(GetAsyncKeyState(VK_SPACE)&0x8000);
}
void queueClip(const Api& a,const Sample& me,Clip clip){
    if(!clip.gesture){client::chat("Todavia no copiaste una animacion.");return;}
    if(!lookup(clip.gesture->id)){client::chat("Ese gesto esta desactivado.");return;}
    if(!me.valid||me.issue!=Issue::none||!canStart(me.anim)){
        client::chat("Debes estar a pie y terminar primero tu accion actual.");return;
    }
    if(!a.perform(Action::Check,clip)){
        client::chat("Biblioteca no disponible en tu GTA: "+std::string(clip.gesture->lib));return;
    }
    release(a);session.play.forget();
    session.stopSeen=a.stopTyped();session.space=spaceDown();
    session.play.pending=clip;
    session.play.previous=me.anim;
    session.play.deadline=GetTickCount64()+2500;
    session.requested=!a.perform(Action::Ask,clip);
}
void run(const char* args,bool info,bool replay){
    const auto a=api();
    if(!a||!client::playing()||session.mode!=0)return;
    int requested=parse(args?args:"");
    if(requested==invalid||(replay&&requested!=nearest)){
        client::chat(replay?"Uso: /lastanim":info?"Uso: /animinfo [ID]":"Uso: /copyanim [ID]");return;
    }
    Sample me{};
    a->read(-1,&me,nullptr);
    if(!me.valid){client::chat("Tu personaje aun no esta disponible. Intenta de nuevo al aparecer.");return;}
    if(replay){queueClip(*a,me,session.play.last);return;}
    auto result=selectTarget(me,requested,info,a->read);
    const auto& t=result.target;
    if(result.issue!=Issue::none){client::chat(explain(result));return;}
    auto g=lookup(t.anim);
    if(info||t.specialCode){
        std::string msg="Jugador "+std::to_string(t.player)+" | ";
        if(t.specialCode)msg+=actionName(t.specialCode)+" | Gesto visual ";
        msg+=(t.anim>nativeCount?"Local ":"ID ")+std::to_string(t.anim)+" | "+label(*g);
        client::chat(msg);
    }
    if(!info)queueClip(*a,me,{g,t.loop});
}
}
void playId(int id,bool loop){
    auto g=identify(id);
    if(!g){client::chat("Uso: /playanim ID | Busca el numero en F9 > Animaciones.");return;}
    if(!lookup(id)){
        client::chat(label(*g)+" | Solo consulta o vista previa. No se puede reproducir a pie.");return;
    }
    auto a=api();
    if(!a||!client::playing()){client::chat("Entra en partida para probar el gesto.");return;}
    Sample me{};a->read(-1,&me,nullptr);
    queueClip(*a,me,{g,loop});
}
void configure(const wchar_t* ini){
    rules={};
    std::ifstream options(std::filesystem::path(ini).parent_path()/L"SyncMP/Settings/Animations.txt");
    char line[128]{};
    for(int i=0;i<4096&&options.getline(line,sizeof(line));++i)rules.apply(line);
    wchar_t mode[16]{};
    GetPrivateProfileStringW(L"SyncMP",L"CopyAnimMode",L"auto",mode,16,ini);
    preference=!_wcsicmp(mode,L"server")?1:!_wcsicmp(mode,L"client")?0:-1;
}
void reset(){
    if(session.requested)if(auto a=api())release(*a);
    session={};
}
void commands(){
    auto a=api();if(!a)return;
    if(session.mode<0){
        session.mode=preference<0?int(a->hosted()):preference;
        startupNote(session.mode?"CopyAnim: servidor Pawn":"CopyAnim: cliente");
    }
    client::command("playanim",[](const char* arg){
        int id=parseCatalog(arg?arg:"");auto g=identify(id);
        playId(id,g&&repeat(*g));
    });
    if(session.mode)return; // SA-MP forwards the original commands to Pawn.
    client::command("copyanim",[](const char* s){run(s,false,false);});
    client::command("animinfo",[](const char* s){run(s,true,false);});
    client::command("lastanim",[](const char* s){run(s,false,true);});
}
void tick(bool menuOpen){
    auto& play=session.play;
    if(!play.pending.gesture&&!play.active)return;
    auto a=api();if(!a)return;
    Sample me{};
    a->read(-1,&me,nullptr);
    if(!me.valid||me.issue!=Issue::none){
        if(play.pending.gesture)client::chat("Copia cancelada al cambiar tu estado.");
        release(*a);play.forget();return;
    }
    auto now=GetTickCount64();
    bool down=spaceDown(),cmd=a->stopTyped();
    bool stop=(cmd&&!session.stopSeen)||(down&&!session.space&&!menuOpen&&!client::inputOpen());
    session.space=down;session.stopSeen=cmd;
    if(play.pending.gesture){
        if(stop||!canStart(me.anim)||(me.anim!=play.previous&&lookup(me.anim))||now>=play.deadline){
            if(!stop)client::chat(now>=play.deadline?"No se pudo cargar la animacion "+label(*play.pending.gesture):
                "Copia cancelada al cambiar tu accion.");
            release(*a);play.forget();return;
        }
        Clip clip=play.pending;
        if(!a->perform(Action::Play,clip))return;
        release(*a);play.begin(clip,me.anim,now);
        client::chat(label(*clip.gesture)+(clip.gesture->id>nativeCount?" | Local. Espacio para cancelar.":" | Espacio para cancelar."));return;
    }
    play.stopRequested|=stop;
    if(play.owns(me.anim,now)&&play.stopRequested){
        a->perform(Action::Stop,{});play.forget();
    }
}
}
