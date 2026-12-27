#include "library.hpp"
#include "settings.hpp"
#include <cassert>
#include <iostream>

namespace fs = std::filesystem;
using namespace syncmp;

int main(){
    auto game=fs::temp_directory_path()/("syncmp-scan-"+std::to_string(GetCurrentProcessId()));
    if(!fs::create_directory(game))return 1;
    auto root=game/"SyncMP";
    auto asset=[&](std::string name){
        fs::create_directories((root/name).parent_path());
        for(auto ext:{".dff",".txd"})std::ofstream(root/(name+ext))<<"test";
    };
    fs::create_directory(game/"data");
    std::ofstream(game/"data/vehicles.ide")<<"560, sultan, sultan, car\n";
    asset("Characters/Ana/Skins/default");
    asset("Characters/Ana/Skins/formal");
    asset("Characters/Ana/Vehicles/sultan");
    asset("Servers/localhost_7777/Characters/Ana/Skins/46");
    for(auto nick:{"Ines","Manuel","Luis","Rosa","Pablo","Juan"})
        asset(std::string("Packs/")+nick+"/Skins/20");
    std::ofstream(root/"Packs/Manuel/.syncmp.json")<<R"({"origin":null})";
    std::ofstream(root/"Packs/Luis/.syncmp.json")<<R"({"origin":"legacy"})";
    std::ofstream(root/"Packs/Rosa/.syncmp.json")<<"{";
    std::ofstream(root/"Packs/Pablo/.syncmp.json")<<R"({"origin":""})";
    std::ofstream(root/"Packs/Juan/.syncmp.json")<<R"({"manifest":{}})";
    fs::create_directory(root/"Inbox");
    std::ofstream(root/"Inbox/Ana.syncpack")<<"test";
    Library lib,other;
    lib.scan(game,root,"localhost:7777",false);
    other.scan(game,root,"other:7777",false);
    assert(lib.skin("Ana",46)=="skins/ana/46");
    assert(other.skin("Ana",46)=="skins/ana/default");
    assert(lib.skin("Ana",46,"formal")=="skins/ana/formal");
    assert(lib.all.contains("inbox/ana.syncpack"));
    for(auto nick:{"Ines","Manuel","Pablo","Juan"})assert(!lib.skin(nick,20).empty());
    assert(lib.skin("Luis",20).empty()&&lib.all.contains("packs/luis"));
    assert(lib.skin("Rosa",20).empty());
    Persistence parking;
    int car;
    auto drive=[&](std::string nick){return parking.select(lib,&car,560,15,77,nick,"",true,true);};
    assert(drive("Ana")=="vehicles/ana/560");
    assert(drive("")=="vehicles/ana/560");
    assert(drive("Ines").empty()&&drive("").empty());
    std::ifstream defaults("config/SyncMP.ini");
    std::string ini((std::istreambuf_iterator<char>(defaults)),{});
    assert(ini.find("AutoSync=")==ini.npos&&ini.find("AutoUpdatePacks=")==ini.npos);
    auto old=ini;
    const std::string current="PersistentVehicles=1\nVehicleDefaultsVersion=1\n",theme="CustomUIColors=false\n";
    old.replace(old.find(current),current.size(),"PersistentVehicles=0\nAutoSync=0\n");
    old.erase(old.find(theme),theme.size());
    old.insert(old.find("[Internal]\n")+11,"AutoUpdatePacks=true\n");
    auto stock=[&]{return stockVehicleDefaults(game/"old.ini",ini.data(),DWORD(ini.size()));};
    std::ofstream(game/"old.ini")<<old;
    assert(stock());
    std::ofstream(game/"old.ini",std::ios::app)<<"\nCustom=1\n";
    assert(!stock());
    fs::remove_all(game);
    std::cout<<"OK local library, manual packs, persistence and settings\n";
}
