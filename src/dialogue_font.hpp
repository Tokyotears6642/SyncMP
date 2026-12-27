#pragma once
#include "../vendor/imgui/imgui.h"
#include <filesystem>
#include <fstream>
#include <vector>
#include <cstdint>

// Read only the subtitle section of the local PC dictionary. Never hook
// CFont, modify RenderWare dictionaries, or redistribute a player's fonts.
namespace subtitle {
namespace fs=std::filesystem;
inline fs::path gameDir(){
#ifdef SYNCMP_CAPTURE
    if(auto* dir=_wgetenv(L"SYNCMP_CAPTURE_GAME"))return dir;
#endif
    wchar_t path[MAX_PATH]{};
    DWORD n=GetModuleFileNameW(nullptr,path,MAX_PATH);
    if(!n||n>=MAX_PATH)return {};
    return fs::path(path).parent_path();
}
inline bool readFont(std::vector<uint8_t>& bytes){
    const auto root=gameDir();
    if(root.empty())return false;
    std::ifstream in(root/L"models"/L"fonts.txd",std::ios::binary|std::ios::ate);
    const auto size=in.tellg();
    if(size<144||size>16*1024*1024)return false;
    bytes.resize(static_cast<size_t>(size));
    in.seekg(0);
    return bool(in.read(reinterpret_cast<char*>(bytes.data()),bytes.size()));
}
inline const uint8_t* findGlyphs(const std::vector<uint8_t>& bytes){
    const auto word=[](const uint8_t* p){uint32_t u;memcpy(&u,p,4);return u;};
    if(bytes.size()<28||word(bytes.data())!=0x16)return nullptr;
    const size_t limit=std::min<size_t>(bytes.size()-12,word(bytes.data()+4))+12;
    for(size_t i=12;i+12<=limit;){
        const auto* chunk=bytes.data()+i;
        const size_t length=word(chunk+4);
        if(length>limit-i-12)return nullptr;
        if(word(chunk)==0x15 && length>=104+512*512 && word(chunk+12)==1){
            const auto* tex=chunk+24;
            const size_t len=word(chunk+16);
            if(len>=92+512*512 && len<=length-12 && word(tex)==9 &&
               !memcmp(tex+8,"font1",6) && !memcmp(tex+76,"DXT3",4) &&
               word(tex+80)==0x02000200 && word(tex+88)==512*512)
                return tex+92;
        }
        i+=12+length;
    }
    return nullptr;
}
inline bool attach(ImFontAtlas* atlas,ImFont* face){
    std::vector<uint8_t> bytes;
    if(!readFont(bytes))return false;
    auto* blocks=findGlyphs(bytes);
    if(!blocks)return false;
    // Each 4x4 DXT3 block begins with 16 four-bit alpha samples.
    auto alpha=[&](int x,int y)->uint8_t{
        const int k=(y%4)*4+x%4;
        const int pos=((y/4)*128+x/4)*16+k/2;
        return uint8_t(((blocks[pos] >> (4*(k%2)))&15)*17);
    };
    struct Glyph { ImWchar c; int x,y,w,h,top; };
    std::vector<Glyph> glyphs;
    constexpr wchar_t latin[]=L"ÀÁÂÃÆÇÈÉÊËÌÍÎÏÒÓÔÖÙÚÛÜßàáâãæçèéêëìíîïòóôöùúûüÑñ¿";
    static_assert(std::size(latin)==49);
    for(int i=1;i<144;i++){
        const ImWchar c=i<96?ImWchar(i+32):ImWchar(latin[i-96]);
        if(i<96 && !((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||strchr("!%&'()+,-./:;?=",c)))continue;
        const int x=(i%16)*32,y=(i/16)*40;
        int l=32,r=-1,t=40,b=-1;
        for(int v=0;v<40;++v)for(int u=0;u<32;++u)if(alpha(x+u,y+v)>16){
            l=std::min(l,u);r=std::max(r,u);t=std::min(t,v);b=std::max(b,v);
        }
        if(l<=r&&t<=b)glyphs.push_back({c,x+l,y+t,r-l+1,b-t+1,t});
    }
    if(glyphs.size()<100)return false;
    // A 32 px face retains the TXD's native pixels. ImGui scales it at draw time.
    std::vector<int> rects;
    for(auto& g:glyphs)rects.push_back(atlas->AddCustomRectFontGlyph(
        face,g.c,g.w,g.h,float(g.w)+2.4f,{.5f,float(g.top)-3.f}));
    unsigned char* pixels=nullptr;int w=0,h=0;
    atlas->GetTexDataAsAlpha8(&pixels,&w,&h);
    if(!pixels)return false;
    for(size_t i=0;i<glyphs.size();++i){
        const auto& g=glyphs[i];auto* rect=atlas->GetCustomRectByIndex(rects[i]);
        if(!rect->IsPacked())continue;
        for(int v=0;v<g.h;++v)for(int u=0;u<g.w;++u)
            pixels[(rect->Y+v)*w+rect->X+u]=uint8_t(std::min(255,(int(alpha(g.x+u,g.y+v))*15+6)/13));
    }
    return true;
}
} // namespace subtitle
