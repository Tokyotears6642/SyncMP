#include <windows.h>
#include <Events.h>
#include "runtime.hpp"
#include "startup.hpp"
extern "C" IMAGE_DOS_HEADER __ImageBase;
unsigned int plugin::GetGameVersion(){
    auto h=GetModuleHandleW(nullptr);
    if((uintptr_t)h!=0x400000)return GAME_UNKNOWN;
    auto pe=(IMAGE_NT_HEADERS32*)((uintptr_t)h+((IMAGE_DOS_HEADER*)h)->e_lfanew);
    if(pe->OptionalHeader.SizeOfImage<0x880000)return GAME_UNKNOWN;
    auto sig=*reinterpret_cast<const uint32_t*>(0x401000);
    return sig==0x16197be9?GAME_10US_HOODLUM:sig==0x53EC8B55?GAME_10US_COMPACT:GAME_UNKNOWN;
}
namespace {
using namespace syncmp;
Runtime* app=nullptr;
bool stopped=false;
void menu(const char*){if(app){startupNote("Solicitud de menu");ui::toggle();}}
void reload(const char*){if(app){app->actions.emplace_back("reloadChat",ui::Item{});startupNote("Recarga solicitada");}}
void disable(const char*){state.enabled=!state.enabled;client::chat(state.enabled?"Activo":"Desactivado");}
void info(const char*){
    if(!app)return;
    client::chat(std::string(client::version())+" | "+app->local+" | ID "+std::to_string(app->aliasSkin)+" | "+
        std::to_string(state.loaded)+" modelos | "+std::to_string(state.usedMB)+" MiB");
    client::chat(state.message);
}
void outfit(const char* value){
    if(!app)return;
    std::string n=fold(trimText(value));
    if(n.empty()||n=="off"||n=="auto"){
        app->execute("reset",{});client::chat("Outfit por ID del servidor");return;
    }
    auto k=app->library.find("skins",app->local,n);
    if(k.empty())k=app->library.find("skins",n,"default");
    if(k.empty()){client::chat("Outfit ausente. Revisa la biblioteca.");return;}
    app->choose(app->library.all.at(k));client::chat(state.message);
}
void other(const char* value){
    if(!app||!value)return;
    std::istringstream line(value);std::string who,name;line>>who;std::getline(line,name);name=trimText(name.c_str());
    if(who.empty()||name.empty()){client::chat("/syncmodel ID_o_nick modelo/off");return;}
    for(auto& [ptr,p]:app->live)if(fold(who)==fold(p.nick)||(p.id>=0&&who==std::to_string(p.id))){
        if(fold(name)=="off"){app->overrides.erase(fold(p.nick));client::chat("Modelo restaurado");return;}
        auto k=app->library.find("skins",name,"default");
        if(k.empty())k=app->library.find("skins",p.nick,name);
        if(!k.empty()){app->overrides[fold(p.nick)]=k;client::chat("Cambio visual local aplicado");return;}
    }
    client::chat("Jugador o modelo no disponible");
}
void skinId(const char* value){
    if(!app)return;std::string who=trimText(value);
    for(auto& [ptr,p]:app->live)if((who.empty()&&p.local)||fold(who)==fold(p.nick)||who==std::to_string(p.id)){
        client::chat(p.nick+" | ID de skin "+std::to_string(p.skin));return;
    }
    for(auto& [id,p]:app->seen)if(fold(who)==fold(p.nick)||who==std::to_string(id)){
        client::chat(p.nick+" | Ultima skin vista "+std::to_string(p.skin));return;
    }
    client::chat("Jugador fuera de alcance o sin historial de esta sesion");
}
void modelInfo(const char* value){
    unsigned id=0;
    if(!parseNumber(trimText(value),id)){client::chat("/modelinfo ID o 0xCRC");return;}
    client::Model m{};m.id=(int)id;
    for(auto& candidate:client::models())if(unsigned(candidate.id)==id||candidate.dffCrc==id||candidate.txdCrc==id){
        m=candidate;char text[124]{};
        sprintf_s(text,"DL %d | base %d | DFF 0x%08X | TXD 0x%08X",m.id,m.base,m.dffCrc,m.txdCrc);
        client::chat(text);break;
    }
    if(client::details(m)){
        const char* types[]={"otro","atomic","otro","timed","arma","clump","vehiculo","ped","LOD"};
        auto type=m.kind<0||m.kind>8?"otro":types[m.kind];
        client::chat("ID "+std::to_string(m.id)+" | "+type+(m.loaded?" cargado":" en disco")+" | TXD "+std::to_string(m.txd)+" | refs "+std::to_string(m.refs));
    }else if(m.base<0)client::chat("Modelo desconocido");
}
void flip(const char* section,const char* key,bool defaultState=true){
    if(!app)return;auto& c=app->settings;
    bool next=!c.flag(section,key,defaultState);
    if(!c.set(section,key,next?"true":"false")){client::chat("Error al guardar SyncMP.ini");return;}
    app->actions.emplace_back("reload",ui::Item{});
    client::chat(std::string(key)+(next?" activado":" desactivado"));
}
void screenshots(const char* value){
    auto key=fold(trimText(value));
    if(key=="hq")flip("BetterScreenshots","HighQualityScreenshots",false);
    else if(key=="dual")flip("BetterScreenshots","DualScreenshots",false);
    else if(key.empty())flip("BetterScreenshots","Enabled");
    else client::chat("/screens [hq o dual]");
}
void optimization(const char* value){
    unsigned level;
    if(!app||!parseNumber(trimText(value),level)||level>3){
        client::chat("/optim 0 a 3 | 0 desactivado, 1 basico, 2 moderado, 3 intensivo");return;
    }
    if(app->settings.set("Enhancements","GameOptimizationAggressiveness",std::to_string(level))&&
       app->settings.set("Enhancements","GameOptimizations",level?"true":"false")){
        app->actions.emplace_back("reload",ui::Item{});
        client::chat("Nivel de optimizacion de modelos "+std::to_string(level));
    }else client::chat("Error al guardar SyncMP.ini");
}
void face(const char* value){
    auto name=trimText(value);
    if(name.empty()){client::chat("/fontface [fuente de Windows] | Cambia la fuente de SA-MP.");return;}
    client::chat(chatui::font(name.c_str(),client::version())?"Fuente aplicada":"No se pudo aplicar la fuente");
}
void quitClean(const char*){
    if(!app||!app->options.fast){client::chat("Salida rapida desactivada");return;}
    // Request the normal RenderWare quit path, including shutdown handlers.
    *reinterpret_cast<BOOL*>(0xC17050)=TRUE;
}
void carPreview(const char* value){
    if(!app)return;
    std::string name=value?fold(value):"";
    for(auto& [k,a]:app->library.all)if(a.cat=="vehicles"&&(name.empty()||fold(a.name).find(name)!=std::string::npos)){
        state.selection=k;ui::focusVehicles();return;
    }
    client::chat("No hay un vehiculo con ese nombre");
}
void commands(){
    copyanim::commands();
    const bool menuReady=client::command("syncmp",menu);
    client::command("syncoutfit",outfit);client::command("syncmodel",other);
    client::command("syncdebug",info);client::command("syncoff",disable);client::command("syncreload",reload);
    client::command("syncskin",skinId);client::command("carpreview",carPreview);
    for(auto n:{"reloadcars","reloadskins","reloadweapons"})client::command(n,reload);
    client::command("codsmp",menu);
    client::command("pedmodels",[](const char*){ui::focusCharacters();});
    client::command("cmodels",[](const char*){ui::focusLibrary();});
    const bool modelsReady=client::command("reloadmodels",reload);
    client::command("model",outfit);client::command("fmodel",other);
    client::command("skinid",skinId);client::command("modelinfo",modelInfo);client::command("screens",screenshots);
    client::command("phoneanim",roleplay::phone);client::command("tackletime",roleplay::timer);
    client::command("optim",optimization);client::command("fontface",face);
    client::command("debuglog",[](const char*){flip("Internal","DebugLog",false);});
    client::command("diagrestore",[](const char*){flip("General","DialogRestore");});
    client::command("cachereloading",[](const char*){flip("Enhancements","CacheMonitoring");});
    client::command("ivffix",[](const char*){flip("Fixes","IVFCarColorFix");});
    client::command("minizoom",[](const char*){flip("General","MinimapZoom");});
    client::command("fastquit",[](const char*){flip("Enhancements","FastQuitting");});
    client::command("synchudscale",[](const char*){if(gameplay::hudScaleAvailable())flip("Fixes","HudscaleFix");else client::chat("Escala HUD no disponible en esta version de SA-MP");});
    client::command("hudscalefix",[](const char*){if(gameplay::hudScaleAvailable())flip("Fixes","HudscaleFix");else client::chat("Escala HUD no disponible en esta version de SA-MP");});
    client::command("syncshot",[](const char*){if(!capture::request())client::chat("Captura no disponible");});
    const bool reloadReady=client::command(app->options.reload.c_str(),reload);
    static int last=-1;
    const int ready=(menuReady?1:0)|(modelsReady?2:0)|(reloadReady?4:0);
    if(last!=ready){
        last=ready;
        startupNote(menuReady?"OK /syncmp":"No disponible /syncmp");
        startupNote(modelsReady?"OK /reloadmodels":"No disponible /reloadmodels");
        startupNote(reloadReady?"OK alias de recarga":"No disponible alias de recarga");
    }
    client::command(app->options.quit.c_str(),quitClean);
    client::command("codsoff",disable);client::command("codsdebug",info);client::command("cods",menu);
}
void tick(){
    if(stopped)return;
    static bool active=false, waiting=false;
    static ULONGLONG retry=0;
    if(!active){active=true;startupNote("Ciclo del juego activo");}
    if(!GetModuleHandleW(L"samp.dll"))return;
    try{
        if(!app){
            if(!*client::version()){
                if(!waiting){startupNote("SA-MP no reconocido");waiting=true;}
                return;
            }
            if(retry && GetTickCount64()<retry)return;
            startupNote(client::version());
            wchar_t exe[32768]{};GetModuleFileNameW(nullptr,exe,32768);
            auto game=fs::path(exe).parent_path();
            ensureDefaults(reinterpret_cast<HMODULE>(&__ImageBase),game/"SyncMP.ini");
            app=new Runtime(game);
            startupNote("Runtime activo");
        }
        app->tick();
        if(app->enabled&&app->now>=app->commands){commands();client::inputOpen();app->commands=app->now+10000;}
    }catch(const std::exception& e){
        if(app){app->log(e.what());app->scan=GetTickCount64()+5000;}
        else{if(!retry)startupNote("Error al inicializar la configuracion");retry=GetTickCount64()+5000;}
    }
}
void beforeObject(CObject* object){
    if(app)app->object(object);
    syncmp::compat::beforeObject(object);
}
void afterObject(CObject* object){
    syncmp::compat::afterObject(object);
    if(app)actors::afterObject();
}
void beforePed(CPed* p){if(app)app->ped(p);}
void afterPed(CPed* p){if(app)actors::after(p);}
void beforeCar(CVehicle* car){if(app)app->car(car);}
void afterCar(CVehicle*){if(app)app->endCar();}
void destroyed(CVehicle* car){if(app)app->parking.clear(car);}
// Ambos eventos se ejecutan en el hilo del juego. Algunos clientes siguen
// dibujando la interfaz pero no entregan gameProcessEvent al complemento.
ULONGLONG lastProcess=0;
void onGameProcess(){
    lastProcess=GetTickCount64();
    tick();
}
// Optional, one-shot visual check from a development launcher. The key must
// already exist in the library. Never change the player's active model.
void checkPreview(){
    static std::string key=[]{
        char buf[256]{};
        auto n=GetEnvironmentVariableA("SYNCMP_PREVIEW",buf,sizeof buf);
        return n&&n<sizeof buf?std::string(buf):std::string{};
    }();
    static bool requested=false;
    if(key.empty()||!app->canDraw()||state.hidden||app->now<state.welcomeUntil)return;
    if(!requested){
        if(!app->library.all.contains(key)||client::inputOpen())return;
        if(ui::open()){key.clear();return;}
        state.selection=key;ui::focusLibrary();requested=true;
    }else if(state.selection!=key)key.clear();
    else if(app->screen.key==key&&state.preview){
        auto& screen=app->screen;
        auto textured=std::count_if(screen.faces.begin(),screen.faces.end(),[](const auto& f){return f.tx&&f.tx->w;});
        char line[120];
        sprintf_s(line,"Vista 3D en GPU: %u texturas TXD, %u/%u triangulos texturados",
                  unsigned(screen.source.maps.size()),unsigned(textured),unsigned(screen.faces.size()));
        startupNote(line);key.clear();
    }
}
void drawUI(){
    if(stopped)return;
    const auto now=GetTickCount64();
    static const auto firstDraw=now;
    if(now-(lastProcess?lastProcess:firstDraw)>=500){
        static bool noted=false;
        if(!noted){startupNote("Ciclo alternativo de dibujo activo");noted=true;}
        tick();
    }
    if(app)try{app->preview();checkPreview();}catch(const std::exception&){app->screen.clear();}
}
void lost(){if(app)app->screen.clear();}
void shutdown(){stopped=true;delete app;app=nullptr;}
using namespace plugin;
using RadarPass=CdeclEvent<AddressList<0x586D4E,H_JUMP>,PRIORITY_BEFORE,ArgPickNone,void()>;
RadarPass radarPass;
void adjustRadar(){
    if(!app||!app->canDraw()||!app->options.zoom)return;
    auto car=reinterpret_cast<void*(__cdecl*)(int,bool)>(0x56E0D0)(-1,false);
    if(!car)return;
    auto id=*reinterpret_cast<unsigned short*>(static_cast<char*>(car)+0x22);
    auto it=app->library.kinds.find(id);
    if(it==app->library.kinds.end()||it->second=="heli"||it->second=="plane")return;
    auto& range=*reinterpret_cast<float*>(0xBA8314);
    if(range>=100.f&&range<=400.f)range=std::max(100.f,range*.82f);
}
void beforeHud(){gameplay::beforeHud(app&&app->enabled);}
void afterHud(){gameplay::afterHud();}
using WeaponPass=CdeclEvent<AddressList<0x53EAC4,H_CALL,0x705322,H_CALL,0x7271E3,H_CALL>,PRIORITY_BEFORE,ArgPickNone,void()>;
WeaponPass weaponPass;
bool validCode(){
    for(uintptr_t i:{0x53E981,0x53D910,0x6C4523,0x5E77FC,0x5E780A,0x53EAC4,0x705322,0x7271E3,0x53E293,0x6E2D35})
        if(*(const uint8_t*)i!=0xE8)return false;
    return *(const uint8_t*)0x6D0E89==0xE9;
}
struct Plugin{
    Plugin(){
        startupNote("Inicio SyncMP",true);
        if(!GetGameVersion()||!validCode()){startupNote("Version de GTA o eventos incompatibles");return;}
        Events::gameProcessEvent.after+=onGameProcess;
        if(*(const unsigned char*)0x53E4FF==0xE8){
            Events::drawHudEvent.before+=beforeHud;
            Events::drawHudEvent.after+=afterHud;
        }
        if(*(const unsigned char*)0x586D4E==0xE9&&
           (uintptr_t)(0x586D53+*reinterpret_cast<const int*>(0x586D4F))==0x586880)radarPass.before+=adjustRadar;
        Events::vehicleRenderEvent.before+=beforeCar;
        Events::vehicleRenderEvent.after+=afterCar;
        Events::vehicleDtorEvent.before+=destroyed;
        if(*(const unsigned char*)0x59F1ED==0xE9&&
           (uintptr_t)(0x59F1F2+*reinterpret_cast<const int*>(0x59F1EE))==0x534310){
            Events::objectRenderEvent.before+=beforeObject;
            Events::objectRenderEvent.after+=afterObject;
        }
        Events::pedRenderEvent.before+=beforePed;
        Events::pedRenderEvent.after+=afterPed;
        weaponPass.before+=actors::beforeWeapons;
        weaponPass.after+=actors::afterWeapons;
        Events::drawingEvent.before+=drawUI;
        Events::d3dLostEvent.before+=lost;
        Events::shutdownRwEvent.before+=shutdown;
        ui::install();
        startupNote("Eventos registrados");
    }
} syncmpPlugin;
}


