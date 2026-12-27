#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <vector>

namespace cars {
namespace fs=std::filesystem;
using Bytes=std::vector<uint8_t>;
using View=std::span<const uint8_t>;
using Models=std::map<std::string,int>;

inline std::string fold(std::string text) {
    for (char& c:text) {
        if(c>='A'&&c<='Z') c+=32;
        if(c==' ') c='_';
    }
    return text;
}
inline Models models(const fs::path& ide) {
    Models result;
    std::ifstream f(ide);
    for(std::string line;std::getline(f,line);){
        std::replace(line.begin(),line.end(),',',' ');
        std::istringstream s(line);
        int id; std::string name,txd,kind;
        if((s>>id>>name>>txd>>kind) && id>=400 && id<=611 && fold(kind)=="car") {
            result[fold(name)]=id;
            result[std::to_string(id)]=id;
        }
    }
    return result;
}

struct Key {
    int id;
    std::string nick;
    auto operator<=>(const Key&)const=default;
};
inline std::optional<Key> parse(std::string name,const Models& known){
    name=fold(name);
    for(auto i=name.find('_',1);i!=name.npos;i=name.find('_',i+1)){
        auto it=known.find(name.substr(i+1));
        if(it!=known.end() && i<=24) return Key{it->second,name.substr(0,i)};
    }
    return {};
}
struct Files {
    fs::path dff,txd;
    fs::file_time_type modelTime,textureTime;
    uintmax_t modelBytes,textureBytes;
    bool operator==(const Files&)const=default;
};
using Catalog=std::map<Key,Files>;
template<typename Warn> Catalog discover(const fs::path& base,const Models& known,Warn warn){
    Catalog found;
    for(auto dir:{base/"vehicles",base}){
        std::error_code ec;
        auto entries=fs::directory_iterator(dir,fs::directory_options::skip_permission_denied,ec);
        if(ec) continue;
        for(auto& ent:entries){
            const auto& f=ent.path();
            if(fold(f.extension().string())!=".dff" || !ent.is_regular_file(ec))continue;
            auto key=parse(f.stem().string(),known);
            if(!key)continue;
            auto t=f; t.replace_extension(".txd");
            if(!fs::is_regular_file(t,ec)){warn("Falta TXD para "+f.filename().string());continue;}
            if(found.contains(*key)){warn("Par repetido, se omite "+f.string());continue;}
            auto a=fs::last_write_time(f,ec);if(ec)continue;
            auto b=fs::last_write_time(t,ec);if(ec)continue;
            auto c=fs::file_size(f,ec);if(ec)continue;
            auto d=fs::file_size(t,ec);if(ec)continue;
            found.emplace(*key,Files{f,t,a,b,c,d});
        }
    }
    return found;
}
inline Bytes read(const fs::path& file,size_t maxMB){
    std::ifstream f(file,std::ios::ate|std::ios::binary);
    if(!f || f.tellg()<28 || f.tellg()>static_cast<std::streamoff>(maxMB<<20)) return {};
    Bytes data(static_cast<size_t>(f.tellg()));
    f.seekg(0);
    if(!f.read(reinterpret_cast<char*>(data.data()),data.size()))return {};
    return data;
}
inline uint32_t word(View bytes,size_t off){
    uint32_t value=0; if(off<=bytes.size() && bytes.size()-off>=4)std::memcpy(&value,bytes.data()+off,4);
    return value;
}
inline void put(Bytes& bytes,size_t off,uint32_t n){ std::memcpy(bytes.data()+off,&n,4); }
// Check envelopes before feeding trusted local PC assets to RenderWare.
// GTA car DFFs can include embedded collision. Leave physics to the base vehicle.
inline bool prepare(Bytes& b,bool model){
    if(b.size()<28 || word(b,0)!=(model?16u:22u) || word(b,4)>b.size()-12 || word(b,12)!=1)return false;
    b.resize(12+word(b,4));
    const auto count=word(b,24)&(model ? 0xffffffffu:0xffffu);
    if(!count || count>2048)return false;
    unsigned atoms=0,frames=0,geoms=0,tex=0;
    size_t p=12;
    while(p<b.size()){
        if(b.size()-p<12 || word(b,p+4)>b.size()-p-12)return false;
        auto type=word(b,p); size_t end=p+12+word(b,p+4);
        if(p==12 && end<28)return false;
        if(model && (type==14 || type==26)){
            if(end-p<28 || word(b,p+12)!=1 || word(b,p+16)>end-p-24)return false;
            auto n=word(b,p+24);if(!n||n>4096)return false;
            if(type==14){
                if(word(b,p+16)<4+56*n)return false;
                std::vector<unsigned> depth(n);
                for(unsigned i=0;i<n;++i){
                    for(unsigned k=0;k<12;++k){
                        float axis;
                        std::memcpy(&axis,b.data()+p+28+56*i+4*k,sizeof axis);
                        if(!std::isfinite(axis))return false;
                    }
                    auto parent=word(b,p+28+56*i+48);
                    if(i==0 ? parent!=0xffffffffu : parent>=i)return false;
                    if(i&&(depth[i]=depth[parent]+1)>256)return false;
                }
                frames=n;
            }else geoms=n;
        }
        if(model && type==20){
            if(end-p<40 || word(b,p+12)!=1 || word(b,p+24)>=frames || word(b,p+28)>=geoms)return false;
            ++atoms;
        }
        if(!model && type==21){
            if(end-p<116||word(b,p+12)!=1||word(b,p+16)<92||word(b,p+16)>end-p-24)return false;
            auto device=word(b,p+24);
            if(device!=8 && device!=9)return false;
            auto size=word(b,p+104),w=size&65535,h=size>>16;
            unsigned levels=b[p+109],palette=word(b,p+96)&0x6000;
            if(!w||!h||w>8192||h>8192||!levels||levels>14)return false;
            auto limit=p+24+word(b,p+16);
            size_t pos=p+112+(palette==0x2000?1024:palette==0x4000?128:0);
            for(unsigned i=0;i<levels;++i){
                if(pos+4>limit)return false;
                auto bytes=word(b,pos);pos+=4;
                if(!bytes||bytes>limit-pos)return false;
                pos+=bytes;
            }
            ++tex;
        }
        if(model && type==3) {
            size_t q=p+12;
            while(q<end){
                if(end-q<12 || word(b,q+4)>end-q-12)return false;
                const size_t len=12+word(b,q+4);
                if(word(b,q)==0x0253f2fa){
                    b.erase(b.begin()+q,b.begin()+q+len);
                    end-=len; put(b,p+4,end-p-12); put(b,4,b.size()-12);
                }else q+=len;
            }
        }
        p=end;
    }
    return model ? (frames && geoms && atoms==count) : tex==count;
}

// A swap lives only between the before/after callbacks of one CEntity::Render.
template<class Clump> struct Draw {
    Clump** slot=nullptr;
    Clump* original=nullptr;
    bool begin(Clump*& current,Clump* visual){
        if(slot||!current||!visual)return false;
        slot=&current;original=current;current=visual;return true;
    }
    void end(){if(slot)*slot=original;slot=nullptr;original=nullptr;}
};
}

