#pragma once
#include "../vendor/imgui/imgui.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>

// Optional user-owned background, kept outside the distributable ASI.
#include "dialogue_font.hpp"
namespace street {
constexpr ImU32 ink=IM_COL32(13,12,22,255);
constexpr ImU32 paper=IM_COL32(249,247,255,255);
constexpr ImU32 violet=IM_COL32(182,155,255,255);
constexpr ImU32 glint=IM_COL32(139,103,249,255);

struct Pen {
    ImDrawList* dl;
    ImVec2 origin;
    float sx,sy;
    ImVec2 pt(float x,float y)const{return {origin.x+sx*x,origin.y+sy*y};}
    void line(float x,float y,float u,float v,ImU32 color,float width=1)const{
        dl->AddLine(pt(x,y),pt(u,v),color,std::max(0.65f,sy*width));
    }
    void poly(ImU32 color,std::initializer_list<ImVec2> points)const{
        // ImGui's antialiased fill expects clockwise paths.
        std::array<ImVec2,40> out{};
        if(points.size()>out.size()||points.size()<3)return;
        int n=0;float area=0;
        ImVec2 prev=*(points.end()-1);
        for(auto p:points){
            area+=prev.x*p.y-p.x*prev.y;
            prev=p;out[n++]=pt(p.x,p.y);
        }
        if(area<0)std::reverse(out.begin(),out.begin()+n);
        dl->AddConcavePolyFilled(out.data(),n,color);
    }
};

// Tokyo Tears: two interlocking, chisel-cut T's in an enamel drop.
inline void mark(ImDrawList* dl,ImVec2 at,float height){
    Pen a{dl,at,height/64,height/64};
    auto drop=[&](float margin,float shift,ImU32 color){
        float w=24-margin,y=41;
        dl->PathLineTo(a.pt(28,1+shift+margin*1.6f));
        dl->PathBezierCubicCurveTo(a.pt(31,14+shift),a.pt(28+w,y-15+shift),a.pt(28+w,y+shift),14);
        dl->PathBezierCubicCurveTo(a.pt(28+w,y+w*1.21f+shift),a.pt(28-w,y+w*1.21f+shift),a.pt(28-w,y+shift),24);
        dl->PathBezierCubicCurveTo(a.pt(28-w,y-12+shift),a.pt(23,17+shift),a.pt(28,1+shift+margin*1.6f),14);
        dl->PathFillConvex(color);
    };
    drop(0,1,ink);drop(1.7f,0,violet);drop(3.6f,0,IM_COL32(46,34,84,255));
    a.poly(violet,{{13,36},{18,28},{31,26},{27,33},{25,33},{23,47},{18,43},{19,35}});
    a.poly(paper,{{28,35},{32,28},{40,27},{44,33},{37,34},{33,49},{27,54},{30,35}});
    a.poly(glint,{{25,23},{28,16},{31,22},{28,25}});
    a.line(14,44,17,49,violet,1.3f);a.line(17,49,22,52,violet,1.3f);
    a.poly(paper,{{45,9},{46.5f,15},{51,16},{46.5f,17.5f},{45,23},{44,17.5f},{39,16},{44,15}});
    a.poly(glint,{{10,17},{11,20},{14,21},{11,22},{10,25},{9,22},{6,21},{9,20}});
}

// The image shares the managed lifetime of ImGui's font atlas, including
// device loss, window changes and resets. It is uploaded once per device.
struct Scene {
    static constexpr int w=612,h=432;
    ImVec2 lo{},hi{};
    bool ready=false;
    int reserve(ImFontAtlas* atlas) {
        ready=false;
        atlas->TexDesiredWidth=1024;
        return atlas->AddCustomRectRegular(w,h);
    }
    void fill(ImFontAtlas* atlas,int index){
        auto root=subtitle::gameDir();
        if(root.empty())return;
        std::ifstream file(root/L"SyncMP/Settings/castillo.bgr",std::ios::binary|std::ios::ate);
        if(!file||file.tellg()!=w*h*3)return;
        std::vector<unsigned char> pixels(w*h*3);
        file.seekg(0);
        if(!file.read(reinterpret_cast<char*>(pixels.data()),pixels.size()))return;
        auto* src=pixels.data();
        unsigned char* rgba=nullptr;int width=0,height=0;
        atlas->GetTexDataAsRGBA32(&rgba,&width,&height);
        auto* rect=atlas->GetCustomRectByIndex(index);
        if(!rgba||!rect->IsPacked())return;
        for(int y=0;y<h;++y){
            auto* out=rgba+((rect->Y+y)*width+rect->X)*4;
            for(int x=0;x<w;++x,src+=3,out+=4){
                out[0]=src[2];out[1]=src[1];out[2]=src[0];out[3]=255;
            }
        }
        atlas->TexPixelsUseColors=true;
        lo={(rect->X+.5f)/width,(rect->Y+.5f)/height};
        hi={(rect->X+w-.5f)/width,(rect->Y+h-.5f)/height};
        ready=true;
    }
    void draw(ImDrawList* dl,ImVec2 a,ImVec2 b)const{
        if(!ready||a.x>=b.x||a.y>=b.y){dl->AddRectFilled(a,b,ink);return;}
        const float ratio=(b.x-a.x)/(b.y-a.y);
        const float du=(hi.x-lo.x)*std::max(0.f,1.f-ratio*h/w);
        const float dv=(hi.y-lo.y)*std::max(0.f,1.f-w/(ratio*h));
        // Cover, keeping the street under the model and the canyon above it.
        dl->AddImage(ImGui::GetIO().Fonts->TexID,a,b,{lo.x+du*.5f,lo.y+dv*.43f},
                     {hi.x-du*.5f,hi.y-dv*.57f},IM_COL32(231,229,252,255));
        const auto clear=IM_COL32(15,14,26,10), shade=IM_COL32(15,14,26,72);
        dl->AddRectFilledMultiColor(a,b,clear,clear,shade,shade);
    }
};
} // namespace street
