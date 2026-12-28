#pragma once
#include <windows.h>
#include <shellapi.h>
#include <future>
#include <chrono>
#include <deque>
#include <functional>
#include "client.hpp"
#include "library.hpp"
#include "showroom.hpp"
#include "vehicle_draw.hpp"
#include "chatlog.hpp"
#include "chatui.hpp"
#include "settings.hpp"
#include "gameplay.hpp"
#include "compat.hpp"
#include "roleplay.hpp"
#include "packs.hpp"
#include "package_selection.hpp"
#include "updates.hpp"
#include "copyanim.hpp"
namespace syncmp {
using ui::state;
inline void writeAtomic(fs::path p,const std::string& data){
    auto tmp=p;tmp+=L".new";
    {std::ofstream f(tmp,std::ios::binary|std::ios::trunc);f<<data;f.close();if(!f)return;}
    MoveFileExW(tmp.c_str(),p.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
}
struct Data {Asset a;Bytes model,tex;};
struct Loaded {
    uint64_t last=0,cost=0;
    std::unique_ptr<Visual> car;
};
struct Runtime {
    fs::path game,root,ini;
    Controls settings;
    Features options;
    std::set<std::string> muted;
    std::map<int,client::Person> seen;
    std::deque<int> preloadQueue;
    uint64_t chatPoll=0,preloadTime=0;
    std::string chatNote;
    std::map<int,RwTexture*> plateCache;
    std::vector<std::pair<RpMaterial*,RwTexture*>> plateRestore;
    std::string server,local,chosen;
    std::map<std::string,std::string> overrides;
    int aliasSkin=-1;
    uint64_t now=0,poll=0,scan=0,commands=0,uiTime=0,used=0;
    bool compat=true,enabled=false,resetScan=false;
    bool reloadNotice=false;
    uint64_t welcomeCheck=0;
    bool updateNotice=false;
    std::optional<updates::Status> releaseStatus;
    std::future<updates::Status> checking;
    int interval=4;
    Library library;
    Persistence parking;
    std::future<Library> scanning;
    std::string scope;
    std::future<std::string> packEdit;
    std::future<fs::path> packExport;
    std::future<Data> incoming;
    std::string inProgress;
    std::set<std::string> bad;
    std::map<std::string,Loaded> loaded;
    std::map<std::string,uint64_t> needs;
    std::unordered_map<void*,client::Person> live;
    std::unordered_map<void*,void*> ownedObjects;
    std::deque<std::pair<std::string,ui::Item>> actions;
    showroom::Screen screen;
    VehicleDraw draw;
    VehiclePass vehiclePass;
    Visual* carDraw=nullptr;
    unsigned carDepth=0;
    std::set<std::string> warnings;
    void log(std::string msg){
        SYSTEMTIME t{};GetLocalTime(&t);char stamp[24];
        sprintf_s(stamp,"[%02d:%02d:%02d] ",int(t.wHour),int(t.wMinute),int(t.wSecond));
        std::ofstream(root/"SyncMP.log",std::ios::app)<<stamp<<msg<<'\n';
        if(options.debug)std::ofstream(root/"debug.log",std::ios::app)<<stamp<<server<<' '<<msg<<" | "<<used<<" bytes\n";
        state.message=msg;state.log.push_back(stamp+msg);
        if(state.log.size()>100)state.log.erase(state.log.begin());
    }
    void config(bool save){
        auto opt=[&](const wchar_t* name,auto& val,int lo=0,int hi=1){
            if(save)WritePrivateProfileStringW(L"SyncMP",name,std::to_wstring(int(val)).c_str(),ini.c_str());
            else val=std::clamp((int)GetPrivateProfileIntW(L"SyncMP",name,int(val),ini.c_str()),lo,hi);
        };
        opt(L"Enabled",state.enabled);opt(L"Players",state.skins);opt(L"Vehicles",state.cars);
        opt(L"Weapons",state.weapons);opt(L"Accessories",state.accessories);opt(L"AutoReload",state.autoreload);
        opt(L"PersistentVehicles",state.persist);opt(L"MatchPlate",state.plates);opt(L"SafeMode",state.safe);
        if(!state.persist)parking.byCar.clear();
        opt(L"CacheMB",state.maxMB,32,768);opt(L"UnloadSeconds",state.unload,5,600);opt(L"MenuKey",state.hotkey,1,254);
        opt(L"LegacyFolder",compat);opt(L"RescanSeconds",interval,1,120);
        if(!save){
            state.hotkey=menuKey(state.hotkey);
            options.apply(settings);
            actors::useGameFlash(settings.flag("Enhancements","UseEffectTxdForGunflash"));
            chatlog::configure(game,ini);
            chatui::configure(ini);
            gameplay::configure(ini);syncmp::compat::configure(ini);roleplay::configure(ini);
            copyanim::configure(ini.c_str());
            commands=0;
        }
    }
    explicit Runtime(fs::path path):game(path),root(path/"SyncMP"),ini(path/"SyncMP.ini"){
        for(auto dir:{"Characters","Global","Servers","Plates","Packs","Inbox","Exports","Covers","Settings/Accessories",".syncmp"})fs::create_directories(root/dir);
        state.gameRoot=game;
        settings.ini=ini;config(false);
        std::ifstream block(root/"Settings/Disabled.txt");
        for(std::string s;getline(block,s)&&muted.size()<10000;)if(!s.empty()&&s.size()<512)muted.insert(s);
        std::ofstream(root/"SyncMP.log")<<"SyncMP By tokyo tears | " SYNCMP_VERSION " | x86\n";
        state.action=[this](const auto& verb,const auto& item){actions.emplace_back(verb,item);};
        state.exportPack=[this](const ui::PackDraft& draft){beginExport(draft);};
        log(std::string("SA-MP ")+client::version()+" | SyncMP independiente");
    }
    void drop(const std::string& k){
        if(screen.key==k||screen.loading==k)screen.clear();
        if(auto it=loaded.find(k);it!=loaded.end()){
            used-=it->second.cost;
            if(!it->second.car)actors::release(k);
            loaded.erase(it);
        }
    }
    void flush(){
        for(auto& [id,tex]:plateCache)if(tex)reinterpret_cast<decltype(&RwTextureDestroy)>(0x7F3820)(tex);
        plateCache.clear();preloadQueue.clear();seen.clear();preloadTime=0;
        screen.clear();actors::shutdown();loaded.clear();parking.byCar.clear();live.clear();ownedObjects.clear();
        bad.clear();needs.clear();used=0;library={};scan=poll=uiTime=0;
        reloadNotice=resetScan=updateNotice=false;welcomeCheck=0;state.covers.clear();
    }
    void disconnect(){
        copyanim::reset();
        if(enabled||!server.empty()){
            ui::close();syncmp::compat::shutdown();flush();enabled=false;
            client::hideChat(false);chatui::shutdown();roleplay::shutdown();state.hidden=false;state.welcomeUntil=0;
            local.clear();server.clear();chosen.clear();overrides.clear();state.items.clear();
            state.server.clear();state.player.clear();state.selection.clear();actions.clear();
        }
    }
    ~Runtime(){
        state.action={};state.exportPack={};disconnect();screen.clear();actors::shutdown();
        syncmp::compat::shutdown();gameplay::shutdown();chatlog::shutdown();
    }
    void refresh(){
        state.items.clear();
        for(auto& [k,a]:library.all){
            ui::Item i{k,a.cat,a.nick,a.name,loaded.contains(k)};
            i.bytes=a.bytes;i.exportable=canExport(a);
            i.disabled=muted.contains(k);
            i.bone=a.mount.bone;
            for(int j=0;j<3;j++){i.pos[j]=a.mount.pos[j];i.rot[j]=a.mount.rot[j];i.scale[j]=a.mount.scale[j];}
            state.items.push_back(std::move(i));
        }
        state.loaded=(int)loaded.size();state.usedMB=(int)((used+1048575)>>20);uiTime=now+1000;
    }
    void updateIndex(){
        if(scanning.valid() && scanning.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            auto next=scanning.get();
            // A manual rescan may have been requested while an older scan was running.
            if(scope!=server||!scan){scan=0;return;}
            bool diff=library.all.size()!=next.all.size();
            for(auto& [key,old]:library.all){
                auto n=next.all.find(key);
                if(n==next.all.end()||!old.same(n->second)){
                    drop(key);bad.erase(key);needs.erase(key);diff=true;
                }
            }
            library=std::move(next);
            state.covers.clear();
            for(const auto& [name,cover]:library.covers)state.covers.emplace_back(name,cover.second);
            for(auto& w:library.warnings)if(warnings.insert(w).second)log(w);
            if(diff || resetScan)log("Biblioteca actualizada · "+std::to_string(library.all.size())+" entradas");
            resetScan=false;refresh();
            if(reloadNotice){
                reloadNotice=false;
                client::chat("Modelos recargados");
            }
        }
        if(!scanning.valid()&&(!scan||(state.autoreload&&options.cache&&now>=scan))){
            scope=server;scan=now+interval*1000;
            scanning=std::async(std::launch::async,[g=game,r=root,s=server,c=compat]{
                Library l;l.scan(g,r,s,c);return l;
            });
        }
    }
    Loaded* request(const std::string& key,bool previewOnly=false){
        if(key.empty()||bad.contains(key)||(!previewOnly&&muted.contains(key)))return nullptr;
        if(auto i=loaded.find(key);i!=loaded.end()){i->second.last=now;return &i->second;}
        if(inProgress!=key)needs[key]=now;
        return nullptr;
    }
    void trim(uint64_t reserve=0){
        uint64_t max=uint64_t(state.maxMB)<<20;
        uint64_t timeout=uint64_t(state.unload)*1000;
        if(options.level==3&&used>max*3/4)timeout=std::min(timeout,5000ull);
        else if(options.level>=2&&used>max*7/8)timeout=std::min(timeout,15000ull);
        else if(options.level>=1&&used>max*19/20)timeout=std::min(timeout,30000ull);
        while(!loaded.empty()){
            auto it=std::min_element(loaded.begin(),loaded.end(),[](auto& a,auto& b){return a.second.last<b.second.last;});
            auto idle=now-it->second.last;
            if(idle<timeout && (used+reserve<=max||idle<1000))break;
            auto name=it->first;drop(name);
        }
    }
    void streaming(){
        if(incoming.valid()&&incoming.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            inProgress.clear();auto data=incoming.get();auto& a=data.a;
            if(auto i=library.all.find(a.key);i!=library.all.end()&&a.same(i->second)){
                trim(a.bytes);
                if(used+a.bytes>(uint64_t(state.maxMB)<<20)){
                    if(warnings.insert("budget").second)log("Caché llena. Revisá el límite de memoria.");
                    return;
                }
                bool good=false;Loaded l{now,a.bytes};
                if(a.cat=="vehicles"){
                    l.car=std::make_unique<Visual>();
                    if(auto w=library.wheels.find(a.id);w!=library.wheels.end())l.car->sizes=w->second;
                    if(!a.dff.empty() && library.kinds[a.id]=="car")l.car->lighting=VehicleLighting::game();
                    good=l.car->load(data.model,data.tex,library.kinds[a.id],a.dff.empty(),options.gameTxd);
                }else good=actors::loadMemory(a.key,data.model,data.tex,a.cat=="skins");
                if(good){
                    loaded.emplace(a.key,std::move(l));used+=a.bytes;uiTime=0;
                    log("Cargado · "+a.key);
                }else {bad.insert(a.key);log("No compatible · "+a.key);}
            }
        }
        trim();
        if(!incoming.valid())while(!needs.empty()){
            auto node=needs.extract(needs.begin());auto& k=node.key();
            if(loaded.contains(k)||!library.all.contains(k)||now-node.mapped()>2000)continue;
            Asset a=library.all.at(k);if(a.txd.empty()||a.bytes>(uint64_t(state.maxMB)<<20)){bad.insert(k);continue;}
            inProgress=k;
            incoming=std::async(std::launch::async,[a]{
                return Data{a,a.dff.empty()?Bytes{}:read(a.dff,32),read(a.txd,64)};
            });
            break;
        }
    }
    void syncPlayers(){
        poll=now+800;
        auto list=client::players();
        live.clear();ownedObjects.clear();
        for(auto& p:list){
            if(p.local){
                if(fold(local)!=fold(p.nick)||aliasSkin!=p.skin)chosen.clear();
                local=state.player=p.nick;aliasSkin=p.skin;
            }
            live[p.ped]=p;
            if(canDraw()&&state.weapons)
                for(auto* object:client::attachments(p.id,p.ped,p.local))
                    if(object)ownedObjects[object]=p.ped;
            if(p.id>=0){auto copy=p;copy.ped=nullptr;seen[p.id]=copy;}
            if(options.quick&&canDraw()&&state.skins&&now<preloadTime+8000)
                request(library.skin(p.nick,p.skin));
        }
    }
    client::Person person(void* ped){
        if(!ped)return {};
        // Check the current SA-MP mapping again even between presence polls.
        auto p=client::person(ped);
        if(p.local){
            if(fold(local)!=fold(p.nick)||aliasSkin!=p.skin)chosen.clear();
            local=state.player=p.nick;aliasSkin=p.skin;
        }
        return p;
    }
    bool canDraw()const{return enabled&&state.enabled&&!state.safe;}
    void object(void* entity){
        std::string gun;
        if(canDraw()&&state.weapons&&entity){
            auto owner=ownedObjects.find(entity);
            if(owner!=ownedObjects.end()){
                auto& p=live.at(owner->second);
                auto slots=client::attachments(p.id,p.ped,p.local);
                if(std::find(slots.begin(),slots.end(),entity)!=slots.end()){
                    int id=actors::attachedId(*reinterpret_cast<unsigned short*>(static_cast<char*>(entity)+0x22));
                    if(id>=0){
                        auto k=library.numbered("weapons",fold(p.nick),id);
                        if(!k.empty()&&request(k))gun=k;
                    }
                }
            }
        }
        actors::beforeObject(entity,gun);
    }
    void ped(void* pointer){
        std::string skin,gun;std::vector<actors::Attachment> props;
        if(canDraw() && pointer){
            auto p=person(pointer);
            if(!p.nick.empty()){
                auto nick=fold(p.nick);
                if(state.skins){
                    std::string k=library.skin(nick,p.skin);
                    if(p.local&&!chosen.empty()&&library.all.contains(chosen))k=chosen;
                    if(overrides.contains(nick))k=overrides[nick];
                    if(!k.empty()&&library.all.contains(k)&&request(k))skin=k;
                }
                if(state.weapons){
                    auto k=library.numbered("weapons",nick,actors::weaponId(pointer));
                    if(request(k))gun=k;
                }
                if(state.accessories){
                    for(const auto& owner:{nick,std::string("*")}){
                        auto it=library.adornments.find(owner);
                        if(it!=library.adornments.end())for(auto& k:it->second)if(props.size()<16&&request(k))props.push_back(library.all.at(k).mount);
                    }
                }
            }
        }
        actors::before(pointer,skin,gun,props);
    }
    void car(void* obj){
        if(carDepth++||!canDraw()||!state.cars||!obj)return;
        auto raw=static_cast<unsigned char*>(obj);
        auto* current=*reinterpret_cast<RpClump**>(raw+0x18);
        auto id=*reinterpret_cast<uint16_t*>(raw+0x22);
        if(!current||current->object.type!=rpCLUMP||!rootOf(current)||!library.kinds.contains(id))return;
        auto v=(state.persist||state.plates||options.plate)?client::vehicle(obj):client::Vehicle{};
        RwTexture* plate=nullptr;
        if(options.plate&&v.identity&&v.id>0&&v.id<2000){
            if(!plateCache.contains(v.id)){
                char label[9]{};sprintf_s(label,"ID %04d",v.id);
                plateCache[v.id]=reinterpret_cast<RwTexture*(__cdecl*)(char*,unsigned char)>(0x6FDEA0)(label,0);
            }
            plate=plateCache[v.id];
            if(plate){
                auto native=*reinterpret_cast<RwTexture**>(raw+0x588);
                eachAtomic(current,[&](RpAtomic* a){
                    if(!a->geometry)return;
                    auto& ml=a->geometry->matList;
                    for(int j=0;j<ml.numMaterials;j++){
                        auto m=ml.materials[j];
                        if(!m||!m->texture||m->texture==plate)continue;
                        if(m->texture==native||!_strnicmp(m->texture->name,"carplate",8)){
                            plateRestore.emplace_back(m,m->texture);m->texture=plate;
                        }
                    }
                });
            }
        }
        auto driver=person(*reinterpret_cast<void**>(raw+0x460));
        auto k=parking.select(library,obj,id,v.id,v.identity,driver.nick,v.plate,state.persist,state.plates);
        auto item=request(k);if(!item||!item->car)return;
        auto& model=*item->car;
        model.sync(current,plate);
        if(model.texturesOnly){carDraw=&model;return;}
        if(draw.begin(current,model)){
            model.lightFor(obj);
            if(options.ivf)model.colors();
            vehiclePass.render(model,gameDevice());
        }
        model.reset();
    }
    static RwFrame* rootOf(RpClump* c){return cars::root(c);}
    void endCar(void* obj){
        if(!carDepth||--carDepth)return;
        if(draw.original)draw.end(obj?*reinterpret_cast<RpClump**>(static_cast<unsigned char*>(obj)+0x18):nullptr);
        if(carDraw){carDraw->reset();carDraw=nullptr;}
        for(auto [m,t]:plateRestore)m->texture=t;
        plateRestore.clear();
    }
    void preview(){
        if(!ui::open()||state.safe){if(!screen.key.empty()||!screen.loading.empty())screen.clear();return;}
        auto& key=state.selection;
        auto it=library.all.find(key);
        if(it==library.all.end()||it->second.txd.empty()){screen.clear();return;}
        if(screen.key!=key&&screen.loading!=key)screen.clear();
        if(auto p=request(key,true)){
            auto clump=p->car?p->car->clump:actors::preview(key);
            if(p->car&&clump&&screen.key!=key)p->car->previewPose();
            screen.draw(key,clump,it->second.cat=="skins",it->second.cat=="vehicles",it->second.dff,it->second.txd);
        }
    }
    void choose(const Asset& asset){
        if(asset.cat!="skins")return;
        if(muted.contains(asset.key)){log("Activá ese modelo en la biblioteca primero.");return;}
        chosen=asset.key;
        log("Outfit local · "+asset.nick+" / "+asset.name);poll=0;
    }
    void adjust(const ui::Item& i,Asset& a){
        if(a.cat!="accessories")return;
        auto& m=a.mount;std::ostringstream out;out<<"[Attachment]\nBone="<<i.bone<<'\n';
        for(int j=0;j<3;j++){
            char c="XYZ"[j];
            out<<c<<'='<<i.pos[j]<<"\nR"<<c<<'='<<i.rot[j]<<"\nS"<<c<<'='<<i.scale[j]<<'\n';
        }
        auto p=root/"Settings"/"Accessories"/(slug(a.nick)+"--"+slug(a.name)+".ini");
        writeAtomic(p,out.str());transform(p,m);scan=0;refresh();log("Anclaje guardado · "+a.name);
    }
    void execute(std::string op,const ui::Item& item){
        if(op=="save"){config(true);log("Preferencias guardadas");}
        if(op=="anim"||op=="animLoop"){
            copyanim::playId(copyanim::parseCatalog(item.key),op=="animLoop");return;
        }
        if(op=="reloadChat")reloadNotice=true;
        if(op=="reload"||op=="reloadChat"){
            auto oldCommon=options.gameTxd;
            scan=0;resetScan=true;bad.clear();config(false);warnings.clear();
            if(oldCommon!=options.gameTxd)for(auto& [k,a]:library.all)if(a.cat=="vehicles")drop(k);
            if(!options.preload)preloadQueue.clear();
        }
        if(op=="reset"){chosen.clear();poll=0;log("Outfit automático");}
        if(op=="folder"||op=="exports"||op=="covers"){
            auto dir=op=="folder"?root:root/(op=="exports"?"Exports":"Covers");
            if(fs::is_directory(dir))ShellExecuteW(nullptr,L"open",dir.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
            return;
        }
        auto it=library.all.find(item.key);if(it==library.all.end())return;
        auto& a=it->second;
        if(op=="toggle"){
            if(!muted.erase(a.key)){
                muted.insert(a.key);drop(a.key);
                if(chosen==a.key){chosen.clear();poll=0;}
            }
            std::string list;for(auto& k:muted)list+=k+"\n";
            writeAtomic(root/"Settings/Disabled.txt",list);refresh();
        }
        if(op=="preview"){state.selection=a.key;if(a.dff.empty())log("Reemplazo TXD. Se ve en el vehículo del juego.");}
        if(op=="select")choose(a);
        if(op=="attach")adjust(item,a);
        if(op=="install"||op=="remove"){
            if((op=="install"&&a.cat!="inbox")||(op=="remove"&&a.cat!="packs"))return;
            bool started=editPack(root,a.dff,a.nick,op=="install");
            log(started?"Procesando el pack…":"Hay otra operación de packs en curso.");
        }
    }
    bool editPack(const std::filesystem::path& root,const std::filesystem::path& path,
              const std::string& nick,bool install){
        if(packEdit.valid()||packExport.valid())return false;
        packEdit=std::async(std::launch::async,[=]()->std::string{
            try {
                if(install){
                    if(path.parent_path()!=root/"Inbox"||cars::fold(path.extension().string())!=".syncpack")
                        return "Ruta de paquete no admitida.";
                    return packs::install(root,path)?"Paquete instalado.":"El paquete ya estaba instalado.";
                }
                return packs::remove(root,nick)?"Paquete retirado.":"No se pudo retirar el paquete.";
            }catch(const std::exception&){return "No se aplicó el cambio. Revisá el archivo del paquete.";}
        });
        return true;
    }
    void beginExport(const ui::PackDraft& draft){
        if(packExport.valid())return;
        state.exportStatus.clear();state.exportFailed=false;
        try{
            if(packEdit.valid())throw std::runtime_error("Esperá a que termine la operación de paquetes.");
            auto request=selectedFiles(library,draft);
            packExport=std::async(std::launch::async,[r=root,request=std::move(request)]{
                return packs::exportPack(r,request);
            });
            state.exporting=true;
        }catch(const std::exception& e){
            state.exportFailed=true;state.exportStatus=e.what();
        }
    }
    void finishExport(){
        if(!packExport.valid()||packExport.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
        state.exporting=false;
        try{
            state.exportStatus="Guardado en Exports · "+packExport.get().filename().string();
        }catch(const std::exception& e){
            state.exportFailed=true;state.exportStatus=e.what();
        }
        log(state.exportStatus);
    }
    void welcome(){
        if(checking.valid() && checking.wait_for(std::chrono::seconds(0))==std::future_status::ready)
            releaseStatus=checking.get();
        if((!welcomeCheck&&!updateNotice) || now<welcomeCheck || state.hidden || !client::playing())return;
        if(welcomeCheck){
            client::chat(updates::welcome,true);
            welcomeCheck=0;
        }
        if(updateNotice && releaseStatus){
            client::chat(updates::message(*releaseStatus));
            updateNotice=false;
        }
    }
    void tick(){
        now=GetTickCount64();
        finishExport();
        gameplay::tick();
        if(!client::connected()){disconnect();return;}
        auto addr=fold(client::server());if(addr.empty()){disconnect();return;}
        if(addr!=server){
            disconnect();server=state.server=addr;enabled=true;commands=0;
            state.welcomeUntil=options.splash?now+3500:0;preloadTime=now;
            welcomeCheck=now+4500;
            updateNotice=settings.flag("SyncMP","CheckUpdates",true);
            if(updateNotice && !releaseStatus && !checking.valid()){
                try{checking=std::async(std::launch::async,updates::check);}
                catch(const std::exception&){releaseStatus=updates::Status::unavailable;}
            }
            if(options.preload)for(auto& row:client::models())if(row.id>0&&row.base>=0&&row.base<312)preloadQueue.push_back(row.id);
            log("Conectado · "+addr);
        }
        syncmp::compat::tick(client::version());
        state.hidden=gameplay::f10Hidden(true);client::hideChat(state.hidden);
        if(state.hidden&&ui::open())ui::close();
        roleplay::tick(client::version());
        copyanim::tick(ui::open());
        chatui::tick(client::version(),chatlog::line);
        if(now>=chatPoll){
            chatPoll=now+(options.chatOpt?80:0);

            auto msg=chatlog::status();
            if(chatNote!=msg){chatNote=msg;if(!msg.empty())log(msg);}
        }
        if(!preloadQueue.empty()&&now>preloadTime+250&&canDraw()){
            client::preload(preloadQueue.front());preloadQueue.pop_front();preloadTime=now;
        }
        while(!actions.empty()){
            auto [op,i]=std::move(actions.front());actions.pop_front();execute(op,i);
        }
        if(packEdit.valid()&&packEdit.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            log(packEdit.get());scan=0;resetScan=true;
        }
        if(now>=poll)syncPlayers();
        updateIndex();
        welcome();
        if(!state.safe&&*reinterpret_cast<RwTexDictionary**>(0xB4E688))streaming();
        if(now>=uiTime)refresh();
    }
};
}


