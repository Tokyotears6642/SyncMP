#pragma once
#include <charconv>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <set>
#include <algorithm>
#include <windows.h>
namespace syncmp {
// The previous release shipped with persistence off. Upgrade only its stock
// INI, tolerating LF/CRLF differences. The version key keeps a subsequent
// explicit opt-out from ever looking like that old default.
inline bool stockVehicleDefaults(const std::filesystem::path& path,const void* data,DWORD size){
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    if(!in||in.tellg()<=0||in.tellg()>65536)return false;
    std::string installed(static_cast<size_t>(in.tellg()),'\0');
    in.seekg(0);
    if(!in.read(installed.data(),installed.size()))return false;
    std::string previous(static_cast<const char*>(data),size);
    std::erase(installed,'\r');std::erase(previous,'\r');
    constexpr char current[]="PersistentVehicles=1\nVehicleDefaultsVersion=1\n";
    auto pos=previous.find(current);
    if(pos==std::string::npos)return false;
    previous.replace(pos,sizeof(current)-1,"PersistentVehicles=0\n");
    // The stock INIs shipped before the vehicle migration had no theme flag.
    constexpr char themeOptIn[]="CustomUIColors=false\n";
    if(auto flag=previous.find(themeOptIn);flag!=std::string::npos)
        previous.erase(flag,sizeof(themeOptIn)-1);
    // Early installations appended some keys at the end of their section.
    auto entries=[](const std::string& text){
        std::multiset<std::pair<std::string,std::string>> rows;
        std::istringstream input(text);
        std::string group,line;
        while(std::getline(input,line)){
            if(line.empty())continue;
            if(line.front()=='['&&line.back()==']')group=line;
            // Obsolete defaults must not prevent migration of a stock INI.
            else if(group=="[BetterScreenshots]")continue;
            else if(group=="[SyncMP]"&&(line=="AutoSync=0"||line=="CheckUpdates=1"))continue;
            else if(group=="[Internal]"&&line=="AutoUpdatePacks=true")continue;
            else rows.emplace(group,line);
        }
        return rows;
    };
    return entries(installed)==entries(previous);
}
// Single-file install. Keep customized settings intact.
inline bool ensureDefaults(HMODULE module,const std::filesystem::path& target){
    HRSRC entry=FindResourceW(module,MAKEINTRESOURCEW(101),MAKEINTRESOURCEW(10));
    if(!entry)return false;
    DWORD size=SizeofResource(module,entry);
    auto data=LockResource(LoadResource(module,entry));
    if(!data||!size)return false;
    if(GetFileAttributesW(target.c_str())!=INVALID_FILE_ATTRIBUTES){
        if(GetPrivateProfileIntW(L"SyncMP",L"VehicleDefaultsVersion",0,target.c_str())==0
           &&stockVehicleDefaults(target,data,size)
           &&!WritePrivateProfileStringW(L"SyncMP",L"PersistentVehicles",L"1",target.c_str()))return false;
        struct Entry{const wchar_t *group,*key,*value;};
        static constexpr Entry added[]={
            {L"SyncMP",L"PersistentVehicles",L"1"},
            {L"SyncMP",L"VehicleDefaultsVersion",L"1"},
            {L"SyncMP",L"CheckUpdates",L"1"},
            {L"General",L"CustomUIColors",L"false"},
            {L"Enhancements",L"ImprovedBuildingRemoval",L"true"},
            {L"Enhancements",L"BetterBuildingRemoval",L"false"},
            {L"Fixes",L"PedArtifactFix",L"true"},
            {L"Fixes",L"AttachedObjectFix",L"true"}
        };
        wchar_t buf[64]{};
        for(const auto& e:added){
            GetPrivateProfileStringW(e.group,e.key,L"__unset__",buf,64,target.c_str());
            if(!wcscmp(buf,L"__unset__")&&!WritePrivateProfileStringW(e.group,e.key,e.value,target.c_str()))return false;
        }
        return true;
    }
    HANDLE file=CreateFileW(target.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)return GetLastError()==ERROR_FILE_EXISTS;
    DWORD bytes=0;
    bool ok=WriteFile(file,data,size,&bytes,nullptr)&&bytes==size;
    CloseHandle(file);
    return ok;
}
struct Controls {
    std::filesystem::path ini;
    std::string read(const char* group,const char* key,const char* fallback="")const{
        char buffer[256]{};
        GetPrivateProfileStringA(group,key,fallback,buffer,sizeof(buffer),ini.string().c_str());
        return buffer;
    }
    bool flag(const char* group,const char* key,bool fallback=false)const{
        auto value=read(group,key);
        if(value=="1"||!_stricmp(value.c_str(),"true")||!_stricmp(value.c_str(),"yes"))return true;
        if(value=="0"||!_stricmp(value.c_str(),"false")||!_stricmp(value.c_str(),"no"))return false;
        return fallback;
    }
    int number(const char* group,const char* key,int fallback,int low,int high)const{
        auto value=read(group,key);
        int n=0; auto [pos,ec]=std::from_chars(value.data(),value.data()+value.size(),n);
        if(ec!=std::errc{}||pos!=value.data()+value.size())return fallback;
        return std::clamp(n,low,high);
    }
    bool set(const char* group,const char* key,const std::string& s)const{
        return WritePrivateProfileStringA(group,key,s.c_str(),ini.string().c_str())!=FALSE;
    }
    std::string command(const char* key,const char* fallback)const{
        auto s=read("General",key,fallback);
        if(s.empty()||s.size()>22||s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")!=s.npos)return fallback;
        return s;
    }
};
inline int menuKey(int requested){
    return requested<VK_F1||requested>VK_F12||requested==VK_F7||requested==VK_F8||requested==VK_F10 ? VK_F9:requested;
}
inline bool parseNumber(std::string s,unsigned& value){
    if(s.empty())return false;
    bool hex=s.starts_with("0x")||s.starts_with("0X");
    auto first=s.data()+(hex?2:0),end=s.data()+s.size();
    auto [p,e]=std::from_chars(first,end,value,hex?16:10);
    return e==std::errc{}&&p==end;
}
inline std::string trimText(const char* in){
    std::string s=in?in:"";
    auto a=s.find_first_not_of(" \t"),b=s.find_last_not_of(" \t");
    return a==s.npos?std::string{}:s.substr(a,b-a+1);
}
struct Features {
    bool splash=true,debug=false,zoom=true,cache=true,quick=true,preload=false,chatOpt=true;
    bool gameTxd=true,ivf=true,plate=false,fast=true;
    int level=2;
    std::string reload,quit;
    void apply(const Controls& c){
        splash=c.flag("General","UseCustomSplash",true);zoom=c.flag("General","MinimapZoom",true);
        quick=c.flag("General","QuickLoad",true);fast=c.flag("Enhancements","FastQuitting",true);
        cache=c.flag("Enhancements","CacheMonitoring",true);debug=c.flag("Internal","DebugLog");
        level=c.flag("Enhancements","GameOptimizations",true)?c.number("Enhancements","GameOptimizationAggressiveness",2,0,3):0;
        preload=c.flag("Enhancements","PreloadServerModels");
        gameTxd=c.flag("Enhancements","UseGameVehicleTxd",true);
        chatOpt=c.flag("Enhancements","ChatOptimization",true);
        ivf=c.flag("Fixes","IVFCarColorFix",true);plate=c.flag("LSRP","UseIDForPlate");
        reload=c.command("ReloadCommand","rld");quit=c.command("QuickQuitCommand","sq");
    }
};
}
