#include <a_samp>
#include <YSI_Coding\y_hooks>
#define CMD:%0(%1,%2) stock testcmd_%0(%1, const %2)
new mockAnim[3]={1189,412,1189};
new bool:mockConnected[3]={true,true,true};
new mockState[3]={PLAYER_STATE_ONFOOT,PLAYER_STATE_ONFOOT,PLAYER_STATE_ONFOOT};
new Float:mockPos[3]={0.0,6.0,10.0};
new mockWorld[3];
new mockInterior[3];
new mockKeys[3];
new mockSpecial[3];
new bool:mockRpBlocked[3];
new bool:mockNoPos[3];
new bool:mockVisible[3]={true,true,true};
new mockApplied, mockCleared, mockForce, mockLastMessage[160];
new mockPreviousMessage[160], mockExpected, mockMissing;
stock M_Connected(p) return 0<=p<sizeof(mockConnected) && mockConnected[p];
stock M_Npc(p) {
    #pragma unused p
    return 0;
}
stock M_State(p) return mockState[p];
stock M_Vehicle(p) return mockState[p] == PLAYER_STATE_DRIVER;
stock M_Special(p) return mockSpecial[p];
stock M_GetHealth(p, &Float:h) {
    #pragma unused p
    h=100.0; return 1;
}
stock M_GetVelocity(p, &Float:x, &Float:y, &Float:z) {
    #pragma unused p
    x=0.0; y=0.0; z=0.0; return 1;
}
stock M_GetKeys(p, &keys, &up, &left) { keys=mockKeys[p]; up=0; left=0; return 1; }
stock M_AnimIndex(p) return mockAnim[p];
stock M_AnimName(index,lib[],ls,name[],ns) {
    // A failed lookup can leave a partial result. Use real GTA names otherwise.
    if(index==mockMissing) return 0;
    if (index==1900) {
        format(lib,ls,"CUSTOM");
        return 0;
    }
    return GetAnimationName(index,lib,ls,name,ns);
}
stock M_World(p) return mockWorld[p];
stock M_Interior(p) return mockInterior[p];
stock M_Visible(p,q) return q==0 && mockVisible[p];
stock M_Pos(p,&Float:x,&Float:y,&Float:z) { x=mockPos[p]; y=0.0; z=0.0; return !mockNoPos[p]; }
stock Float:M_Dist(p,Float:x,Float:y,Float:z) { return floatsqroot((mockPos[p]-x)*(mockPos[p]-x)+y*y+z*z); }
stock M_Pool() return 2;
stock M_Apply(p,const lib[],const name[],Float:delta,loop,lx,ly,freeze,time,force=0) {
    #pragma unused delta,loop,lx,ly,freeze,time
    if(!strcmp(name,"null")) return 1;
    mockApplied++;
    mockForce=force;
    if(mockExpected) {
        new expectedLib[32], expectedName[32];
        GetAnimationName(mockExpected,expectedLib,sizeof expectedLib,expectedName,sizeof expectedName);
        mockAnim[p]=!strcmp(lib,expectedLib,true) && !strcmp(name,expectedName,true) ? mockExpected : -1;
    }
    else if(!strcmp(lib,"WOP",true)) mockAnim[p]=1713;
    else mockAnim[p]=!strcmp(name,"dnce_M_b",true)?412:1184;
    return 1;
}
stock M_Clear(p,force=0) { mockCleared+=force; mockAnim[p]=1189; return 1; }
stock M_Message(p,color,const message[]) {
    #pragma unused p,color
    format(mockPreviousMessage,sizeof mockPreviousMessage,"%s",mockLastMessage);
    format(mockLastMessage,sizeof mockLastMessage,"%s",message); return 1;
}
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
#define GetPlayerDistanceFromPoint M_Dist
#define GetPlayerPoolSize M_Pool
#define ApplyAnimation M_Apply
#define ClearAnimations M_Clear
#define SendClientMessage M_Message
#define COPYANIM_RP_ALLOWED(%0) (!mockRpBlocked[%0])
#include "copyanim.inc"
new failures;
stock bool:HasMessage(const fragment[]) return strfind(mockLastMessage,fragment,true)!=-1;
stock bool:PreviousHas(const fragment[]) return strfind(mockPreviousMessage,fragment,true)!=-1;
stock Check(const label[], bool:success) {
    printf("[MOCK] %s: %s",label,success?("PASS"):("FAIL"));
    if (!success) failures++;
}
stock CheckAction(action, const label[], visual) {
    mockAnim[0]=1189;
    mockAnim[1]=0;
    mockSpecial[1]=action;
    mockExpected=visual;
    new expected[32], before=mockApplied;
    format(expected,sizeof expected,"(ID %d)",visual);
    testcmd_animinfo(0,"1");
    new bool:ok=PreviousHas(label) && PreviousHas("ID 0") &&
        (visual ? (HasMessage("solo el gesto visual") && HasMessage(expected)) : HasMessage("Copiable: no"));
    testcmd_copyanim(0,"1");
    ok=ok && PreviousHas(label) && PreviousHas("ID 0") && mockSpecial[0]==0;
    if(visual) ok=ok && mockApplied==before+1 && mockAnim[0]==visual && mockForce==1 && HasMessage(expected);
    else ok=ok && mockApplied==before && HasMessage("Copiable: no");
    Check(label,ok);
}
stock CheckCatalog() {
    new recognized, reported, allowed, valid, lib[32], name[32], expected[96];
    mockSpecial[1]=0;
    for(new index=1;index<=1812;index++) {
        if(!GetAnimationName(index,lib,sizeof lib,name,sizeof name)) continue;
        mockAnim[0]=1189;
        mockAnim[1]=mockExpected=index;
        format(expected,sizeof expected,"%s / %s (ID %d)",lib,name,index);
        testcmd_animinfo(0,"1");
        if(HasMessage(expected)) recognized++;
        new bool:permitted=HasMessage("Copiable: si");
        new before=mockApplied;
        testcmd_copyanim(0,"1");
        if(HasMessage(expected)) reported++;
        if(permitted) {
            allowed++;
            if(mockApplied==before+1 && mockAnim[0]==index) valid++;
        }
        else if(mockApplied==before && HasMessage("no permitida")) valid++;
    }
    Check("all 1812 native names and IDs in animinfo",recognized==1812);
    Check("all 1812 native names and IDs in copyanim",reported==1812);
    Check("611 permitted and 1201 denied",allowed==611 && valid==1812);
}
main() {}
public OnGameModeInit()
{
    testcmd_copyanim(0,"");
    Check("copy nearest and force sync", mockAnim[0]==412 && mockApplied==1 && mockForce==1);
    testcmd_animinfo(0,"1");
    Check("animinfo target", HasMessage("DANCING / dnce_M_b"));
    testcmd_animinfo(0,"0");
    Check("animinfo self", strfind(mockLastMessage,"Jugador 0")!=-1);
    testcmd_stopanim(0,"");
    Check("stop clears copied animation", mockCleared==1 && mockAnim[0]==1189);
    mockConnected[1]=false;
    testcmd_copyanim(0,"1");
    Check("disconnected", mockApplied==1 && HasMessage("no esta conectado"));
    testcmd_lastanim(0,"");
    Check("lastanim after source disconnect", mockApplied==2 && mockAnim[0]==412);
    mockAnim[0]=1184;
    testcmd_stopanim(0,"");
    Check("later different RP anim preserved", mockCleared==1 && mockAnim[0]==1184);
    mockConnected[1]=true;
    testcmd_copyanim(0,"1 2");
    Check("invalid ID", mockApplied==2 && HasMessage("invalido"));
    testcmd_copyanim(0,"99999999999999999");
    Check("ID too large", mockApplied==2 && HasMessage("invalido"));
    testcmd_copyanim(0,"0");
    Check("cannot copy self", mockApplied==2 && HasMessage("ti mismo"));
    mockPos[1]=15.1;
    testcmd_copyanim(0,"1");
    Check("out of range", mockApplied==2 && HasMessage("mas de 15"));
    mockPos[1]=15.0;
    mockWorld[1]=1;
    testcmd_copyanim(0,"1");
    Check("different world", mockApplied==2 && HasMessage("mundo virtual"));
    mockWorld[1]=0;
    mockInterior[1]=1;
    testcmd_copyanim(0,"1");
    Check("different interior", mockApplied==2 && HasMessage("interior"));
    mockInterior[1]=0;
    mockVisible[1]=false;
    testcmd_copyanim(0,"1");
    Check("not streamed", mockApplied==2 && HasMessage("no esta visible"));
    mockVisible[1]=true;
    mockNoPos[1]=true;
    testcmd_copyanim(0,"1");
    Check("missing position", mockApplied==2 && HasMessage("posicion"));
    mockNoPos[1]=false;
    mockState[1]=PLAYER_STATE_DRIVER;
    testcmd_copyanim(0,"1");
    Check("in vehicle", mockApplied==2 && HasMessage("Estado bloqueado"));
    mockState[1]=PLAYER_STATE_ONFOOT;
    mockSpecial[1]=SPECIAL_ACTION_CUFFED;
    testcmd_copyanim(0,"1");
    Check("cuffs block even a valid dance", mockApplied==2 && PreviousHas("esposado (24)") && HasMessage("Copiable: no"));
    mockSpecial[1]=0;
    mockAnim[1]=1185;
    testcmd_copyanim(0,"1");
    Check("unsafe chainsaw", mockApplied==2 && HasMessage("no permitida") && HasMessage("PED / IDLE_csaw") && HasMessage("1185"));
    mockAnim[1]=0;
    testcmd_copyanim(0,"1");
    Check("no sync", mockApplied==2 && HasMessage("sin animacion"));
    mockAnim[1]=1900;
    testcmd_copyanim(0,"1");
    Check("unknown animation", mockApplied==2 && HasMessage("no reconocida") && HasMessage("1900") && HasMessage("CUSTOM"));
    testcmd_animinfo(0,"1");
    Check("info unknown", HasMessage("no reconocida") && HasMessage("1900"));
    mockAnim[1]=-1;
    testcmd_copyanim(0,"1");
    Check("unknown with no name", mockApplied==2 && HasMessage("no reconocida (ID -1)") && !HasMessage("?"));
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
    mockAnim[1]=1713;
    testcmd_copyanim(0,"");
    Check("skip nearer idle for WOP dance", mockApplied==5 && mockAnim[0]==1713 && HasMessage("DANCE_G1"));
    testcmd_animinfo(0,"");
    Check("info still inspects nearer idle", HasMessage("Jugador 2") && HasMessage("IDLE_stance"));
    mockAnim[2]=412;
    testcmd_copyanim(0,"");
    Check("closer eligible gesture wins", mockApplied==6 && mockAnim[0]==412);
    mockAnim[2]=1900;
    testcmd_copyanim(0,"2");
    Check("explicit ID never falls back", mockApplied==6 && HasMessage("no reconocida"));
    mockAnim[1]=1189;
    testcmd_copyanim(0,"");
    Check("nearest failure explains unknown", mockApplied==6 && HasMessage("Jugador 2") && HasMessage("no reconocida"));
    mockAnim[2]=412;
    mockKeys[2]=KEY_FIRE;
    testcmd_copyanim(0,"");
    Check("nearest failure explains state", mockApplied==6 && HasMessage("Estado bloqueado"));
    mockKeys[2]=0;
    mockVisible[2]=false;
    mockPos[1]=16.0;
    testcmd_copyanim(0,"");
    Check("nearby but not streamed", mockApplied==6 && HasMessage("no esta visible"));
    mockPos[2]=16.0;
    testcmd_copyanim(0,"");
    Check("nobody nearby", mockApplied==6 && HasMessage("No hay otros jugadores"));
    mockNoPos[1]=true;
    testcmd_copyanim(0,"");
    Check("missing position is not distance", mockApplied==6 && HasMessage("posicion"));
    mockNoPos[1]=false;
    mockPos[1]=6.0;
    CheckAction(1,"agachado (1)",0);
    CheckAction(2,"jetpack (2)",0);
    CheckAction(3,"entrar al vehiculo (3)",0);
    CheckAction(4,"salir del vehiculo (4)",0);
    CheckAction(5,"baile 1 (5)",405);
    CheckAction(6,"baile 2 (6)",1745);
    CheckAction(7,"baile 3 (7)",1778);
    CheckAction(8,"baile 4 (8)",1811);
    CheckAction(10,"manos arriba (10)",1169);
    CheckAction(11,"telefono (11)",1215);
    CheckAction(12,"sentado (12)",1238);
    CheckAction(13,"colgar telefono (13)",0);
    CheckAction(20,"beber cerveza (20)",16);
    CheckAction(21,"fumar (21)",1464);
    CheckAction(22,"beber vino (22)",16);
    CheckAction(23,"beber Sprunk (23)",16);
    CheckAction(24,"esposado (24)",0);
    CheckAction(25,"cargar objeto (25)",0);
    CheckAction(68,"orinar (68)",984);
    CheckAction(255,"desconocida (255)",0);
    mockSpecial[1]=SPECIAL_ACTION_DANCE2;
    mockAnim[1]=mockExpected=1713;
    testcmd_copyanim(0,"");
    Check("preserve matching dance", mockAnim[0]==1713 && PreviousHas("baile 2 (6)") && PreviousHas("WOP / DANCE_G1 (ID 1713)"));
    mockAnim[1]=412;
    mockExpected=1745;
    testcmd_copyanim(0,"1");
    Check("different dance family uses visual fallback", mockAnim[0]==1745 && PreviousHas("ID 412") && HasMessage("ID 1745"));
    new before=mockApplied;
    mockRpBlocked[1]=true;
    testcmd_copyanim(0,"1");
    Check("RP restriction on source action", mockApplied==before && HasMessage("Estado bloqueado"));
    mockRpBlocked[1]=false;
    mockSpecial[0]=SPECIAL_ACTION_USEJETPACK;
    testcmd_copyanim(0,"1");
    Check("copier special action blocks start", mockApplied==before && HasMessage("tu estado"));
    mockSpecial[0]=mockSpecial[1]=0;
    mockRpBlocked[0]=true;
    testcmd_lastanim(0,"");
    Check("replay checks copier RP", mockApplied==before && HasMessage("tu estado"));
    mockRpBlocked[0]=false;
    mockSpecial[1]=SPECIAL_ACTION_USECELLPHONE;
    mockMissing=1215;
    testcmd_copyanim(0,"1");
    Check("missing action equivalent cannot play", mockApplied==before && PreviousHas("telefono (11)") && HasMessage("Copiable: no"));
    mockMissing=mockSpecial[1]=0;
    testcmd_lastanim(0,"");
    Check("replay retains only the visual", mockApplied==before+1 && mockAnim[0]==1745 && mockSpecial[0]==0);
    before=mockApplied;
    mockAnim[1]=1607;
    testcmd_copyanim(0,"1");
    Check("object 1607 denied", mockApplied==before && HasMessage("TAT_IDLE_LOOP_O") && HasMessage("no permitida"));
    mockAnim[1]=1612;
    testcmd_copyanim(0,"1");
    Check("object 1612 denied", mockApplied==before && HasMessage("TAT_SIT_LOOP_O") && HasMessage("no permitida"));
    mockAnim[1]=mockExpected=1318;
    testcmd_copyanim(0,"1");
    Check("WHITE is not a hit", mockAnim[0]==1318 && HasMessage("POOL_PLACE_WHITE"));
    CheckCatalog();
    printf("[MOCK] END failures=%d",failures);
    return 1;
}
