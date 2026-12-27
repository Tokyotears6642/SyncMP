#include <windows.h>
#include <array>
#include <charconv>
#include <cstring>
#include <string_view>
#include "roleplay.hpp"
#include "client.hpp"
#include <algorithm>
#include <rwcore.h>
#include <rpworld.h>
#include "sampapi/0.3.DL-1/CInput.h"
#include "sampapi/0.3.7-R1/CInput.h"
#include "sampapi/0.3.7-R3-1/CInput.h"
#include "sampapi/0.3.7-R5-1/CInput.h"

namespace syncmp::roleplay {
namespace {
using namespace sampapi;
constexpr int phoneTalk = 147; // default group, ANIM_DEFAULT_PHONE_TALK
// Subset of Plugin-SDK CAnimBlendAssociation, verified at native UpdateBlend.
struct Animation {
    unsigned char header[0x14];
    void* hierarchy;
    float blendAmount, blendDelta;
    unsigned char time[0x0c];
    short animId;
    unsigned short flags;
};
static_assert(offsetof(Animation, blendAmount)==0x18 && offsetof(Animation, flags)==0x2e);
constexpr unsigned looped=2, partial=0x10, movement=0x20, translateX=0x40, translateY=0x80;
struct Phone {
    void* ped = nullptr;
    void* vehicle = nullptr;
    RpClump* clump = nullptr;
    Animation* association = nullptr;
    void* hierarchy = nullptr;
} active;
bool enablePhone = false;
unsigned duration = 0;
uint64_t deadline = 0;

// Native recall buffer, newest first. Keep only the predicate for /tackle;
// no chat text, command arguments or other commands are retained.
struct Recall {
    void* owner = nullptr;
    int count = 0;
    std::array<bool,10> tackle{};
};
Recall previous;

bool isTackle(const char* s) {
    constexpr char command[] = "/tackle";
    for (unsigned i=0; i<sizeof(command)-1; ++i) {
        char c=s[i];
        if (c>='A' && c<='Z') c=static_cast<char>(c-'A'+'a');
        if (c!=command[i]) return false;
    }
    return s[7]=='\0' || s[7]==' ' || s[7]=='\t';
}
template<auto Ref> bool readRecall(Recall* out) {
    __try {
        auto input=Ref();
        if (!input || input->m_nTotalRecall<0 || input->m_nTotalRecall>10) return false;
        out->owner=input;
        out->count=input->m_nTotalRecall;
        for (int i=0;i<out->count;++i) out->tackle[i]=isTackle(input->m_szRecallBufffer[i]);
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
int addedCount(const Recall& old,const Recall& now) {
    int overlap=(std::min)(old.count,now.count);
    for (;overlap>0;--overlap) {
        bool match=true;
        for (int i=0;i<overlap;++i)
            if (old.tackle[i]!=now.tackle[now.count-overlap+i]) { match=false; break; }
        if (match) break;
    }
    return now.count-overlap;
}
bool validGame() {
    __try {
        if (reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))!=0x400000) return false;
        auto signature=*reinterpret_cast<const uint32_t*>(0x401000);
        return (signature==0x16197be9 || signature==0x53ec8b55) &&
            // The SDK's AddAnimation and UpdateBlend routines in GTA SA 1.0 US.
            *reinterpret_cast<const uint32_t*>(0x4D3AA0)==0x0C24448B &&
            *reinterpret_cast<const uint32_t*>(0x4D1490)==0x042444D9;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
template<class T> T& field(void* ped,unsigned offset) {
    return *reinterpret_cast<T*>(static_cast<unsigned char*>(ped)+offset);
}
void* local() { return reinterpret_cast<void*(__cdecl*)(int)>(0x56E210)(-1); }
RpClump* pedClump(void* ped) { return field<RpClump*>(ped,0x18); }
void* pedVehicle(void* ped) { return field<void*>(ped,0x58c); }
Animation* find(RpClump* clump) {
    return reinterpret_cast<Animation*(__cdecl*)(RpClump*,unsigned)>(0x4D68B0)(clump,phoneTalk);
}
bool seated(void* ped) {
    // GTA SA CPed offsets/flags from Plugin-SDK, 1.0 US.
    return ped && (field<unsigned char>(ped,0x46d)&1) && pedVehicle(ped) && pedClump(ped) &&
        pedClump(ped)->object.type==rpCLUMP && field<float>(ped,0x540)>0.f &&
        !(field<unsigned char>(ped,0x46c)&0x10) && !(field<unsigned char>(ped,0x46e)&1) &&
        !(field<unsigned char>(ped,0x478)&2);
}
void retirePhone() {
    __try {
        // Resolve the live local ped and association again. Never retain an
        // access to a destroyed clump when respawning or changing models.
        if (active.association && validGame()) {
            auto ped=local();
            if (ped==active.ped && pedClump(ped)==active.clump) {
                auto assoc=find(active.clump);
                if (assoc==active.association && assoc->hierarchy==active.hierarchy) {
                    assoc->blendAmount=0.f;
                    assoc->blendDelta=-8.f;
                    // UpdateBlend deletes this owned association at zero blend
                    // when bit 0x4 is set, as checked on the 1.0 US routine.
                    assoc->flags|=0x4;
                }
            }
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
    active={};
}
bool startPhone() {
    __try {
        if (!validGame()) return false;
        auto ped=local();
        if (!seated(ped)) return false;
        auto clump=pedClump(ped);
        if (find(clump)) return false;
        // Avoid disturbing a server animation, weapon or other partial task.
        if (reinterpret_cast<Animation*(__cdecl*)(RpClump*,unsigned)>(0x4D6A70)(clump,partial)) return false;
        auto spec=reinterpret_cast<void*(__cdecl*)(int,int)>(0x4D3A60)(0,phoneTalk);
        if (!spec || !field<void*>(spec,0x10)) return false;
        const auto flags=field<unsigned short>(spec,0x0a);
        if (!(flags&partial) || (flags&(movement|translateX|translateY))) return false;
        // AddAnimation attaches only a visual association. The vehicle's task
        // tree and player controls are untouched (there is no RPC/command).
        auto assoc=reinterpret_cast<Animation*(__cdecl*)(RpClump*,int,int)>(0x4D3AA0)(clump,0,phoneTalk);
        if (!assoc) return false;
        active={ped,pedVehicle(ped),clump,assoc,assoc->hierarchy};
        assoc->flags|=looped;
        assoc->blendAmount=0.f;
        assoc->blendDelta=6.f;
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool phoneAlive() {
    __try {
        if (!active.association || !validGame()) return false;
        auto ped=local();
        return seated(ped) && ped==active.ped && pedVehicle(ped)==active.vehicle &&
            pedClump(ped)==active.clump && find(active.clump)==active.association &&
            active.association->hierarchy==active.hierarchy;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool parseSeconds(const char* args,unsigned* seconds) {
    if (!args) return false;
    std::string_view value=args;
    auto start=value.find_first_not_of(" \t");
    if (start==value.npos) return false;
    value=value.substr(start,value.find_last_not_of(" \t")-start+1);
    auto result=std::from_chars(value.data(),value.data()+value.size(),*seconds);
    return result.ec==std::errc{} && result.ptr==value.data()+value.size() && *seconds<=3600;
}
}

void configure(const std::filesystem::path& ini) {
    auto file=std::filesystem::absolute(ini);
    wchar_t value[16]{};
    GetPrivateProfileStringW(L"LSRP",L"CarPhoneAnimFix",L"false",value,16,file.c_str());
    enablePhone=_wcsicmp(value,L"true")==0 || wcscmp(value,L"1")==0;
    if (!enablePhone) retirePhone();
    const unsigned ms=GetPrivateProfileIntW(L"LSRP",L"DisableTackleTimer",0,file.c_str());
    duration=ms<=3600000 ? ms : 0;
    deadline=0;
}

void tick(const char* version) {
    if (active.association && !phoneAlive()) retirePhone();
    if (!duration || !version) return;
    Recall current;
    bool ok=false;
    if (strcmp(version,"0.3.DL-1")==0) ok=readRecall<v03dl::RefInputBox>(&current);
    else if (strcmp(version,"0.3.7-R1")==0) ok=readRecall<v037r1::RefInputBox>(&current);
    else if (strcmp(version,"0.3.7-R3-1")==0) ok=readRecall<v037r3::RefInputBox>(&current);
    else if (strcmp(version,"0.3.7-R5-1")==0) ok=readRecall<v037r5::RefInputBox>(&current);
    const uint64_t now=GetTickCount64();
    if (ok) {
        const int added=previous.owner==current.owner ? addedCount(previous,current) : 0;
        for (int i=0;i<added;++i) {
            if (!current.tackle[i]) continue;
            deadline=now+duration;
            client::chat("Temporizador local tackle: "+std::to_string((duration+999)/1000)+" s");
            break;
        }
        previous=current;
    }
    if (deadline && now>=deadline) {
        deadline=0;
        client::chat("Temporizador local tackle finalizado.");
    }
}
void shutdown() {
    retirePhone();
    previous={};
    deadline=0;
}
void phone(const char* args) {
    const bool off=args && _stricmp(args,"off")==0;
    const bool on=args && _stricmp(args,"on")==0;
    if (args && *args && !off && !on) { client::chat("/phoneanim [on/off]"); return; }
    if (off || (!on && active.association)) { retirePhone(); client::chat("Animacion local de telefono desactivada."); return; }
    if (active.association) return;
    if (!enablePhone) { client::chat("CarPhoneAnimFix esta desactivado."); return; }
    client::chat(startPhone()?"Animacion local de telefono activada.":"Animacion no disponible. Debes estar sentado, sin otra animacion activa.");
}
void timer(const char* args) {
    unsigned seconds=0;
    if (!parseSeconds(args,&seconds)) { client::chat("/tackletime segundos (0-3600, 0 desactiva)"); return; }
    duration=seconds*1000;
    deadline=0;
    previous={};
    client::chat(seconds?"Temporizador local tackle: "+std::to_string(seconds)+" s":"Temporizador local tackle desactivado.");
}
}
