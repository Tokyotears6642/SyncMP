#include "updates.hpp"
#include <windows.h>
#include <winhttp.h>
#include <array>
#include <charconv>
#include <memory>
#include <string>
#include "../vendor/json/json.hpp"

namespace syncmp::updates {
namespace {
using Version = std::array<unsigned,3>;
constexpr size_t maxResponse = 256 * 1024;
bool parseVersion(std::string_view text,Version& out) {
    if(text.starts_with('v'))text.remove_prefix(1);
    for(size_t i=0;i<out.size();++i){
        const auto end=text.find('.');
        if((end==text.npos)!=(i+1==out.size()))return false;
        const auto part=text.substr(0,end);
        if(part.empty() || (part.size()>1 && part.front()=='0'))return false;
        auto last=part.data()+part.size();
        auto [next,ec]=std::from_chars(part.data(),last,out[i]);
        if(ec!=std::errc{} || next!=last)return false;
        if(end!=text.npos)text.remove_prefix(end+1);
    }
    return true;
}
using Http=std::unique_ptr<void,decltype(&WinHttpCloseHandle)>;
Http handle(HINTERNET h){return Http(h,&WinHttpCloseHandle);}
}

Status compareRelease(std::string_view json,std::string_view installed) noexcept {
    try {
        if(json.empty() || json.size()>maxResponse)return Status::unavailable;
        const auto release=nlohmann::json::parse(json,nullptr,false);
        if(!release.is_object() || release.at("draft")!=false || release.at("prerelease")!=false)
            return Status::unavailable;
        Version local{},remote{};
        if(!parseVersion(installed,local) ||
           !parseVersion(release.at("tag_name").get_ref<const std::string&>(),remote))
            return Status::unavailable;
        return remote>local ? Status::newer : Status::current;
    } catch(...) {return Status::unavailable;}
}

// One anonymous, read-only request. No account, server or library data leaves the game.
Status check() noexcept {
    constexpr auto fail=Status::unavailable;
    try {
        auto session=handle(WinHttpOpen(L"SyncMP",WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
            WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
        if(!session || !WinHttpSetTimeouts(session.get(),2500,3000,3000,3500))return fail;
        auto conn=handle(WinHttpConnect(session.get(),L"api.github.com",INTERNET_DEFAULT_HTTPS_PORT,0));
        if(!conn)return fail;
        auto req=handle(WinHttpOpenRequest(conn.get(),L"GET",L"/repos/Tokyotears6642/SyncMP/releases/latest",
            nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE));
        DWORD disable=WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION;
        if(!req || !WinHttpSetOption(req.get(),WINHTTP_OPTION_DISABLE_FEATURE,&disable,sizeof(disable)))return fail;
        if(!WinHttpSendRequest(req.get(),L"Accept: application/vnd.github+json\r\n",-1L,
              WINHTTP_NO_REQUEST_DATA,0,0,0) || !WinHttpReceiveResponse(req.get(),nullptr))return fail;
        DWORD status=0,size=sizeof(status);
        if(!WinHttpQueryHeaders(req.get(),WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
              WINHTTP_HEADER_NAME_BY_INDEX,&status,&size,WINHTTP_NO_HEADER_INDEX) || status!=200)return fail;
        std::string body;
        char chunk[8192];
        const auto deadline=GetTickCount64()+4500;
        while(GetTickCount64()<deadline){
            DWORD count=0;
            if(!WinHttpReadData(req.get(),chunk,sizeof(chunk),&count) || body.size()+count>maxResponse)return fail;
            if(!count)return compareRelease(body);
            body.append(chunk,count);
        }
    } catch(...) {}
    return fail;
}
}
