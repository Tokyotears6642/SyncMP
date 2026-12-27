#include <windows.h>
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
enum class Action { Ask,Play,Release,Stop };
struct Api {
    bool (*read)(int,Sample*);
    bool (*perform)(Action,Clip);
    bool (*stopTyped)();
    bool (*hosted)();
};
template<class T> T readField(const void* base,size_t offset){
    return *reinterpret_cast<const T*>(static_cast<const unsigned char*>(base)+offset);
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
    template<class Player> static bool sample(Player* p,Sample* out){
        if(!p||!p->m_pPed||!p->m_pPed->m_pGamePed)return false;
        auto ped=p->m_pPed->m_pGamePed;
        // CPed and CEntity fields for the same validated 1.0 US versions
        // used by roleplay.cpp. No writes to ped or network state.
        if(!(readField<float>(ped,0x540)>0.f)||(readField<unsigned char>(ped,0x46d)&1))return false;
        auto matrix=readField<const unsigned char*>(ped,0x14);
        if(!matrix)return false;
        out->x=readField<float>(matrix,0x30);
        out->y=readField<float>(matrix,0x34);
        out->z=readField<float>(matrix,0x38);
        out->area=readField<unsigned char>(ped,0x2f);
        auto& data=p->m_onfootData;
        if(data.m_nSpecialAction || std::abs(data.m_speed.z)>=0.08f)return false;
        auto anim=data.m_animation;
        if(!anim.m_nId)anim=p->m_animation;
        out->anim=anim.m_nId;out->loop=anim.m_nLoopA!=0;
        out->valid=true;return true;
    }
    static bool read(int id,Sample* out){
        __try {
            auto p=pool();if(!p)return false;
            if(id<0){
                auto l=p->GetLocalPlayer();
                if(!l||!l->m_bIsActive||l->m_bIsWasted||l->m_bDoesSpectating)return false;
                return sample(l,out);
            }
            if(id>1003||!p->IsConnected(id))return false;
            auto r=p->GetPlayer(id);
            return r&&r->m_nState==17&&r->m_nStatus!=2&&!r->m_nSpecialAction&&sample(r,out);
        }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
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
            if(action==Action::Release){if(!builtin)game->ReleaseAnimation(g->lib);return true;}
            if(!builtin&&!game->IsAnimationLoaded(g->lib)){
                if(action==Action::Ask)game->RequestAnimation(g->lib);
                return false;
            }
            if(action==Action::Play)
                l->m_pPed->PerformAnimation(g->name,g->lib,4.1f,clip.loop?1:0,0,0,0,0);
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
std::string label(const Gesture& g){return std::string(g.lib)+" / "+g.name;}
void run(const char* args,bool info,bool replay){
    const auto a=api();
    if(!a||!client::playing()||session.mode!=0)return;
    int requested=parse(args?args:"");
    if(requested==invalid||(replay&&requested!=nearest)){
        client::chat(replay?"Uso: /lastanim":info?"Uso: /animinfo [ID]":"Uso: /copyanim [ID]");return;
    }
    Sample me{};
    if(!a->read(-1,&me)){client::chat("Debes estar a pie y sin acciones especiales.");return;}
    Clip clip=session.play.last;
    if(!replay){
        Pick pick;
        auto list=client::players();
        for(auto& p:list)if(p.local)me.player=p.id;
        if(me.player<0)return;
        for(auto& p:list){
            if(requested!=nearest&&p.id!=requested)continue;
            Sample s{};
            if(p.local)s=me;
            else if(!a->read(p.id,&s))continue;
            s.player=p.id;pick.consider(me,s,requested,info);
        }
        auto t=pick.target;
        if(!t.valid){client::chat("No hay un jugador a pie en alcance (15 m).");return;}
        auto g=lookup(t.anim);
        if(info){
            client::chat("Jugador "+std::to_string(t.player)+" | ID "+std::to_string(t.anim)+" | "+
                (g?label(*g):"Sin gesto compatible"));return;
        }
        if(!g){client::chat("Esa animacion no es un gesto compatible. Usa /animinfo [ID].");return;}
        clip={g,t.loop};
    }
    if(!clip.gesture){client::chat("Todavia no copiaste una animacion.");return;}
    if(!canStart(me.anim)){client::chat("Termina primero la accion que estas haciendo.");return;}
    release(*a);session.play.forget();
    session.stopSeen=a->stopTyped();session.space=spaceDown();
    session.play.pending=clip;
    session.play.previous=me.anim;
    session.play.deadline=GetTickCount64()+2500;
    session.requested=!a->perform(Action::Ask,clip);
}
}
void configure(const wchar_t* ini){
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
    if(!a->read(-1,&me)){release(*a);play.forget();return;}
    auto now=GetTickCount64();
    bool down=spaceDown(),cmd=a->stopTyped();
    bool stop=(cmd&&!session.stopSeen)||(down&&!session.space&&!menuOpen&&!client::inputOpen());
    session.space=down;session.stopSeen=cmd;
    if(play.pending.gesture){
        if(stop||!canStart(me.anim)||(me.anim!=play.previous&&lookup(me.anim))||now>=play.deadline){
            if(now>=play.deadline)client::chat("No se pudo cargar la animacion.");
            release(*a);play.forget();return;
        }
        Clip clip=play.pending;
        if(!a->perform(Action::Play,clip))return;
        release(*a);play.begin(clip,me.anim,now);
        client::chat(label(*clip.gesture)+" | Espacio para cancelar.");return;
    }
    play.stopRequested|=stop;
    if(play.owns(me.anim,now)&&play.stopRequested){
        a->perform(Action::Stop,{});play.forget();
    }
}
}
