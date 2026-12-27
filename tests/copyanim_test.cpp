#include "copyanim.hpp"
#include <cassert>
#include <iostream>
#include <limits>

using namespace syncmp::copyanim;
int main(){
    assert(parse(" ")==nearest&&parse(" 0 ")==0&&parse("1003")==1003);
    for(auto bad:{"-1","1004","1 2","1x","9999999999999999","+2"})assert(parse(bad)==invalid);
    int prev=0;
    for(auto g:gestures){assert(g.id>prev&&lookup(g.id));prev=g.id;}
    assert(lookup(945)&&std::string_view(lookup(945)->name)=="wave_loop");
    assert(lookup(1238)&&lookup(412)&&lookup(1464));
    assert(!lookup(0)&&!lookup(545)&&!lookup(1120)&&!lookup(1183)&&!lookup(1185));
    Sample me{0,1189,1,0,0,0,true},other{9,945,1,9,12,0,true};
    Pick p;
    p.consider(me,me,nearest,false);
    p.consider(me,other,10,false);
    other.z=0.1f;p.consider(me,other,9,false);
    other.z=0;other.area=2;p.consider(me,other,nearest,false);
    other.area=1;other.valid=false;p.consider(me,other,nearest,false);
    assert(!p.target.valid);
    other.valid=true;p.consider(me,other,nearest,false);
    assert(p.target.player==9&&p.best==225.0f);
    other.player=8;other.x=2;p.consider(me,other,nearest,false);
    assert(p.target.player==8);
    other.x=std::numeric_limits<float>::quiet_NaN();p.consider(me,other,nearest,false);
    assert(std::isfinite(p.best));
    p.consider(me,me,0,true);assert(p.target.player==0);
    Playback session;
    session.begin({lookup(945),true},1189,3000);
    assert(!session.owns(1189,3050)&&session.active);
    assert(session.owns(945,3200));
    assert(!session.owns(412,3300)&&!session.active);
    assert(session.last.gesture->id==945&&session.last.loop);
    session.begin(session.last,1189,4000);
    assert(!session.owns(1189,5400)&&!session.active);
    session={};assert(!session.last.gesture);
    std::cout<<"OK CopyAnim: "<<std::size(gestures)<<" gestures, 15m, IDs, cancel, replay and session reset\n";
}
