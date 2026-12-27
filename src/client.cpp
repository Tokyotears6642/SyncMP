#include <windows.h>
#include <algorithm>
#include <cstring>
#include "client.hpp"
#include "chatline.hpp"
#include "startup.hpp"
#include "sampapi/0.3.DL-1/CObject.h"
#include "sampapi/0.3.7-R1/CObject.h"
#include "sampapi/0.3.7-R3-1/CObject.h"
#include "sampapi/0.3.7-R5-1/CObject.h"
#include "sampapi/0.3.DL-1/CCustomModels.h"
#include "sampapi/0.3.DL-1/CNetGame.h"
#include "sampapi/0.3.DL-1/CInput.h"
#include "sampapi/0.3.DL-1/CChat.h"
#include "sampapi/0.3.DL-1/CGame.h"
#include "sampapi/0.3.DL-1/CDialog.h"
#include "sampapi/0.3.DL-1/CScoreboard.h"
#include "sampapi/0.3.DL-1/CObjectEdit.h"
#include "sampapi/0.3.DL-1/CObjectSelection.h"
#include "sampapi/0.3.DL-1/CTextDrawSelection.h"
#include "sampapi/0.3.7-R1/CNetGame.h"
#include "sampapi/0.3.7-R1/CInput.h"
#include "sampapi/0.3.7-R1/CChat.h"
#include "sampapi/0.3.7-R1/CGame.h"
#include "sampapi/0.3.7-R1/CDialog.h"
#include "sampapi/0.3.7-R3-1/CNetGame.h"
#include "sampapi/0.3.7-R3-1/CInput.h"
#include "sampapi/0.3.7-R3-1/CChat.h"
#include "sampapi/0.3.7-R3-1/CGame.h"
#include "sampapi/0.3.7-R3-1/CDialog.h"
#include "sampapi/0.3.7-R5-1/CNetGame.h"
#include "sampapi/0.3.7-R5-1/CInput.h"
#include "sampapi/0.3.7-R5-1/CChat.h"
#include "sampapi/0.3.7-R5-1/CGame.h"
#include "sampapi/0.3.7-R5-1/CDialog.h"
namespace client {
namespace {
using namespace sampapi;
static_assert(offsetof(v03dl::CNetGame,m_nGameState)==0x3cd);
static_assert(offsetof(v03dl::CNetGame,m_pPools)==0x3de);
template<class T> T& field(void* a,size_t o){return *reinterpret_cast<T*>((uintptr_t)a+o);}
struct Raw {void* ped; char name[25]; int id,skin; bool local;};
struct Car {uintptr_t token; int id;char plate[33];};
struct Interface{
 const char* label;
 bool (*connected)();bool(*busy)();void(*cursor)(bool);
 void(*chat)(const char*);bool(*bind)(const char*,Cmd);
 bool(*address)(char*,int*);
 bool(*person)(void*,Raw*);int(*players)(Raw*);
 bool(*vehicle)(void*,Car*);
 void(*hideChat)(bool);
 void(*attachments)(int,void*,bool,Attachments*);
 bool (*playing)();
};
template<auto Net,auto Game,auto Input,auto Chat,auto Dialog> struct Bridge {
 static auto net(){
    auto g=Net();
    using T=std::remove_pointer_t<decltype(g)>;
    return g && g->GetState()==T::GAME_MODE_CONNECTED && g->m_pPools ?g:nullptr;
 }
 static bool connected(){
    __try{return net()!=nullptr;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}
 }
 static bool playing(){
    __try{
        auto g=net();if(!g||!Chat())return false;
        auto pool=g->GetPlayerPool();if(!pool)return false;
        auto player=pool->GetLocalPlayer();
        return player&&(player->m_bIsActive||player->m_bDoesSpectating);
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
 }
 static constexpr bool dl=std::is_same_v<std::remove_reference_t<decltype(*Game())>,v03dl::CGame>;
 static bool nativePanel(){
    if constexpr(dl){
        // En DL el modo del cursor puede seguir marcado al volver del chat.
        // Consultar a las interfaces que realmente lo usan.
        auto board=v03dl::RefScoreboard();
        auto selector=v03dl::RefTextDrawSelection();
        auto editor=v03dl::RefObjectEdit();
        auto objects=v03dl::RefObjectSelection();
        return (board&&board->m_bIsEnabled==TRUE)||(selector&&selector->m_bIsActive==TRUE)
            ||(editor&&editor->m_bEnabled==TRUE)||(objects&&objects->m_bIsActive==TRUE)
            ||(Game()&&Game()->IsMenuVisible());
    }else return !ours&&Game()&&Game()->m_nCursorMode!=0;
 }
 static bool other(){return (Input()&&Input()->m_bEnabled)||(Dialog()&&Dialog()->m_bIsActive);}
 static inline bool ours=false;
 static inline int saved=0;
 static int inputState(){
    __try{
        if(!net())return 1;
        if(Input()&&Input()->m_bEnabled)return 2;
        if(Dialog()&&Dialog()->m_bIsActive)return 3;
        if(nativePanel())return 4;
        return 0;
    }__except(EXCEPTION_EXECUTE_HANDLER){return 5;}
 }
 static bool busy(){
    const auto reason=inputState();
    static int previous=-1;
    static unsigned noted=0;
    if(reason!=previous && noted<10){
        static const char* states[]={"Menu disponible","Menu espera conexion","Menu espera cierre del chat",
            "Menu espera cierre del dialogo","Menu espera cierre de panel nativo","No se pudo consultar la interfaz"};
        syncmp::startupNote(states[reason]);previous=reason;++noted;
    }
    return reason!=0;
 }
 static void cursor(bool show){
    __try{
      auto g=Game();
      if(show && !ours && g && !busy()){
        saved=dl?0:g->m_nCursorMode;g->SetCursorMode(2,FALSE);ours=true;
      }else if(!show && ours){
        ours=false;
        if(g && !other() && (dl?!nativePanel():g->m_nCursorMode==2))g->SetCursorMode(saved,TRUE);
      }
    }__except(EXCEPTION_EXECUTE_HANDLER){ours=false;}
 }
 static void chat(const char* s){
    __try{if(Chat())Chat()->AddMessage(0xffbaa1ff,s);}__except(EXCEPTION_EXECUTE_HANDLER){}
 }
 static bool bind(const char* name,Cmd handler){
    __try{
        auto box=Input();
        if(!box||box->m_nCommandCount<0||box->m_nCommandCount>box->MAX_CLIENT_CMDS)return false;
        auto current=box->GetCommandHandler(name);
        if(current)return current==handler;
        if(box->m_nCommandCount>=box->MAX_CLIENT_CMDS-1)return false;
        box->AddCommand(name,handler);
        return box->GetCommandHandler(name)==handler;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
 }
 static bool address(char* dest,int* port){
    __try{
        auto g=net();if(!g)return false;
        size_t n=strnlen(g->m_szHostAddress,256); if(!n||n>255)return false;
        for(size_t i=0;i<n;i++)if((unsigned char)g->m_szHostAddress[i]<=32)return false;
        memcpy(dest,g->m_szHostAddress,n+1);*port=g->m_nPort;return *port>0&&*port<=65535;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
 }
 static bool make(Raw& out,void* ped,const char* s,int id,bool local){
    if(!s||!ped)return false;
    auto n=strnlen(s,25);if(!n||n>24)return false;
    for(size_t i=0;i<n;i++)if((unsigned char)s[i]<32)return false;
    memcpy(out.name,s,n+1);out.ped=ped;out.skin=field<uint16_t>(ped,0x22);out.id=id;out.local=local;
    return true;
 }
 static auto local(){return reinterpret_cast<::CPed*(__cdecl*)(int)>(0x56E210)(-1);}
 template<class Pool> static int ownId(Pool* p){
    if constexpr(requires {p->m_nLocalPlayerId;})return p->m_nLocalPlayerId;
    else return p->m_localInfo.m_nId;
 }
 static bool person(void* ped,Raw* out){
    __try{
        auto g=net();if(!g||!ped)return false;
        auto p=g->GetPlayerPool();if(!p)return false;
        if(local()==ped)return make(*out,ped,p->GetLocalPlayerName(),ownId(p),true);
        auto id=p->Find(static_cast<::CPed*>(ped));
        if(id>=1004||!p->IsConnected(id)||!p->GetPlayer(id))return false;
        return make(*out,ped,p->GetName(id),id,false);
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
 }
 static int players(Raw* result){
    int count=0;
    __try{
        auto g=net();if(!g)return 0;
        auto p=g->GetPlayerPool();if(!p)return 0;
        if(make(result[count],local(),p->GetLocalPlayerName(),ownId(p),true))++count;
        const int high=(std::min)(1003,p->m_nLargestId);
        for(int i=0;i<=high;i++)if(p->IsConnected(i)){
            auto r=p->GetPlayer(i);
            if(r && r->m_pPed && make(result[count],r->m_pPed->m_pGamePed,p->GetName(i),i,false))++count;
        }
    }__except(EXCEPTION_EXECUTE_HANDLER){}
    return count;
 }
 static void attachments(int id,void* expected,bool isLocal,Attachments* out){
    __try{
        auto g=net();if(!g||!expected||id<0||id>=1004)return;
        auto p=g->GetPlayerPool();if(!p)return;
        auto read=[&](auto* player){
            if(!player||!player->m_pPed||player->m_pPed->m_pGamePed!=expected)return;
            const auto& entries=player->m_pPed->m_accessories;
            for(size_t i=0;i<out->size();++i){
                if(!entries.m_bNotEmpty[i]||!entries.m_pObject[i])continue;
                auto entity=entries.m_pObject[i]->m_pGameEntity;
                if(entity&&field<uint16_t>(entity,0x22)==entries.m_info[i].m_nModel)(*out)[i]=entity;
            }
        };
        if(isLocal){if(id==ownId(p))read(p->GetLocalPlayer());}
        else if(p->IsConnected(id))read(p->GetPlayer(id));
    }__except(EXCEPTION_EXECUTE_HANDLER){*out={};}
 }
 static bool vehicle(void* veh,Car* out){
    __try{
        auto g=net();if(!g||!veh)return false;
        auto p=g->GetVehiclePool();if(!p)return false;
        auto id=p->Find(static_cast<::CVehicle*>(veh));if(id>=2000)return false;
        auto v=p->Get(id);if(!v || v->m_pGameVehicle!=veh)return false;
        out->token=(uintptr_t)v;out->id=id;
        auto n=strnlen(v->m_szLicensePlateText,32);memcpy(out->plate,v->m_szLicensePlateText,n);out->plate[n]=0;
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
 }
 static void hideChat(bool hide){
    static void* savedBox=nullptr;
    static int mode=0;
    __try{
        auto box=Chat();
        if(savedBox!=box)savedBox=nullptr;
        if(!box)return;
        if(hide&&!savedBox){mode=box->m_nMode;savedBox=box;box->m_nMode=0;box->m_bRedraw=TRUE;}
        if(!hide&&savedBox){if(!box->m_nMode)box->m_nMode=mode;box->m_bRedraw=TRUE;savedBox=nullptr;}
    }__except(EXCEPTION_EXECUTE_HANDLER){savedBox=nullptr;}
 }
 static Interface* get(const char* version){
    static Interface b{version,connected,busy,cursor,chat,bind,address,person,players,vehicle,hideChat,attachments,playing};
    return &b;
 }
};
Interface* api(){
    static HMODULE prev=nullptr;
    static Interface* active=nullptr;
    auto h=GetModuleHandleW(L"samp.dll");if(!h)return nullptr;
    if(prev)return h==prev?active:nullptr;
    auto dh=(IMAGE_DOS_HEADER*)h;if(dh->e_magic!=IMAGE_DOS_SIGNATURE||dh->e_lfanew>0x1000||dh->e_lfanew<64)return nullptr;
    auto pe=(IMAGE_NT_HEADERS32*)((uintptr_t)h+dh->e_lfanew);
    if(pe->Signature!=IMAGE_NT_SIGNATURE||pe->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386)return nullptr;
    prev=h;
    #define CLIENT(ver,label) Bridge<ver::RefNetGame,ver::RefGame,ver::RefInputBox,ver::RefChat,ver::RefDialog>::get(label)
    switch(pe->OptionalHeader.AddressOfEntryPoint){
    case 0xFDB60:if(pe->OptionalHeader.SizeOfImage==0x2BE000 && pe->FileHeader.TimeDateStamp==0x5A6A3130)active=CLIENT(v03dl,"0.3.DL-1");break;
    case 0x31DF13:active=CLIENT(v037r1,"0.3.7-R1");break;
    case 0xCC4D0:active=CLIENT(v037r3,"0.3.7-R3-1");break;
    case 0xCBC90:active=CLIENT(v037r5,"0.3.7-R5-1");break;
    }
    #undef CLIENT
    return active;
}
Person convert(const Raw& r){return {r.ped,r.name,r.skin,r.id,r.local};}
}
const char* version(){auto x=api();return x?x->label:"";}
bool connected(){auto x=api();return x&&x->connected();}
bool playing(){auto x=api();return x&&x->playing();}
bool inputOpen(){auto x=api();return !x||x->busy();}
void cursor(bool b){if(auto x=api())x->cursor(b);}
void hideChat(bool b){if(auto x=api())x->hideChat(b);}
void chat(const std::string& msg,bool welcome){if(auto x=api())x->chat(syncmp::chatLine(msg,welcome).c_str());}
bool command(const char* name,Cmd cb){auto x=api();return x&&x->bind(name,cb);}
std::string server(){char s[257]{};int port=0;auto x=api();return x&&x->address(s,&port)?std::string(s)+":"+std::to_string(port):"";}
Person person(void* ped){Raw r{};auto x=api();return x&&x->person(ped,&r)?convert(r):Person{};}
Attachments attachments(int id,void* ped,bool local){
    Attachments out{};
    if(auto x=api())x->attachments(id,ped,local,&out);
    return out;
}
std::vector<Person> players(){
    std::vector<Person> result;if(auto x=api()){
        std::vector<Raw> raw(1005);int n=x->players(raw.data());result.reserve(n);
        for(int i=0;i<n;++i)result.push_back(convert(raw[i]));
    }return result;
}
Vehicle vehicle(void* car){Car r{};auto x=api();return x&&x->vehicle(car,&r)?Vehicle{r.plate,r.token,r.id}:Vehicle{};}
static bool nativeInfo(int id,Model& r){
    __try{
        int limit=*reinterpret_cast<const int*>(0x40CD58);
        if(id<0||id>=limit||id>=65536)return false;
        auto slot=(*reinterpret_cast<void***>(0x40CD67))[id];
        if(!slot)return false;
        r.refs=field<unsigned short>(slot,8);
        r.txd=field<short>(slot,10);
        r.loaded=field<void*>(slot,28)!=nullptr;
        auto vtable=field<void**>(slot,0);
        r.kind=reinterpret_cast<signed char(__thiscall*)(void*)>(vtable[4])(slot);
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
static int serverModels(Model* items,int max){
    int count=0;
    __try{
        auto pool=sampapi::v03dl::RefCustomModels();
        if(!pool||!pool->m_pModelsPool)return 0;
        const int n=pool->GetCount();if(n<1||n>20000)return 0;
        for(int i=0;i<n&&count<max;i++){
            auto p=pool->GetModelInfo(i);if(!p)continue;
            auto& r=items[count++];
            r.id=p->nCustomModelId;r.base=p->nStandartModelId;
            r.dffCrc=p->m_nDffModelIndex;r.txdCrc=p->m_nTxdModelIndex;
        }
    }__except(EXCEPTION_EXECUTE_HANDLER){return 0;}
    return count;
}
std::vector<Model> models(){
    if(std::strcmp(version(),"0.3.DL-1")||!connected())return {};
    std::vector<Model> out(20000);
    int n=serverModels(out.data(),(int)out.size());
    out.resize(n);return out;
}
bool details(Model& model){return nativeInfo(model.id,model);}
bool preload(int id){
    Model row{};
    if(!nativeInfo(id,row)||row.loaded||row.kind!=7||id<0||id>=20000)return false;
    if(*reinterpret_cast<DWORD*>(0x8E4CB8)>4 ||
       *reinterpret_cast<DWORD*>(0x8E4CB4)>.80*(*reinterpret_cast<DWORD*>(0x8A5A80)))return false;
    reinterpret_cast<void(__cdecl*)(int,int)>(0x4087E0)(id,0);
    return true;
}
}
