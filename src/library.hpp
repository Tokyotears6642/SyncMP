#pragma once
#include <windows.h>
#include "catalog.hpp"
#include "actors.hpp"
#include <cmath>
#include <unordered_map>
#include <set>
#include "../vendor/json/json.hpp"
namespace syncmp {
using namespace cars;
inline std::string slug(std::string s){
    s=fold(s);
    for(auto& c:s)if(!(c>='a'&&c<='z')&&!(c>='0'&&c<='9')&&c!='.'&&c!='-')c='_';
    return s=="."||s==".."?"":s;
}
inline std::string plateName(std::string x){
    x=fold(x);std::erase_if(x,[](unsigned char c){return !(c>='a'&&c<='z')&&!(c>='0'&&c<='9');});return x;
}
inline int weapon(std::string n){
    static const std::string names[]={"fist","brassknuckle","golfclub","nitestick","knifecur","bat","shovel","poolcue","katana","chnsaw","gun_dildo1","gun_dildo2","gun_vibe1","gun_vibe2","flowera","gun_cane","grenade","teargas","molotov","","","","colt45","silenced","desert_eagle","chromegun","sawnoff","shotgspa","micro_uzi","mp5lng","ak47","m4","tec9","cuntgun","sniper","rocketla","heatseek","flame","minigun","satchel","bomb","spraycan","fire_ex","camera","nvgoggles","irgoggles","gun_para"};
    static const std::map<std::string,int> nick={{"deagle",24},{"eagle",24},{"deserteagle",24},{"9mm",22},{"pistol",22},{"shotgun",25},{"spas12",27},{"uzi",28},{"mp5",29},{"knife",4},{"rifle",33},{"ak-47",30},{"silencer",23}};
    if(n.empty())return -1;
    if(auto it=nick.find(n);it!=nick.end())return it->second;
    for(int i=1;i<47;i++)if(n==names[i]||n==std::to_string(i))return i;
    return -1;
}
struct Asset {
    std::string key,cat,nick,name;
    fs::path dff,txd,ini;
    int id=-1;
    bool plate=false;
    uint64_t bytes=0;
    std::array<int64_t,3> stamp{};
    actors::Attachment mount;
    int priority=0;
    bool same(const Asset& b)const{return dff==b.dff&&txd==b.txd&&stamp==b.stamp&&bytes==b.bytes;}
};
inline void transform(const fs::path& p,actors::Attachment& m){
    std::ifstream f(p);
    for(std::string line;std::getline(f,line);){
        auto at=line.find('='); if(at==line.npos)continue;
        auto name=fold(line.substr(0,at));std::erase(name,'_');std::erase(name,'\t');
        char* tail=nullptr;float v=strtof(line.c_str()+at+1,&tail);if(!std::isfinite(v)||tail==line.c_str()+at+1)continue;
        if(name=="bone")m.bone=int(std::clamp(v,0.f,99.f));
        for(int i=0;i<3;i++){
            std::string x(1,"xyz"[i]);
            if(name==x)m.pos[i]=std::clamp(v,-5.f,5.f);
            if(name=="r"+x)m.rot[i]=std::clamp(v,-360.f,360.f);
            if(name=="s"+x)m.scale[i]=std::clamp(v,0.01f,10.f);
        }
    }
}
inline std::string resource(std::string cat,std::string owner,std::string id){
    return cat+"/"+fold(owner)+"/"+fold(id);
}
struct Library {
    std::map<std::string,Asset> all;
    std::map<std::string,std::pair<fs::path,uint64_t>> covers;
    std::map<std::string,std::vector<std::string>> adornments;
    std::map<int,std::string> kinds;
    std::map<int,WheelSizes> wheels;
    std::vector<std::string> warnings;
    Models known;
    fs::path base;
    std::string find(std::string cat,std::string owner,std::string name)const{
        auto key=resource(cat,owner,name);return all.contains(key)?key:"";
    }
    std::string skin(std::string nick,int id,std::string alias={})const{
        for(auto& owner:{nick,std::string("*")}){
            if(!alias.empty())if(auto r=find("skins",owner,alias);!r.empty())return r;
            if(auto r=find("skins",owner,std::to_string(id));!r.empty())return r;
            if(auto r=find("skins",owner,"default");!r.empty())return r;
        }
        return {};
    }
    std::string numbered(std::string cat,std::string nick,int id)const{
        auto key=find(cat,nick,std::to_string(id));
        return key.empty()?find(cat,"*",std::to_string(id)):key;
    }
    void add(Asset a){
        if(a.key.empty())return;
        if(auto i=all.find(a.key);i!=all.end()&&i->second.priority>=a.priority)return;
        if(!a.txd.empty()){
            if(!fs::is_regular_file(a.txd)){warnings.push_back("Falta TXD: "+a.name);return;}
            // Export only the active attachment settings, never an unrelated model INI.
            if(a.cat=="accessories"){
                if(fs::is_regular_file(a.ini))transform(a.ini,a.mount);
                auto custom=base/"Settings"/"Accessories"/(slug(a.nick)+"--"+slug(a.name)+".ini");
                if(fs::is_regular_file(custom)){transform(custom,a.mount);a.ini=custom;}
                else if(!fs::is_regular_file(a.ini))a.ini.clear();
            }else a.ini.clear();
            int j=0;
            for(auto& p:{a.dff,a.txd,a.ini}){
                if(!p.empty()&&fs::is_regular_file(p)){
                    a.stamp[j]=fs::last_write_time(p).time_since_epoch().count();a.bytes+=fs::file_size(p);
                }++j;
            }
            a.mount.key=a.key;
        }
        all.insert_or_assign(a.key,std::move(a));
    }
    template<class Fn> static void each(const fs::path& dir,Fn cb){
        std::error_code ec;
        fs::directory_iterator it(dir,fs::directory_options::skip_permission_denied,ec);
        if(ec)return;
        for(auto& entry:it)if(!entry.is_symlink())cb(entry);
    }
    void files(fs::path dir,std::string owner,std::string cat,int priority,bool legacy=false,bool plates=false){
        each(dir,[&](const auto& e){
            if(cat=="legacy"&&priority>-12&&e.is_directory()){
                if((GetFileAttributesW(e.path().c_str())&FILE_ATTRIBUTE_REPARSE_POINT)==0)
                    files(e.path(),owner,cat,priority-1,true);
                return;
            }
            if(!e.is_regular_file())return;
            auto p=e.path(); auto ext=fold(p.extension().string());
            if(ext!=".dff"&&ext!=".txd")return;
            auto d=p,t=p;d.replace_extension(".dff");t.replace_extension(".txd");
            if(ext==".txd"&&fs::is_regular_file(d))return;
            Asset a;a.cat=cat;a.nick=owner;a.name=p.stem().string();a.priority=priority;a.plate=plates;
            std::string n=fold(a.name);
            if(legacy){
                if(auto k=parse(n,known)){
                    a.nick=plates?"@"+plateName(k->nick):k->nick;a.id=k->id;a.cat="vehicles";
                }else if(cat=="legacy"){
                    a.cat="skins";a.nick=a.name;a.name="default";
                    if(auto wid=weapon(n);wid>0&&n.front()>='a'&&n.front()<='z'){
                        a.cat="weapons";a.nick="*";a.name=n;a.id=wid;
                    }
                    for(auto i=n.find('_',1);i!=n.npos;i=n.find('_',i+1)){
                        int id=weapon(n.substr(i+1));
                        if(id>0){a.id=id;a.nick=n.substr(0,i);a.cat="weapons";a.name=n.substr(i+1);break;}
                    }
                }else return;
            }else if(cat=="vehicles"){
                if(!known.contains(n)){warnings.push_back("Vehiculo desconocido: "+n);return;}a.id=known.at(n);
            }else if(cat=="weapons"){
                a.id=weapon(n); if(a.id<1){warnings.push_back("Arma desconocida: "+n);return;}
            }
            if(ext==".txd"&&a.cat!="vehicles")return;
            if(ext==".dff")a.dff=d;
            a.txd=t;a.ini=p;a.ini.replace_extension(".ini");
            a.key=resource(a.cat,a.nick,a.id<0?a.name:std::to_string(a.id));add(std::move(a));
        });
    }
    void folder(fs::path path,std::string owner,int priority){
        files(path/"Skins",owner,"skins",priority);
        files(path/"Vehicles",owner,"vehicles",priority);
        files(path/"Weapons",owner,"weapons",priority);
        files(path/"Accessories",owner,"accessories",priority);
        if(fs::is_regular_file(path/"skin.dff")){
            Asset a;a.cat="skins";a.nick=owner;a.name="default";a.key=resource(a.cat,owner,a.name);
            a.dff=path/"skin.dff";a.txd=path/"skin.txd";a.priority=priority-1;add(std::move(a));
        }
    }
    // Keep legacy downloads removable without loading their models as local content.
    static bool localPack(const fs::path& dir){
        const auto path=dir/".syncmp.json";
        std::error_code ec;
        if(!fs::exists(path,ec))return !ec;
        if(fs::is_symlink(path,ec)||ec||fs::file_size(path,ec)>262144||ec)return false;
        std::ifstream file(path,std::ios::binary);
        if(!file)return false;
        auto meta=nlohmann::json::parse(file,nullptr,false);
        if(!meta.is_object())return false;
        auto origin=meta.find("origin");
        return origin==meta.end()||origin->is_null()||*origin=="";
    }
    void scan(fs::path game,fs::path root,std::string server,bool compatibility){
        base=root;
        std::ifstream ide(game/"data"/"vehicles.ide");
        for(std::string ln;getline(ide,ln);){
            std::replace(ln.begin(),ln.end(),',',' ');
            int id;std::string name,txd,kind;std::istringstream ss(ln);
            if(ss>>id>>name>>txd>>kind && id>=400&&id<=611){
                kinds[id]=fold(kind);known[fold(name)]=known[std::to_string(id)]=id;
                if(kinds[id]=="car")wheels[id]=WheelSizes::parse(ss);
            }
        }
        if(compatibility){
            files(game/"custom_models","","legacy",0,true);
            files(game/"custom_models"/"vehicles","","vehicles",1,true);
        }
        files(game/"custom_vehicles","","vehicles",2,true);
        files(game/"custom_vehicles"/"vehicles","","vehicles",3,true);
        auto actorsAt=[&](fs::path dir,int rank,bool installed){
            each(dir,[&](const auto& e){
                if(!e.is_directory())return;
                auto nick=e.path().filename().string();if(nick.empty()||nick[0]=='.')return;
                if(installed){
                    Asset a;a.cat="packs";a.nick=nick;a.name=nick;a.key="packs/"+fold(nick);a.dff=e.path();add(a);
                    if(!localPack(e.path()))return;
                }
                folder(e.path(),nick,rank);
            });
        };
        folder(root/"Global","*",6);
        files(root/"Plates","","vehicles",7,true,true);
        actorsAt(root/"Packs",10,true);
        actorsAt(root/"Players",15,false);
        actorsAt(root/"Characters",20,false);
        if(!server.empty()){
            auto dir=root/"Servers"/slug(server);
            folder(dir/"Global","*",25);actorsAt(dir/"Characters",30,false);
            files(dir/"Plates","","vehicles",30,true,true);
        }
        each(root/"Inbox",[&](const auto& e){
            if(!e.is_regular_file()||fold(e.path().extension().string())!=".syncpack")return;
            Asset a;a.cat="inbox";a.name=e.path().filename().string();a.key="inbox/"+fold(a.name);a.dff=e.path();add(std::move(a));
        });
        each(root/"Covers",[&](const auto& e){
            std::error_code ec;
            if(!e.is_regular_file(ec) || (GetFileAttributesW(e.path().c_str())&FILE_ATTRIBUTE_REPARSE_POINT))return;
            const auto ext=e.path().extension().wstring();
            if(_wcsicmp(ext.c_str(),L".jpg") && _wcsicmp(ext.c_str(),L".jpeg") && _wcsicmp(ext.c_str(),L".png"))return;
            const auto name=e.path().filename().u8string();
            const auto size=e.file_size(ec);
            if(!ec)covers.emplace(std::string(name.begin(),name.end()),std::make_pair(e.path(),size));
        });
        for(auto& [k,a]:all)if(a.cat=="accessories")adornments[fold(a.nick)].push_back(k);
    }
};
struct Persistence {
    struct Holder {std::string nick;int model,id;uintptr_t token;};
    std::unordered_map<void*,Holder> byCar;
    void clear(void* car){byCar.erase(car);}
    std::string select(const Library& lib,void* car,int model,int id,uintptr_t token,std::string nick,std::string plate,bool keep,bool usePlate){
        if(!keep)clear(car);
        else if(!nick.empty())byCar[car]={nick,model,id,token};
        else if(auto i=byCar.find(car);i!=byCar.end()){
            auto& old=i->second;
            if(old.model==model&&old.id==id&&old.token==token)nick=old.nick;else clear(car);
        }
        if(usePlate&&!plate.empty()){
            auto k=lib.find("vehicles","@"+plateName(plate),std::to_string(model));if(!k.empty())return k;
        }
        return lib.numbered("vehicles",nick,model);
    }
};
}


