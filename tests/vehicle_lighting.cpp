#include <windows.h>
#include "visual.hpp"
#include <cassert>
#include <iostream>
#include <limits>

using namespace cars;

namespace {
std::map<RwFrame*,std::string> names;
std::set<RpAtomic*> configured;
std::vector<int> coefficients;
int clones;
RpAtomic copies[3];

void add(RpClump& c,RpAtomic& a){
    auto* h=&c.atomicList.link;
    auto* l=&a.inClumpLink;
    l->next=h;l->prev=h->prev;h->prev->next=l;h->prev=l;
    a.clump=&c;
}

// One opaque body, a semi-transparent wheel with three shared copies,
// and a low-detail mesh that must stay out of the normal render path.
void car(const char* body,const char* owner,bool valid,int triangles=1,int wheels=4){
    names.clear();configured.clear();coefficients.clear();clones=0;
    RwFrame base{},chassis{},mesh{},lod{},group{},axles[4]{};
    base.child=&chassis;chassis.object.parent=&base;
    chassis.child=&mesh;mesh.object.parent=&chassis;
    mesh.next=&lod;lod.object.parent=&chassis;
    names[&chassis]=owner;names[&mesh]=body;names[&lod]="chassis_vlo";
    group.object.parent=&base;group.next=base.child;base.child=&group;
    names[&group]="wheel_dummy";
    const char* ids[]={"wheel_rf_dummy","wheel_lf_dummy","wheel_rb_dummy","wheel_lb_dummy"};
    for(int i=0;i<wheels;++i){
        auto& f=axles[i];f.object.parent=&group;f.next=group.child;group.child=&f;names[&f]=ids[i];
    }
    RpClump c{};c.object.parent=&base;
    auto h=&c.atomicList.link;h->prev=h->next=h;
    RpMaterial paint{},rim{};paint.color={60,255,0,255};rim.color={48,52,65,160};
    RpMaterial* materials[]={&paint,&rim};
    RpGeometry g[2]{};
    for(int i=0;i<2;++i){
        g[i].numVertices=3;g[i].numTriangles=i?1:triangles;
        g[i].matList.materials=materials+i;g[i].matList.numMaterials=1;
    }
    RpAtomic shell{},tire{},low{};
    shell.object.object.parent=&mesh;tire.object.object.parent=&axles[0];low.object.object.parent=&lod;
    shell.geometry=low.geometry=g;tire.geometry=g+1;
    add(c,shell);add(c,tire);add(c,low);
    Visual model;model.clump=&c;
    model.lighting.setup=[](RpAtomic* a){assert(configured.insert(a).second);return a;};
    model.lighting.coefficient=[](RpMaterial* m,void* v){
        coefficients.push_back(int(uintptr_t(v)));return m;
    };
    assert(model.setup("car")==valid);
    if(!valid){assert(configured.empty()&&!clones);return;}
    assert(configured.size()==2&&!configured.contains(&low));
    assert(clones==3 && model.glass.size()==4 && model.mats.size()==2);
    for(auto& copy:copies)assert(frame(&copy)!=&group);
    assert(model.solid.size()==1 && model.translucent.size()==1);
    // Two cars sharing a replacement, in sunlight and in shadow.
    for(float v:{1.f,.25f,.25f,0.f,1.f,-1.f,std::numeric_limits<float>::quiet_NaN()})
        model.lighting.update(v,model.mats);
    assert((coefficients==std::vector<int>{400,400,100,100,0,0,400,400}));
    assert(paint.color.red==60&&paint.color.green==255&&paint.color.blue==0&&rim.color.alpha==160);
}
}
static void compareWheels(){
    RpGeometry a{},b{};RpMorphTarget m{},n{};
    RwV3d source[]={{0,-.4f,0},{0,.4f,0},{0,0,.4f}};
    RwV3d custom[3];std::memcpy(custom,source,sizeof source);
    m.verts=source;n.verts=custom;a.morphTarget=&m;b.morphTarget=&n;
    a.numVertices=b.numVertices=3;a.numTriangles=b.numTriangles=1;
    WheelMatch draw;
    assert(draw.matches(&a,&b)&&draw.matches(&a,&b));
    custom[1].y=.35f;
    assert(!WheelMatch{}.matches(&a,&b)); // another draw, same memory
    assert(!draw.matches(nullptr,&a));
    b.numVertices=0;assert(!draw.matches(&a,&b));
}
int main(){
    assert(damagePanel("bump_front_dummy")&&damagePanel("door_lr_dummy"));
    assert(!damagePanel("chassis_dummy")&&!damagePanel("exhaust_dummy"));
    RwFrame panel{};panel.modelling.pos.z=.01f;
    alignPanel(&panel);
    assert(panel.modelling.pos.z==0 && panel.modelling.right.x==1 && panel.modelling.up.y==1 && panel.modelling.at.z==1);
    compareWheels();
    rw.node=[](RwFrame* f){return names[f].data();};
    rw.env=[](RpAtomic* a,void*){assert(configured.contains(a));return a;};
    rw.RpClumpDestroyFn=[](RpClump*)->RwBool{return 1;};
    rw.RpAtomicCloneFn=[](RpAtomic* a){
        assert(configured.contains(a)&&clones<3);
        auto* copy=&copies[clones++];*copy=*a;return copy;
    };
    rw.RpAtomicSetFrameFn=[](RpAtomic* a,RwFrame* f){a->object.object.parent=f;return a;};
    rw.RpClumpAddAtomicFn=[](RpClump* c,RpAtomic* a){add(*c,*a);return c;};
    for(auto alias:{"chassis","chassis_hi","chassis_ok","body","BUDA"})car(alias,"chassis_dummy",true);
    car("body","door_rf_dummy",false);
    car("lightbar","chassis_dummy",false);
    car("buda","chassis_dummy",false,0);
    car("body","chassis_dummy",false,1,3);
    std::cout<<"OK body aliases, wheel materials, native pipeline ordering, per-car reflection strength\n";
}
