#include <windows.h>
#include "vehicle_draw.hpp"
#include <cassert>
#include <iostream>

using namespace cars;
static RpGeometry geometry{};
static RpMaterial window{},seat{};
static RpAtomic base{},nativeWheel{},kit{},hidden{},donorWheel{},pane{};
static RwUInt32 states[128]{};
static int bodyDraws,windowDraws;
static bool on(RpAtomic& a){return (a.object.object.flags&rpATOMICRENDER)!=0;}
static void attach(RpClump& c,RpAtomic& a,RwFrame* f){
    a.clump=&c;a.geometry=&geometry;a.object.object.parent=f;
    auto h=&c.atomicList.link,p=&a.inClumpLink;
    p->next=h;p->prev=h->prev;h->prev->next=p;h->prev=p;
    visible(&a,true);
}
static RwMatrix axes(float k){
    RwMatrix m{};m.right.x=k;m.up.z=k;m.at.y=-k;return m;
}
int main(){
    rw.RpClumpDestroyFn=[](RpClump*)->RwBool{return 1;};
    rw.flags=[](RpAtomic* a){return a==&kit?0x800:1;};
    rw.modelId=[](RpAtomic* a){return a==&nativeWheel?1073:-1;};
    RwFrame rootFrame{},tireFrame{},tunedFrame{},replacement{};
    tireFrame.object.parent=&rootFrame;tunedFrame.object.parent=&tireFrame;
    RpClump live{},custom{};live.object.parent=&rootFrame;
    live.atomicList.link.prev=live.atomicList.link.next=&live.atomicList.link;
    attach(live,base,&rootFrame);attach(live,nativeWheel,&tunedFrame);
    attach(live,kit,&rootFrame);attach(live,hidden,&rootFrame);visible(&hidden,false);
    Visual model;model.clump=&custom;
    auto& p=model.parts.emplace_back(Part{"wheel_rf_dummy",&replacement,axes(1),true});
    p.src=&tireFrame;p.objects.emplace_back(&donorWheel,0);visible(&donorWheel,true);
    VehicleDraw draw;
    assert(draw.begin(&live,model)&&!draw.begin(&live,model));
    assert(!on(base)&&!on(hidden)&&on(nativeWheel)&&on(kit)&&!on(donorWheel));
    assert(nativeWheel.clump==&live && frame(&nativeWheel)==&tunedFrame && parent(&tunedFrame)==&tireFrame);
    draw.end(&live);
    assert(on(base)&&on(nativeWheel)&&on(kit)&&!on(hidden)&&!draw.original&&draw.hidden.empty());
    // Removing a component mid-pass must not dereference it on restore.
    assert(draw.begin(&live,model));
    auto link=&base.inClumpLink;link->prev->next=link->next;link->next->prev=link->prev;
    draw.end(&live);assert(!on(base)&&!on(hidden)&&on(nativeWheel)&&on(kit));
    assert(!draw.begin(&live,model));
    model.texturesOnly=true;assert(!draw.begin(&live,model));model.texturesOnly=false;
    RwV3d points[]={{0,-.35f,0},{0,.35f,0},{0,0,-.35f},{0,0,.35f}};
    RpMorphTarget mt{};mt.verts=points;geometry.morphTarget=&mt;geometry.numVertices=4;
    p.diameter=wheelDiameter(&geometry);
    assert(p.diameter==.7f);
    replacement.modelling=axes(.7f);p.scaleWheel({.7f,.8f});
    assert(std::abs(replacement.modelling.up.z-1.f)<.0001f && replacement.modelling.at.y<0);
    p.name="wheel_lb_dummy";replacement.modelling=axes(1.f);p.scaleWheel({.7f,.8f});
    assert(std::abs(replacement.modelling.up.z*p.diameter-.8f)<.0001f);
    for(int i=0;i<50;++i)p.scaleWheel({.7f,.8f});
    assert(std::abs(replacement.modelling.up.z*p.diameter-.8f)<.0001f);
    p.scaleWheel({0,0});assert(std::isfinite(replacement.modelling.up.z));
    model.previewPose();assert(replacement.modelling.right.x<0&&on(donorWheel));
    model.reset();assert(p.src==nullptr);
    // A single atomic includes both an opaque seat and a partially tinted window.
    seat.color.alpha=255;window.color.alpha=102;
    visible(&pane,true);
    model.solid={&seat};model.translucent={&window};model.glass={&pane};
    states[rwRENDERSTATEALPHATESTFUNCTION]=rwALPHATESTFUNCTIONGREATEREQUAL;
    states[rwRENDERSTATEALPHATESTFUNCTIONREF]=100;states[rwRENDERSTATEZWRITEENABLE]=1;
    RwDevice d{};
    d.fpRenderStateGet=[](RwRenderState k,void* out)->RwBool{*static_cast<RwUInt32*>(out)=states[k];return 1;};
    d.fpRenderStateSet=[](RwRenderState k,void* in)->RwBool{states[k]=uintptr_t(in);return 1;};
    rw.RpClumpRenderFn=[](RpClump* c){
        ++bodyDraws;assert(seat.color.alpha==255 && window.color.alpha==0);
        assert(states[rwRENDERSTATEZWRITEENABLE] && states[rwRENDERSTATEALPHATESTFUNCTIONREF]==100);
        return c;
    };
    pane.renderCallBack=[](RpAtomic* a){
        ++windowDraws;assert(seat.color.alpha==0 && window.color.alpha==102);
        assert(states[rwRENDERSTATEZWRITEENABLE]==0 && states[rwRENDERSTATEALPHATESTFUNCTIONREF]==0);
        return a;
    };
    VehiclePass pass;
    for(int i=0;i<2000;i++){
        visible(&pane,i%2==0);pass.render(model,&d);
        assert(seat.color.alpha==255&&window.color.alpha==102&&pass.saved.empty());
        assert(states[rwRENDERSTATEALPHATESTFUNCTION]==rwALPHATESTFUNCTIONGREATEREQUAL &&
            states[rwRENDERSTATEALPHATESTFUNCTIONREF]==100 && states[rwRENDERSTATEZWRITEENABLE]==1);
    }
    assert(bodyDraws==2000&&windowDraws==1000);
    rw.RpClumpRenderFn=[](RpClump* c){++bodyDraws;assert(window.color.alpha==102);return c;};
    pass.render(model,nullptr);states[rwRENDERSTATEZWRITEENABLE]=0;pass.render(model,&d);
    assert(bodyDraws==2002&&windowDraws==1000&&states[rwRENDERSTATEZWRITEENABLE]==0);
    // If a rendering plugin rejects the second pass, the fallback sees
    // the original states and draws the glass too.
    states[rwRENDERSTATEZWRITEENABLE]=1;
    d.fpRenderStateSet=[](RwRenderState k,void* in)->RwBool{
        if(k==rwRENDERSTATEALPHATESTFUNCTIONREF && !in)return 0;
        states[k]=uintptr_t(in);return 1;
    };
    rw.RpClumpRenderFn=[](RpClump* c){
        ++bodyDraws;
        if(bodyDraws==2003)assert(window.color.alpha==0);
        else assert(window.color.alpha==102 && states[rwRENDERSTATEZWRITEENABLE]==1 &&
            states[rwRENDERSTATEALPHATESTFUNCTIONREF]==100 &&
            states[rwRENDERSTATEALPHATESTFUNCTION]==rwALPHATESTFUNCTIONGREATEREQUAL);
        return c;
    };
    pass.render(model,&d);
    assert(bodyDraws==2004 && windowDraws==1000 && pass.saved.empty());
    std::cout<<"OK: 2000 passes, mixed materials, tuned wheels, detached components, stock state and fallback\n";
}
