#include "showroom.hpp"
#include <cassert>
#include <iostream>

using namespace showroom;

// Keep the projected triangle fixed while varying the depth of each vertex.
static V vertex(float x,float y,float depth){
    constexpr float norm=.98f*.98f+.19f*.19f;
    return {x,(.19f*y+.98f*depth)/norm,(.98f*y-.19f*depth)/norm,0,0,1.02f};
}
static Face triangle(RwRGBA color,float left,float right,float top,Tex* tx=nullptr){
    return {{vertex(-.8f,-.6f,left),vertex(.8f,-.6f,right),vertex(0,.8f,top)},tx,color};
}
static Face plane(RwRGBA color,float depth,Tex* tx=nullptr){
    return triangle(color,depth,depth,depth,tx);
}

struct Scene {
    static constexpr int stride=Screen::N+3;
    Screen screen;
    std::vector<DWORD> pixels=std::vector<DWORD>(stride*Screen::N,0x12345678);
    void render(std::initializer_list<Face> faces,bool vehicle=true){
        screen.faces=faces;
        screen.size=2;
        screen.render({stride*4,pixels.data()},0,1,vehicle);
        assert(pixels[stride-1]==0x12345678);
        assert(pixels.front()==0);
    }
    DWORD at(int dx=0)const{return pixels[Screen::N/2*stride+Screen::N/2+dx];}
};

int main(){
    for(RwRGBA c:{RwRGBA{255,255,255,255},RwRGBA{31,255,36,80},RwRGBA{255,103,214,128}}){
        auto tint=vehicleTint(c);
        assert(tint.red==c.red&&tint.green==c.green&&tint.blue==c.blue&&tint.alpha==c.alpha);
    }
    for(RwRGBA c:{RwRGBA{60,255,0,255},RwRGBA{255,0,175,80},RwRGBA{0,255,255,160},RwRGBA{255,0,255,255}}){
        auto tint=vehicleTint(c);
        assert(tint.red==210&&tint.green==211&&tint.blue==215&&tint.alpha==c.alpha);
    }
    Scene scene;
    const auto interior=plane({255,0,0,255},.6f);
    const auto window=plane({0,0,255,128},-.6f);
    const auto innerWindow=plane({0,255,0,128},0);
    const auto body=plane({255,255,0,255},-.8f);
    scene.render({window,interior});
    assert(scene.at()==0xff7f0080);
    scene.render({interior,window});
    assert(scene.at()==0xff7f0080);
    scene.render({window,interior,body});
    assert(scene.at()==0xffffff00);
    scene.render({window,interior,innerWindow});
    assert(scene.at()==0xff3f4080);
    scene.render({innerWindow,window,interior});
    assert(scene.at()==0xff3f4080);
    scene.render({window,window,interior});
    assert(scene.at()==0xff7f0080);
    // Retain the nearest eight layers regardless of submission order.
    scene.screen.faces.clear();
    for(int i=0;i<12;++i)
        scene.screen.faces.push_back(plane(i<4?RwRGBA{255,0,0,128}:RwRGBA{0,0,255,128},.9f-i*.1f));
    scene.screen.render({Scene::stride*4,scene.pixels.data()},0,1,true);
    auto layered=scene.at();assert((layered&0xffffff)==255);
    std::reverse(scene.screen.faces.begin(),scene.screen.faces.end());
    scene.screen.render({Scene::stride*4,scene.pixels.data()},0,1,true);
    assert(scene.at()==layered);

    // Intersecting translucent surfaces change order across a single triangle.
    const auto crossBlue=triangle({0,0,255,128},-.6f,.2f,-.2f);
    const auto crossGreen=triangle({0,255,0,128},.2f,-.6f,-.2f);
    scene.render({crossBlue,crossGreen,interior});
    assert(scene.at(-35)==0xff3f4080 && scene.at(35)==0xff3f8040);
    scene.render({interior,crossGreen,crossBlue});
    assert(scene.at(-35)==0xff3f4080 && scene.at(35)==0xff3f8040);

    // Texture and material alpha are combined, including low-alpha glass.
    Tex texture;
    texture.w=texture.h=1;texture.pixels={{255,255,255,128}};
    auto lightGlass=plane({0,0,255,128},-.6f,&texture);
    scene.render({lightGlass,interior});
    assert(scene.at()==0xffbf0040);
    scene.render({lightGlass});
    assert(scene.at()==0x400000ff);
    texture.pixels[0].alpha=0;
    scene.render({lightGlass,interior});
    assert(scene.at()==0xffff0000);

    // The previous depth and alpha-test behavior still applies to skins.
    scene.render({window,interior},false);
    assert(scene.at()==0x800000ff);
    texture.pixels[0].alpha=128;
    scene.render({lightGlass,interior},false);
    assert(scene.at()==0xffff0000);
    // A detailed body followed by four wheel instances used to lose its
    // last wheel. The fixture uses synthetic triangles, no game files.
    RpClump c{};RwFrame root{};c.object.parent=&root;
    RpAtomic atoms[5]{};RpGeometry g{};RpMorphTarget morph{};
    RwV3d vertices[]={{0,0,0},{1,0,0},{0,1,0}};
    std::vector<RpTriangle> triangles(93500);
    for(auto& t:triangles){t.vertIndex[1]=1;t.vertIndex[2]=2;}
    RpMaterial mat{};mat.color={255,255,255,255};auto material=&mat;
    g.matList.materials=&material;g.matList.numMaterials=1;
    g.triangles=triangles.data();g.numTriangles=int(triangles.size());g.numVertices=3;
    morph.verts=vertices;g.morphTarget=&morph;
    auto head=&c.atomicList.link;head->next=head->prev=head;
    for(auto& a:atoms){
        auto link=&a.inClumpLink;
        link->prev=head->prev;link->next=head;head->prev->next=link;head->prev=link;
        a.geometry=&g;a.object.object.parent=&root;visible(&a,true);
    }
    scene.screen.clear();
    scene.screen.build(&c,false,Screen::Source{},true);
    assert(scene.screen.faces.size()==5*triangles.size());
    assert(scene.screen.faces.front().tint.red==255);
    std::cout<<"OK vehicle glass, per-pixel depth, alpha composition, 467500 faces, unchanged skin preview\n";
}
