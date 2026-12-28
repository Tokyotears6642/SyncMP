#include "updates.hpp"
#include "chatline.hpp"
#include <cassert>
#include <iostream>

using namespace syncmp;
using namespace syncmp::updates;
int main(int argc,char** argv) {
    if(argc==2 && std::string_view(argv[1])=="--online"){
        const auto status=check();
        std::cout<<message(status)<<"\n";
        return status==Status::unavailable?1:0;
    }
    auto compare=[](std::string tag,std::string local="1.4.0"){
        return compareRelease(R"({"draft":false,"prerelease":false,"tag_name":")"+tag+R"("})",local);
    };
    assert(compare("v1.4.0")==Status::current && compare("1.3.9")==Status::current);
    assert(compare("v1.4.1")==Status::newer && compare("1.10.0")==Status::newer);
    assert(compare("v1.4.3","1.4.2")==Status::newer && compare("v1.4.5",SYNCMP_VERSION)==Status::current);
    assert(compare("v2.0.0","1.20.10")==Status::newer);
    for(auto tag:{"","1.4","v1.04.1","v1.4.0-beta","v2.0.0.0","v-2.0.0","v9999999999999.2.1"})
        assert(compare(tag)==Status::unavailable);
    for(auto json:{"","null","{}","[]","{\"message\":\"rate limit\"}",
        R"({"draft":false,"prerelease":true,"tag_name":"v2.0.0"})",
        R"({"draft":true,"prerelease":false,"tag_name":"v2.0.0"})",
        R"({"draft":false,"prerelease":false,"tag_name":3})"})
        assert(compareRelease(json)==Status::unavailable);
    assert(compareRelease(std::string(262145,' '))==Status::unavailable);
    const auto intro=chatLine(welcome,true);
    assert(intro.starts_with("{69C2FF}[SYNCMP versi\xF3n " SYNCMP_VERSION "]{FFBAA1} "));
    assert(intro.ends_with("https://discord.gg/UA5NXUMsGR"));
    assert(chatLine(message(Status::current))=="{69C2FF}[SYNCMP]{FFBAA1} \xFAltima versi\xF3n instalada.");
    assert(chatLine(message(Status::newer))=="{69C2FF}[SYNCMP]{FFBAA1} Nueva versi\xF3n disponible. Consulta el discord o el github.");
    assert(chatLine(std::string(260,'X')).size()==144);
    std::cout<<"OK versions, unavailable/offline, SA-MP tags and Discord\n";
}
