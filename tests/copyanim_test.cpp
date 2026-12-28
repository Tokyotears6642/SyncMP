#include "copyanim.hpp"
#include "animation_search.hpp"
#include <array>
#include <cassert>
#include <iostream>
#include <limits>

using namespace syncmp::copyanim;
int main(){
    assert(parse(" ")==nearest&&parse(" 0 ")==0&&parse("1003")==1003);
    for(auto bad:{"-1","1004","1 2","1x","9999999999999999","+2"})assert(parse(bad)==invalid);
    int prev=0;
    for(int id:defaults){assert(id>prev&&lookup(id));prev=id;}
    assert(std::size(defaults)==611);
    int usable=0,objects=0;
    for(auto& g:catalog){
        assert(identify(g.id)==&g&&*g.name&&*g.lib);
        if(g.kind==Kind::object){assert(!lookup(g.id));++objects;}
        if(g.id<=1812){
            Sample t{5,g.id,1,0,0,0,true,false,Issue::none};
            assert(classify(t)!=Issue::unknown);
            if(!lookup(g.id)){
                auto msg=explain({t,classify(t)});
                assert(msg.find(g.name)!=msg.npos&&msg.find(g.lib)!=msg.npos);
            }else ++usable;
        }else if(g.kind==Kind::adult){
            Sample t{5,g.id,1,0,0,0,true,false,Issue::none};
            assert(lookup(g.id)&&classify(t)==Issue::unknown);
            t.derived=true;assert(classify(t)==Issue::none);
        }else assert(g.kind==Kind::cinematic&&!lookup(g.id));
    }
    assert(usable==611&&objects==90&&!lookup(1607)&&!lookup(1612));
    for(auto a:actions){
        Sample t{5,1189,1,0,0,0,true,false,Issue::none,a.code};
        resolveSpecial(t);
        if(a.pose)assert(t.anim==a.pose&&classify(t)==Issue::none);
        else if(a.code)assert(classify(t)==Issue::action);
    }
    assert(equivalent(6,1719)==1719&&equivalent(6,1800)==1745&&!equivalent(24,945));
    assert(!special(9)&&!special(255)&&!special(-1));
    assert(parseCatalog(" 2001 ")==2001&&!parseCatalog("1813")&&!parseCatalog("2 5"));
    assert(parseCatalog("3974")==3974&&!parseCatalog("3975"));
    assert(rules.apply("-945")&&!lookup(945)&&rules.apply("+945")&&lookup(945));
    assert(!rules.apply("+1607")&&!rules.apply("+545")&&!rules.apply("+3004"));
    assert(!rules.apply("+-2")&&!rules.apply("-0")&&!rules.apply("+2x"));
    assert(!lookup(926)&&rules.apply("+926")&&lookup(926));rules={};
    Browser list;list.init();list.init();assert(list.rows.size()==2845);
    list.filter("",Native,"");assert(list.results.size()==1812);
    list.filter("945",All,"");assert(list.results.size()==1&&list.rows[list.results.front()].key==945);
    list.filter("1",All,"");assert(list.results.size()==2);
    list.filter("saludar",Available,"ON_LOOKERS");assert(list.results.size()==1);
    list.filter("dance_g1",All,"GFUNK");assert(!list.results.empty());
    list.filter("",Specials,"");assert(list.results.size()==19);
    list.filter("",Cinema,"");assert(list.results.size()==974);
    list.filter("",Objects,"");assert(list.results.size()==90);
    list.filter("",Adults,"BLOWJOBZ");assert(list.results.size()==18);
    list.filter("",Adults,"SNM");assert(list.results.size()==22);
    list.favorites={945,-11,3004};list.filter("",Favorites,"");assert(list.results.size()==3);
    assert(lookup(945)&&std::string_view(lookup(945)->name)=="wave_loop");
    assert(lookup(1238)&&lookup(412)&&lookup(1464));
    assert(!lookup(0)&&!lookup(545)&&!lookup(1120)&&!lookup(1183)&&!lookup(1185));
    assert(lookup(839)&&lookup(1215)&&lookup(1301)&&lookup(1490)&&lookup(1812));
    assert(std::string_view(lookup(1713)->lib)=="WOP"&&std::string_view(lookup(1746)->lib)=="GFUNK");
    assert(!lookup(1813)&&!lookup(65535)&&canStart(65535));
    Sample me{403,1189,1,0,0,0,true,false,Issue::none};
    std::array<Sample,maxId+1> slots{};
    for(int id=0;id<=maxId;++id)slots[id]={id,1189,1,1,0,0,true,false,Issue::none};
    int reads=0;
    auto read=[&](int id,Sample* s,const Sample* viewer){
        assert(id>=0&&id<=maxId&&id!=me.player&&viewer==&me);
        ++reads;*s=slots[id];
    };
    auto query=[&](int id,bool info=false){reads=0;return selectTarget(me,id,info,read);};
    slots[1].valid=false;slots[1].issue=Issue::unloaded;
    slots[2].issue=Issue::timeout;
    slots[3].issue=Issue::action;
    slots[4].issue=Issue::onFoot;
    slots[5].issue=Issue::moving;
    slots[6].valid=false;slots[6].issue=Issue::offline;
    slots[7].x=std::numeric_limits<float>::quiet_NaN();
    slots[8].area=2;
    slots[9].anim=1900;
    slots[10].anim=0;
    slots[11].anim=65535;
    auto& target=slots[1003];target={1003,945,1,9,12,0,true,true,Issue::none};
    assert(query(me.player).issue==Issue::self&&reads==0);
    assert(query(me.player,true).issue==Issue::neutral&&reads==0);
    assert(query(0).issue==Issue::neutral&&reads==1);
    assert(query(1).issue==Issue::unloaded&&query(2).issue==Issue::timeout);
    assert(query(3).issue==Issue::action&&query(4).issue==Issue::onFoot);
    assert(query(5).issue==Issue::moving&&query(6).issue==Issue::offline);
    assert(query(7).issue==Issue::position&&query(8).issue==Issue::area);
    assert(query(9).issue==Issue::unknown&&reads==1);
    auto message=explain(query(9));
    assert(message.find("Jugador 9")!=std::string::npos&&message.find("1900 no reconocida")!=std::string::npos);
    assert(message.find("15") == std::string::npos);
    assert(query(10).issue==Issue::missing&&query(11).issue==Issue::missing);
    assert(query(1003).issue==Issue::none&&reads==1);
    auto selected=query(nearest);
    assert(reads==1003&&selected.target.player==1003&&selected.target.loop);
    assert(query(nearest,true).target.player==0);
    slots[0].anim=839;
    assert(query(1003).target.player==1003&&reads==1);
    assert(query(nearest).target.player==0);
    slots[0].anim=1189;
    target.z=0.1f;
    assert(query(1003).issue==Issue::outOfRange&&query(nearest).issue==Issue::neutral);
    target.z=0;target.x=0;target.y=0;target.anim=0;
    assert(query(nearest).issue==Issue::missing);
    assert(needsVisible(me,target)&&needsVisible(me,slots[0]));
    assert(!needsVisible(me,slots[3])&&!needsVisible(me,slots[8])&&!needsVisible(me,slots[9]));
    target.anim=1746;assert(!needsVisible(me,target));
    Visible v;
    v.consider(1,-1,2,[]{return 945;});
    v.consider(.49f,0,2,[]{return 945;});
    v.consider(1,0,2,[]{return 0;});
    assert(!v.id);
    v.consider(.8f,1,0,[]{return 839;});
    v.consider(.6f,1,2,[]{return 945;});
    assert(v.id==839&&!v.loop);
    v.consider(1,0,2,[]{return 1746;});
    assert(v.id==1746&&v.loop);
    Visible layers;
    layers.consider(1,0,0,[]{return 826;});
    layers.consider(.7f,0,2,[]{return 945;});
    layers.consider(1,0,0,[]{return 1183;});
    assert(layers.id==945&&layers.loop);
    for(auto& s:slots){s.valid=false;s.issue=Issue::offline;}
    assert(query(nearest).issue==Issue::empty);
    Playback session;
    session.begin({lookup(945),true},1189,3000);
    assert(!session.owns(1189,3050)&&session.active);
    assert(session.owns(945,3200));
    assert(!session.owns(412,3300)&&!session.active);
    assert(session.last.gesture->id==945&&session.last.loop);
    session.begin(session.last,1189,4000);
    assert(!session.owns(1189,5400)&&!session.active);
    session={};assert(!session.last.gesture);
    std::cout<<"OK CopyAnim: "<<std::size(catalog)<<" indexed, 611 base gestures, 40 extra, 19 actions, 1004 slots, 15m, diagnostics, overlays, cancel, replay and session reset\n";
}
