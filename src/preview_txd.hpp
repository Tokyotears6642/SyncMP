#pragma once
#include "visual.hpp"

// CPU copy for the library preview. Compressed D3D9 textures cannot always
// be read back through RwImageSetFromRaster. Never modify the live dictionary.
namespace showroom {
using namespace cars;
namespace txd {
inline std::string name(View bytes){
    auto n=std::min<size_t>(bytes.size(),32);
    if(!n)return {};
    auto p=reinterpret_cast<const char*>(bytes.data());
    return fold(std::string(p,strnlen(p,n)));
}
// All offsets are relative to the current chunk, including nested DFF chunks.
inline View next(View& data,unsigned type){
    while(data.size()>=12){
        auto id=word(data,0),len=word(data,4);
        data=data.subspan(12);
        if(len>data.size()){data={};break;}
        auto payload=data.first(len);
        data=data.subspan(len);
        if(id==type)return payload;
    }
    return {};
}
inline View child(View data,unsigned type){return next(data,type);}
inline RwRGBA rgb565(unsigned c){
    unsigned r=(c>>11)&31,g=(c>>5)&63,b=c&31;
    return {uint8_t((r<<3)|(r>>2)),uint8_t((g<<2)|(g>>4)),uint8_t((b<<3)|(b>>2)),255};
}
inline RwRGBA mix(RwRGBA a,RwRGBA b,int i,int j){
    auto ch=[=](int x,int y){return uint8_t((x*i+y*j)/(i+j));};
    return {ch(a.red,b.red),ch(a.green,b.green),ch(a.blue,b.blue),255};
}
struct Block {
    RwRGBA color[4]{};
    unsigned index;
    uint64_t alpha=0;
    uint8_t table[8]{};
    int kind;
    Block(View data,int k):kind(k){
        if(k!=1){
            std::memcpy(&alpha,data.data(),8);
            if(k==5){
                table[0]=data[0];table[1]=data[1];alpha>>=16;
                int n=table[0]>table[1]?7:5;
                for(int i=1;i<n;++i)table[i+1]=uint8_t(((n-i)*table[0]+i*table[1])/n);
                if(n==5){table[6]=0;table[7]=255;}
            }
            data=data.subspan(8);
        }
        auto pair=word(data,0),a=pair&65535,b=pair>>16;
        color[0]=rgb565(a);color[1]=rgb565(b);index=word(data,4);
        if(a>b||k!=1){
            color[2]=mix(color[0],color[1],2,1);color[3]=mix(color[0],color[1],1,2);
        }else color[2]=mix(color[0],color[1],1,1); // fourth entry is transparent
    }
    RwRGBA at(int i)const{
        auto p=color[(index>>(2*i))&3];
        if(kind==3)p.alpha=uint8_t(((alpha>>(4*i))&15)*17);
        if(kind==5)p.alpha=table[(alpha>>(3*i))&7];
        return p;
    }
};
// Decode only the top mip, sampling directly into the limited preview size.
// Do not allocate a full-resolution intermediate for large vehicle skins.
template<class Texture> bool decode(View data,Texture& out,int limit){
    if(data.size()<92 || word(data,0)!=9 || (word(data,72)&0x6000) || !data[85] || limit<1)return false;
    const auto dims=word(data,80),format=word(data,76),len=word(data,88);
    int w=dims&65535,h=dims>>16;
    if(!w||!h||w>8192||h>8192||len>data.size()-92)return false;
    int kind=format==0x31545844?1:format==0x33545844?3:format==0x35545844?5:0;
    int bytes=kind==1?8:16,cols=(w+3)/4;
    if(kind){if(len<unsigned(cols*((h+3)/4)*bytes))return false;}
    else if((format!=21&&format!=22)||len<unsigned(w*h*4))return false;
    data=data.subspan(92,len);
    int step=1;
    while(std::max(w,h)>limit*step)step*=2;
    out.w=(w+step-1)/step;out.h=(h+step-1)/step;
    out.pixels.resize(size_t(out.w)*out.h);
    if(!kind){
        for(int y=0;y<h;y+=step)for(int x=0;x<w;x+=step){
            auto p=data.data()+(y*w+x)*4;
            out.pixels[(y/step)*out.w+x/step]={p[2],p[1],p[0],format==21?p[3]:uint8_t(255)};
        }
    }else{
        int skip=std::max(4,step);
        for(int y=0;y<h;y+=skip)for(int x=0;x<w;x+=skip){
            Block block(data.subspan((y/4*cols+x/4)*bytes,bytes),kind);
            for(int j=0;j<4&&j+y<h;j+=step)for(int i=0;i<4&&i+x<w;i+=step)
                out.pixels[((y+j)/step)*out.w+(x+i)/step]=block.at(j*4+i);
        }
    }
    return true;
}
// Recover material names when the in-game loader has dropped a texture pointer.
// Restrict fallback to a single geometry, where material order is unambiguous.
inline std::vector<std::string> materials(View model){
    auto list=child(child(model,16),26);
    if(word(child(list,1),0)!=1)return {};
    auto data=child(child(list,15),8),refs=next(data,1);
    auto count=word(refs,0);
    if(!count||count>4096||refs.size()<4+4*count)return {};
    std::vector<std::string> result;
    for(unsigned i=0;i<count;i++){
        auto ref=word(refs,4+4*i);
        if(ref<i)result.push_back(result[ref]);
        else if(ref==0xffffffff)result.push_back(name(child(child(next(data,7),6),2)));
        else return {};
    }
    return result;
}
template<class Texture> struct Source {
    std::map<std::string,Texture> maps;
    std::vector<std::string> names;
    static Source load(const fs::path& dff,const fs::path& txd){
        Source result;
        if(!dff.empty())result.names=materials(read(dff,32));
        auto bytes=read(txd,64);
        if(!prepare(bytes,false))return result;
        View data=child(bytes,22);
        std::map<std::string,View> images;
        for(;;){
            auto native=next(data,21);
            if(native.empty())break;
            auto image=child(native,1);
            if(image.size()<92)continue;
            auto key=name(image.subspan(8,32));
            if(!key.empty())images.try_emplace(key,image);
        }
        int limit=1024;
        while(images.size()*limit*limit>8u*1024*1024)limit/=2;
        for(auto& [key,data]:images){
            Texture t;
            if(decode(data,t,limit))result.maps.emplace(key,std::move(t));
        }
        return result;
    }
};
}
}
