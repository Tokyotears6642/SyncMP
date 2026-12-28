#include "library.hpp"
#include "package_selection.hpp"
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
    std::ofstream(game/"data/vehicles.ide")
        <<"560, sultan, sultan, car, SULTAN, SULTAN, null, richfamily, 7, 0, 0, -1, 0.7, 0.71, 1\n"
        <<"562, elegy, elegy, car\n";
    asset("Characters/Ana/Skins/default");
    asset("Characters/Ana/Skins/formal");
    asset("Characters/Ana/Vehicles/sultan");
    asset("Characters/Ana/Accessories/watch");
    fs::create_directories(root/"Settings/Accessories");
    std::ofstream(root/"Settings/Accessories/ana--watch.ini")<<"[Attachment]\nBone=3\n";
    fs::create_directory(root/"Covers");
    std::ofstream(root/"Covers/book.JPG")<<"cover";
    std::ofstream(root/"Covers/note.txt")<<"private";
    fs::create_directory(game/"custom_models");
    for(auto ext:{".dff",".txd"})std::ofstream(game/"custom_models"/(std::string("Ana_Test_sultan")+ext))<<"test";
    asset("Servers/localhost_7777/Characters/Ana/Skins/46");
    asset("Plates/DEMO-123_sultan");
    auto serverTxd=root/"Servers/localhost_7777/Plates/DEMO123_sultan.txd";
    fs::create_directories(serverTxd.parent_path());
    std::ofstream(serverTxd)<<"test";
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
    lib.scan(game,root,"localhost:7777",true);
    assert(lib.wheels.at(560).front==.7f && lib.wheels.at(560).rear==.71f);
    assert(!lib.wheels.at(562).front && !lib.wheels.at(562).rear);
    other.scan(game,root,"other:7777",false);
    assert(lib.covers.size()==1&&lib.covers.at("book.JPG").second==5);
    ui::PackDraft draft{"Ana","Outfit","Test","1.0","book.JPG",{"vehicles/ana/560","accessories/ana/watch"}};
    auto selected=selectedFiles(lib,draft);
    assert(selected.files.size()==5&&selected.preview==root/"Covers/book.JPG");
    assert(selected.files[0].path=="Vehicles/sultan.dff");
    assert(selected.files[4].path=="Accessories/watch.ini");
    assert(selected.files[4].source==root/"Settings/Accessories/ana--watch.ini");
    auto invalid=[&]{
        try{selectedFiles(lib,draft);return false;}catch(const std::runtime_error&){return true;}
    };
    draft.nick="Other";assert(invalid());
    draft.nick="Ana";draft.cover="../note.txt";assert(invalid());
    draft.cover.clear();draft.keys={"inbox/ana.syncpack"};assert(invalid());
    draft.nick="Ana Test";draft.keys={"vehicles/ana_test/560"};
    assert(selectedFiles(lib,draft).files.front().path=="Vehicles/560.dff");
    assert(lib.skin("Ana",46)=="skins/ana/46");
    assert(other.skin("Ana",46)=="skins/ana/default");
    assert(lib.skin("Ana",46,"formal")=="skins/ana/formal");
    assert(lib.all.contains("inbox/ana.syncpack"));
    for(auto nick:{"Ines","Manuel","Pablo","Juan"})assert(!lib.skin(nick,20).empty());
    assert(lib.skin("Luis",20).empty()&&lib.all.contains("packs/luis"));
    assert(lib.skin("Rosa",20).empty());
    auto plateKey=lib.find("vehicles","@demo123","560");
    assert(plateKey=="vehicles/@demo123/560");
    const auto& texture=lib.all.at(plateKey);
    assert(texture.plate&&texture.dff.empty()&&texture.txd==serverTxd);
    assert(other.all.at(plateKey).dff==root/"Plates/DEMO-123_sultan.dff");
    Persistence parking;
    int car,second;
    auto drive=[&](std::string nick,std::string plate="",bool usePlate=true){
        return parking.select(lib,&car,560,15,77,nick,plate,true,usePlate);
    };
    assert(drive("Ana")=="vehicles/ana/560");
    assert(drive("Ana","DEMO-123")==plateKey);
    assert(drive("","demo 123")==plateKey);
    assert(drive("","DEMO-123",false)=="vehicles/ana/560");
    assert(drive("","DEMO-124")=="vehicles/ana/560");
    assert(drive("")=="vehicles/ana/560");
    assert(parking.select(lib,&second,560,16,78,"","DEMO-123",true,true)==plateKey);
    assert(parking.select(lib,&second,560,16,78,"","",true,true).empty());
    assert(parking.select(lib,&second,560,16,78,"","DEMO-124",true,true).empty());
    assert(parking.select(lib,&second,562,16,78,"","DEMO-123",true,true).empty());
    assert(drive("Ines").empty()&&drive("").empty());
    std::ifstream defaults("config/SyncMP.ini");
    std::string ini((std::istreambuf_iterator<char>(defaults)),{});
    assert(ini.find("AutoSync=")==ini.npos&&ini.find("AutoUpdatePacks=")==ini.npos);
    assert(ini.find("Screenshot")==ini.npos);
    assert(menuKey(VK_F8)==VK_F9 && menuKey(VK_F7)==VK_F9 && menuKey(VK_F11)==VK_F11);
    auto old=ini;
    old.insert(old.find("[Fixes]"),"[BetterScreenshots]\nEnabled=true\nDualScreenshots=false\n\n");
    old.erase(old.find("CheckUpdates=1\n"),std::string("CheckUpdates=1\n").size());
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
