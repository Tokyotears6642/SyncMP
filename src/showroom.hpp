#pragma once
#include <d3d9.h>
#include <cmath>
#include <future>
#include "visual.hpp"
#include "menu.hpp"
#include "preview_txd.hpp"
// Isolated showroom. Read the loaded triangles, UVs and textures, never replace
// the gameplay camera, the D3D device state or the player's current outfit.
namespace showroom {
using namespace cars;
struct Tex {
    int w=0,h=0;
    std::vector<RwRGBA> pixels;
    void copy(RwRaster* r){
        if(!r || r->width<=0||r->height<=0||r->width>2048||r->height>2048)return;
        auto img=reinterpret_cast<decltype(&RwImageCreate)>(0x8026E0)(r->width,r->height,32);
        if(!img)return;
        auto guard=std::unique_ptr<RwImage,decltype(&RwImageDestroy)>(img,reinterpret_cast<decltype(&RwImageDestroy)>(0x802740));
        if(!reinterpret_cast<decltype(&RwImageAllocatePixels)>(0x8027A0)(img)||
           !reinterpret_cast<decltype(&RwImageSetFromRaster)>(0x804250)(img,r)||!img->cpPixels)return;
        w=img->width;h=img->height;
        pixels.resize(w*h);
        for(int i=0;i<h;i++)memcpy(pixels.data()+i*w,img->cpPixels+i*img->stride,w*4);
    }
    RwRGBA sample(float u,float v)const{
        if(!w||!std::isfinite(u)||!std::isfinite(v))return {255,255,255,255};
        return pixels[std::min(h-1,int((v-floorf(v))*h))*w+std::min(w-1,int((u-floorf(u))*w))];
    }
};
struct V {float x,y,z,u,v,light;};
struct Face {V v[3];Tex* tx;RwRGBA tint;};
inline RwV3d mul(RwV3d v,const RwMatrix& m,bool pos){
    return {m.right.x*v.x+m.up.x*v.y+m.at.x*v.z+(pos?m.pos.x:0),
            m.right.y*v.x+m.up.y*v.y+m.at.y*v.z+(pos?m.pos.y:0),
            m.right.z*v.x+m.up.z*v.y+m.at.z*v.z+(pos?m.pos.z:0)};
}
// Only GTA's four paint markers represent variable bodywork. White,
// bright decals and glass are literal colors, including their opacity.
inline RwRGBA vehicleTint(RwRGBA c){
    const auto rgb=(unsigned(c.red)<<16)|(unsigned(c.green)<<8)|c.blue;
    switch(rgb){
        case 0x3cff00: case 0xff00af: case 0x00ffff: case 0xff00ff:
            return {210,211,215,c.alpha};
        default: return c;
    }
}
struct Screen {
    static constexpr int N=512;
    using Source=txd::Source<Tex>;
    IDirect3DTexture9* target=nullptr;
    std::map<RwRaster*,Tex> maps;
    Source source;
    std::future<Source> pending;
    std::string loading;
    std::vector<Face> faces;
    std::vector<float> depth;
    std::string key;
    RwV3d center{};
    float size=1,lastYaw=-999,lastZoom=0,front=0;
    void clear(){
        ui::state.preview=nullptr;
        if(target)target->Release();target=nullptr;
        faces.clear();maps.clear();source={};key.clear();loading.clear();lastYaw=-999;
    }
    void build(RpClump* c,bool skinned,const fs::path& dff,const fs::path& txd){
        build(c,skinned,Source::load(dff,txd));
    }
    void build(RpClump* c,bool skinned,Source decoded,bool vehicle=false){
        source=std::move(decoded);
        front=skinned?180.f:0.f;
        // Some SA pedestrians are authored head towards +X in bind space.
        // Use a single basis for all body parts, including attached clothing.
        bool xUp=false;
        if(skinned){
            RwV3d lo{1e6f,1e6f,1e6f},hi{-1e6f,-1e6f,-1e6f};
            eachAtomic(c,[&](RpAtomic* a){
                auto g=a->geometry;
                if(!(a->object.object.flags&4)||!g||!g->morphTarget||!g->morphTarget->verts||
                   g->numVertices<1||g->numVertices>65535)return;
                for(int i=0;i<g->numVertices;++i){
                    auto p=g->morphTarget->verts[i];
                    if(!std::isfinite(p.x+p.y+p.z)||fabsf(p.x)+fabsf(p.y)+fabsf(p.z)>500)continue;
                    lo={std::min(p.x,lo.x),std::min(p.y,lo.y),std::min(p.z,lo.z)};
                    hi={std::max(p.x,hi.x),std::max(p.y,hi.y),std::max(p.z,hi.z)};
                }
            });
            xUp=hi.x-lo.x>1.15f*std::max(hi.z-lo.z,hi.y-lo.y);
        }
        RwV3d mn{1e6f,1e6f,1e6f},mx{-1e6f,-1e6f,-1e6f};
        // One wheel mesh may be instanced four times. Count the displayed
        // triangles, including clones, before allocating in the 32-bit client.
        constexpr size_t faceLimit=600000;
        size_t count=0;
        eachAtomic(c,[&](RpAtomic* a){
            auto g=a->geometry;
            if((a->object.object.flags&rpATOMICRENDER)&&g&&g->numTriangles>0&&g->numTriangles<=120000)
                count=std::min(faceLimit,count+size_t(g->numTriangles));
        });
        faces.reserve(count);
        size_t used=0;
        for(auto& [name,t]:source.maps)used+=t.pixels.size()*4;
        eachAtomic(c,[&](RpAtomic* a){
            auto g=a->geometry;
            if(!(a->object.object.flags&4)||!g||!g->triangles||!g->morphTarget||!g->morphTarget->verts||
                g->numVertices<1||g->numVertices>65535||g->numTriangles>120000||
                !g->matList.materials||g->matList.numMaterials<1||g->matList.numMaterials>65536)return;
            std::vector<Tex*> textures(g->matList.numMaterials);
            for(int i=0;i<g->matList.numMaterials;++i){
                auto m=g->matList.materials[i];if(!m)continue;
                auto t=m->texture;
                auto found=source.maps.end();
                if(t)found=source.maps.find(fold(std::string(t->name,strnlen(t->name,sizeof t->name))));
                if(found==source.maps.end()&&source.names.size()==textures.size())
                    found=source.maps.find(source.names[i]);
                if(found!=source.maps.end()){textures[i]=&found->second;continue;}
                // Common vehicle textures may come from the game's dictionary.
                if(t&&t->raster){
                    auto r=t->raster;auto [it,fresh]=maps.try_emplace(r);
                    if(fresh&&r->width>0&&r->height>0&&r->width<=2048&&r->height<=2048&&
                       used+size_t(r->width)*r->height*4<=32*1024*1024){
                        it->second.copy(r);used+=it->second.pixels.size()*4;
                    }
                    if(it->second.w)textures[i]=&it->second;
                }
            }
            for(int i=0;i<g->numTriangles&&faces.size()<faceLimit;++i){
                auto& tri=g->triangles[i];if(tri.matIndex>=g->matList.numMaterials)continue;
                auto* m=g->matList.materials[tri.matIndex];if(!m)continue;
                Face face{};face.tint=m->color;
                face.tx=textures[tri.matIndex];
                if(vehicle)face.tint=vehicleTint(face.tint);
                else if(!skinned&&(face.tint.green==255||face.tint.red==255&&face.tint.blue>=175))
                    face.tint={210,211,215,face.tint.alpha};
                bool ok=true;
                for(int j=0;j<3;j++){
                    int idx=tri.vertIndex[j];if(idx>=g->numVertices){ok=false;break;}
                    auto p=g->morphTarget->verts[idx];
                    auto n=g->morphTarget->normals?g->morphTarget->normals[idx]:RwV3d{0,-1,0};
                    if(xUp){p={-p.z,p.y,p.x};n={-n.z,n.y,n.x};}
                    if(!skinned)for(auto f=frame(a);f&&f!=root(c);f=parent(f)){
                        p=mul(p,f->modelling,true);n=mul(n,f->modelling,false);
                    }
                    if(!std::isfinite(p.x+p.y+p.z)||fabsf(p.x)+fabsf(p.y)+fabsf(p.z)>500){ok=false;break;}
                    RwTexCoords uv{};if(g->numTexCoordSets&&g->texCoords[0])uv=g->texCoords[0][idx];
                    face.v[j]={p.x,p.y,p.z,uv.u,uv.v,std::clamp(.86f+.22f*n.z-.13f*n.y-.09f*n.x,.5f,1.14f)};
                    mn={std::min(p.x,mn.x),std::min(p.y,mn.y),std::min(p.z,mn.z)};
                    mx={std::max(p.x,mx.x),std::max(p.y,mx.y),std::max(p.z,mx.z)};
                }
                if(ok)faces.push_back(face);
            }
        });
        center={(mx.x+mn.x)/2,(mx.y+mn.y)/2,(mx.z+mn.z)/2};
        size=std::max({mx.z-mn.z,mx.x-mn.x,mx.y-mn.y,.001f});
    }
    static DWORD blend(DWORD src,DWORD dst){
        unsigned a=(src>>24)*255,b=(dst>>24)*(255-(src>>24)),sum=a+b;
        auto ch=[&](int shift){return (a*((src>>shift)&255)+b*((dst>>shift)&255)+sum/2)/sum;};
        return D3DCOLOR_ARGB((sum+127)/255,ch(16),ch(8),ch(0));
    }
    void render(D3DLOCKED_RECT pixels,float yaw,float zoom,bool vehicle=false){
        struct Layer {float z;DWORD color;int next;};
        std::vector<int> heads(vehicle?N*N:0,-1);
        std::vector<Layer> layers;
        depth.assign(N*N,1e12f);
        yaw+=front;
        for(int i=0;i<N;i++)memset((char*)pixels.pBits+i*pixels.Pitch,0,N*4);
        const float cs=cosf(yaw*.01745329f),sn=sinf(yaw*.01745329f),s=N*.87f*zoom/size;
        for(auto& f:faces){
            auto project=[&](V v){
                float x=v.x-center.x,y=v.y-center.y,z=v.z-center.z;
                float d=y*cs+x*sn;
                v.x=N/2+s*(x*cs-y*sn);v.y=N/2-s*(.98f*z+.19f*d);v.z=.98f*d-.19f*z;return v;
            };
            auto a=project(f.v[0]), b=project(f.v[1]), c=project(f.v[2]);
            float det=(b.x-a.x)*(c.y-a.y)-(c.x-a.x)*(b.y-a.y);
            if(fabsf(det)<1e-5f)continue;
            int x0=std::max(0,(int)std::min({a.x,b.x,c.x})),x1=std::min(N-1,(int)std::max({a.x,b.x,c.x}));
            int y0=std::max(0,(int)std::min({a.y,b.y,c.y})),y1=std::min(N-1,(int)std::max({a.y,b.y,c.y}));
            for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){
                float j=((x-a.x)*(c.y-a.y)-(c.x-a.x)*(y-a.y))/det;
                float k=((b.x-a.x)*(y-a.y)-(x-a.x)*(b.y-a.y))/det;
                float i=1-j-k;if(i<-.0001f||j<-.0001f||k<-.0001f)continue;
                float z=i*a.z+j*b.z+k*c.z;
                int at=y*N+x;
                if(z>=depth[at])continue;
                auto px=f.tx?f.tx->sample(i*a.u+j*b.u+k*c.u,i*a.v+j*b.v+k*c.v):RwRGBA{255,255,255,255};
                int alpha=px.alpha*f.tint.alpha/255;if(alpha<(vehicle?1:65))continue;
                float l=(i*a.light+j*b.light+k*c.light)/255.f;
                auto ch=[&](float v){return std::clamp(int(l*v),0,255);};
                DWORD color=D3DCOLOR_ARGB(alpha,ch(px.red*f.tint.red),ch(px.green*f.tint.green),ch(px.blue*f.tint.blue));
                if(vehicle&&alpha<255){
                    // Order the glass fragments per pixel, from far to near. Keep
                    // coincident faces (including shared edges) from darkening twice.
                    // Keep at most eight nearest layers per pixel in the x86 client.
                    // Reuse the farthest slot instead of growing on coplanar mods.
                    int* link=&heads[at];
                    int count=0;
                    for(int i=*link;i>=0;i=layers[i].next)++count;
                    while(*link>=0&&layers[*link].z>z+1e-5f)link=&layers[*link].next;
                    if(*link>=0&&fabsf(layers[*link].z-z)<=1e-5f)continue;
                    if(count>=8){
                        if(link==&heads[at])continue;
                        int slot=heads[at];
                        if(link==&layers[slot].next){
                            layers[slot]={z,color,*link};
                        }else{
                            heads[at]=layers[slot].next;
                            layers[slot]={z,color,*link};*link=slot;
                        }
                        continue;
                    }
                    int next=*link;
                    *link=int(layers.size());
                    layers.push_back({z,color,next});
                }else{
                    depth[at]=z;
                    ((DWORD*)((char*)pixels.pBits+y*pixels.Pitch))[x]=color;
                }
            }
        }
        if(vehicle)for(int y=0;y<N;++y)for(int x=0;x<N;++x){
            int at=y*N+x;
            auto& dst=((DWORD*)((char*)pixels.pBits+y*pixels.Pitch))[x];
            for(int layer=heads[at];layer>=0;layer=layers[layer].next)
                if(layers[layer].z<depth[at])dst=blend(layers[layer].color,dst);
        }
    }
    void draw(const std::string& name,RpClump* clump,bool skin,bool vehicle,const fs::path& dff,const fs::path& txd){
        if(!clump){clear();return;}
        auto& u=ui::state;
        if(key!=name){
            // The worker owns only paths and pixels. Keep RenderWare on the game thread.
            if(pending.valid()){
                if(pending.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
                auto result=pending.get();
                if(loading==name){
                    clear();build(clump,skin,std::move(result),vehicle);key=name;
                }
            }
            if(key!=name){
                clear();loading=name;
                pending=std::async(std::launch::async,[dff,txd]{return Source::load(dff,txd);});
                return;
            }
        }
        if(faces.empty()||(u.yaw==lastYaw&&u.zoom==lastZoom))return;
        auto dev=reinterpret_cast<IDirect3DDevice9*(*)()>(0x7F9D50)();
        if(!dev)return;
        if(!target&&FAILED(dev->CreateTexture(N,N,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&target,nullptr)))return;
        IDirect3DSurface9 *stage=nullptr,*dst=nullptr;
        depth.resize(N*N);
        if(FAILED(dev->CreateOffscreenPlainSurface(N,N,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&stage,nullptr)))return;
        D3DLOCKED_RECT pixels{};
        if(SUCCEEDED(stage->LockRect(&pixels,nullptr,0))){
            render(pixels,u.yaw,u.zoom,vehicle);stage->UnlockRect();
            if(SUCCEEDED(target->GetSurfaceLevel(0,&dst))){
                if(SUCCEEDED(dev->UpdateSurface(stage,nullptr,dst,nullptr))){
                    lastYaw=u.yaw;lastZoom=u.zoom;u.preview=target;
                }
                dst->Release();
            }
        }
        stage->Release();
    }
};
}
