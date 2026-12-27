#include <a_samp>
#include <YSI_Coding\y_hooks>
#define CMD:%0(%1) stock testcmd_%0(%1)
new mockAnim[3]={1189,412,1189};
new bool:mockConnected[3]={true,true,true};
new mockState[3]={PLAYER_STATE_ONFOOT,PLAYER_STATE_ONFOOT,PLAYER_STATE_ONFOOT};
new Float:mockPos[3]={0.0,6.0,10.0};
new mockWorld[3];
new mockInterior[3];
new mockKeys[3];
new bool:mockVisible[3]={true,true,true};
new mockApplied, mockCleared, mockForce, mockLastMessage[160];
stock M_Connected(p) return mockConnected[p];
stock M_Npc(p) return 0;
stock M_State(p) return mockState[p];
stock M_Vehicle(p) return mockState[p] == PLAYER_STATE_DRIVER;
stock M_Special(p) return 0;
stock M_GetHealth(p, &Float:h) { h=100.0; return 1; }
stock M_GetVelocity(p, &Float:x, &Float:y, &Float:z) { x=0.0; y=0.0; z=0.0; return 1; }
stock M_GetKeys(p, &keys, &up, &left) { keys=mockKeys[p]; up=0; left=0; return 1; }
stock M_AnimIndex(p) return mockAnim[p];
stock M_AnimName(index,lib[],ls,name[],ns) {
    format(lib,ls,"%s",index==412?("DANCING"):("PED"));
    switch(index) {
        case 412: format(name,ns,"dnce_M_b");
        case 1189: format(name,ns,"IDLE_stance");
        case 1185: format(name,ns,"IDLE_csaw");
        case 1184: format(name,ns,"IDLE_chat");
        default: format(name,ns,"other");
    }
    return 1;
}
stock M_World(p) return mockWorld[p];
stock M_Interior(p) return mockInterior[p];
stock M_Visible(p,q) return mockVisible[p];
stock M_Pos(p,&Float:x,&Float:y,&Float:z) { x=mockPos[p]; y=0.0; z=0.0; return 1; }
stock Float:M_Dist(p,Float:x,Float:y,Float:z) { return floatabs(mockPos[p]-x); }
stock M_InRange(p,Float:r,Float:x,Float:y,Float:z) return M_Dist(p,x,y,z)<=r;
stock M_Pool() return 2;
stock M_Apply(p,lib[],name[],Float:delta,loop,lx,ly,freeze,time,force=0) {
    if(!strcmp(name,"null")) return 1;
    mockApplied++;
    mockForce=force;
    mockAnim[p]=!strcmp(name,"dnce_M_b")?412:1184;
    return 1;
}
stock M_Clear(p,force=0) { mockCleared++; mockAnim[p]=1189; return 1; }
stock M_Message(p,color,const message[]) { format(mockLastMessage,sizeof mockLastMessage,"%s",message); return 1; }
#define IsPlayerConnected M_Connected
#define IsPlayerNPC M_Npc
#define GetPlayerState M_State
#define IsPlayerInAnyVehicle M_Vehicle
#define GetPlayerSpecialAction M_Special
#define GetPlayerHealth M_GetHealth
#define GetPlayerVelocity M_GetVelocity
#define GetPlayerKeys M_GetKeys
#define GetPlayerAnimationIndex M_AnimIndex
#define GetAnimationName M_AnimName
#define GetPlayerVirtualWorld M_World
#define GetPlayerInterior M_Interior
#define IsPlayerStreamedIn M_Visible
#define GetPlayerPos M_Pos
#define IsPlayerInRangeOfPoint M_InRange
#define GetPlayerDistanceFromPoint M_Dist
#define GetPlayerPoolSize M_Pool
#define ApplyAnimation M_Apply
#define ClearAnimations M_Clear
#define SendClientMessage M_Message
#include "copyanim.inc"
new failures;
stock Check(const label[], bool:success) {
    printf("[MOCK] %s: %s",label,success?("PASS"):("FAIL"));
    if (!success) failures++;
}
main() {}
public OnGameModeInit()
{
    testcmd_copyanim(0,"");
    Check("copy nearest and force sync", mockAnim[0]==412 && mockApplied==1 && mockForce==1);
    testcmd_animinfo(0,"1");
    Check("animinfo target", strfind(mockLastMessage,"DANCING / dnce_M_b")!=-1);
    testcmd_animinfo(0,"0");
    Check("animinfo self", strfind(mockLastMessage,"Jugador 0")!=-1);
    testcmd_stopanim(0,"");
    Check("stop clears copied animation", mockCleared==1 && mockAnim[0]==1189);
    mockConnected[1]=false;
    testcmd_lastanim(0,"");
    Check("lastanim after source disconnect", mockApplied==2 && mockAnim[0]==412);
    mockAnim[0]=1184;
    testcmd_stopanim(0,"");
    Check("later different RP anim preserved", mockCleared==1 && mockAnim[0]==1184);
    mockConnected[1]=true;
    mockPos[1]=15.1;
    testcmd_copyanim(0,"1");
    Check("out of range", mockApplied==2);
    mockPos[1]=15.0;
    mockWorld[1]=1;
    testcmd_copyanim(0,"1");
    Check("different world", mockApplied==2);
    mockWorld[1]=0;
    mockInterior[1]=1;
    testcmd_copyanim(0,"1");
    Check("different interior", mockApplied==2);
    mockInterior[1]=0;
    mockVisible[1]=false;
    testcmd_copyanim(0,"1");
    Check("not streamed", mockApplied==2);
    mockVisible[1]=true;
    mockState[1]=PLAYER_STATE_DRIVER;
    testcmd_copyanim(0,"1");
    Check("in vehicle", mockApplied==2);
    mockState[1]=PLAYER_STATE_ONFOOT;
    mockAnim[1]=1185;
    testcmd_copyanim(0,"1");
    Check("unsafe chainsaw", mockApplied==2);
    mockAnim[1]=412;
    testcmd_copyanim(0,"1");
    Check("exactly 15 metres", mockApplied==3);
    mockKeys[0]=KEY_SPRINT;
    CallLocalFunction("OnPlayerUpdate","i",0);
    Check("held space cancels",mockCleared==2 && mockAnim[0]==1189);
    mockKeys[0]=0;
    testcmd_lastanim(0,"");
    CopyAnim_Forget(0);
    mockAnim[0]=412;
    testcmd_stopanim(0,"");
    Check("same replacement animation preserved when released",mockCleared==2);
    printf("[MOCK] END failures=%d",failures);
    return 1;
}
