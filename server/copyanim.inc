// CopyAnim - standalone SA-MP module (a_samp, Pawn.CMD and YSI y_hooks).
// Include once. Optionally define COPYANIM_RP_ALLOWED(%0) before inclusion
// to reject custom cuffs, injuries, frozen minigames and other RP states.
// Call CopyAnim_Forget before another system replaces a player's animation.
// The SA-MP protocol reports animation identity, not original playback flags.
#if defined _COPYANIM_INCLUDED
    #endinput
#endif
#define _COPYANIM_INCLUDED

#include <YSI_Coding\y_hooks>

#if !defined COPYANIM_RP_ALLOWED
    #define COPYANIM_RP_ALLOWED(%0) (true)
#endif

#define COPYANIM_DISTANCE (15.0)
#define COPYANIM_COLOR 0xB4D8FFFF
#define COPYANIM_ERROR 0xFF977FFF
#define COPYANIM_SYNC_MS (1200)

static CopyAnim_LastIndex[MAX_PLAYERS];
static CopyAnim_LastLib[MAX_PLAYERS][32];
static CopyAnim_LastName[MAX_PLAYERS][32];
static CopyAnim_ActiveIndex[MAX_PLAYERS];
static CopyAnim_PreviousIndex[MAX_PLAYERS];
static CopyAnim_Started[MAX_PLAYERS];
static bool:CopyAnim_Confirmed[MAX_PLAYERS];

// Keep login traffic bounded. Other libraries are requested on first use.
static const CopyAnim_Common[][16] = {
    "DANCING", "PED", "ON_LOOKERS", "COP_AMBIENT", "GANGS", "DEALER", "SHOP",
    "BEACH", "BAR", "FOOD", "SMOKING", "KISSING", "GHANDS", "RIOT", "RAPPING",
    "MISC", "ATTRACTORS", "PARK", "WOP", "GFUNK", "RUNNINGMAN"
};

// The copier must have no special action. A source may supply only an
// approved visual equivalent and must still pass every other state check.
static bool:CopyAnim_BaseAllowed(playerid)
{
    if (!IsPlayerConnected(playerid) || IsPlayerNPC(playerid)
        || GetPlayerState(playerid) != PLAYER_STATE_ONFOOT
        || IsPlayerInAnyVehicle(playerid)
        || !COPYANIM_RP_ALLOWED(playerid))
        return false;

    new keys, updown, leftright;
    GetPlayerKeys(playerid, keys, updown, leftright);
    if (keys & (KEY_FIRE | KEY_HANDBRAKE)) return false;

    new Float:health, Float:vx, Float:vy, Float:vz;
    GetPlayerHealth(playerid, health);
    GetPlayerVelocity(playerid, vx, vy, vz);
    return health > 0.0 && floatabs(vz) < 0.08;
}

stock bool:CopyAnim_StateAllowed(playerid)
{
    return CopyAnim_BaseAllowed(playerid) && GetPlayerSpecialAction(playerid) == SPECIAL_ACTION_NONE;
}

static bool:CopyAnim_IsDangerous(const name[])
{
    return strfind(name, "fall", true) != -1 || strfind(name, "dead", true) != -1
        || strfind(name, "die", true) != -1 || strfind(name, "hit", true) != -1
        || strfind(name, "fight", true) != -1 || strfind(name, "weapon", true) != -1
        || strfind(name, "shoot", true) != -1 || strfind(name, "kick", true) != -1
        || strfind(name, "cuff", true) != -1 || strfind(name, "rob", true) != -1
        || strfind(name, "armed", true) != -1 || strfind(name, "rocket", true) != -1
        || strfind(name, "gun", true) != -1 || strfind(name, "climb", true) != -1
        || strfind(name, "csaw", true) != -1 || strfind(name, "chainsaw", true) != -1
        || strfind(name, "rifle", true) != -1 || strfind(name, "panic", true) != -1;
}

// SA-MP animation IDs are fixed. Require the expected library from the server
// as well as a known name. Never pass arbitrary animation IDs to ApplyAnimation.
static bool:CopyAnim_IsAllowed(index, const lib[], const name[])
{
    // "WHITE" contains "hit". Accept only this exact billiards gesture.
    if (index == 1318) return !strcmp(lib, "POOL", true) && !strcmp(name, "POOL_PLACE_WHITE", true);
    if (!lib[0] || !name[0] || CopyAnim_IsDangerous(name)) return false;
    switch (index)
    {
        case 2..4: return !strcmp(lib, "ATTRACTORS", true);
        case 5..16: return !strcmp(lib, "BAR", true);
        case 31, 37..40: return !strcmp(lib, "BD_FIRE", true);
        case 41..45: return !strcmp(lib, "BEACH", true);
        case 234..247: return !strcmp(lib, "CAMERA", true);
        case 259..265: return !strcmp(lib, "CARRY", true);
        case 287..310: return !strcmp(lib, "CASINO", true);
        case 341..345, 347..349, 351..353: return !strcmp(lib, "CLOTHES", true);
        case 367..378: return !strcmp(lib, "COP_AMBIENT", true);
        case 389..392: return !strcmp(lib, "CRACK", true);
        case 393..397: return !strcmp(lib, "CRIB", true);
        case 403..415: return !strcmp(lib, "DANCING", true);
        case 416..422: return !strcmp(lib, "DEALER", true);
        case 471: return !strcmp(lib, "FAT", true);
        case 536..540, 549..568: return !strcmp(lib, "FOOD", true);
        case 578..605, 609..610: return !strcmp(lib, "GANGS", true);
        case 611..620: return !strcmp(lib, "GHANDS", true);
        case 647, 657..658, 664: return !strcmp(lib, "GYMNASIUM", true);
        case 671..683: return !strcmp(lib, "HAIRCUTS", true);
        case 693: return !strcmp(lib, "HEIST9", true);
        case 694..703: return !strcmp(lib, "INT_HOUSE", true);
        case 706, 708..713: return !strcmp(lib, "INT_OFFICE", true);
        case 714..721: return !strcmp(lib, "INT_SHOP", true);
        case 730..731, 735..744: return !strcmp(lib, "KISSING", true);
        case 767..805: return !strcmp(lib, "LOWRIDER", true);
        case 839: return !strcmp(lib, "MEDIC", true);
        case 853, 857..859, 866, 871..872, 874..878: return !strcmp(lib, "MISC", true);
        case 918..924, 932..946: return !strcmp(lib, "ON_LOOKERS", true);
        case 947..957: return !strcmp(lib, "OTB", true);
        case 980..982: return !strcmp(lib, "PARK", true);
        case 983..994: return !strcmp(lib, "PAULNMAC", true);
        case 997, 1068, 1117..1119, 1122..1127, 1152, 1157, 1168..1169, 1184, 1186..1187: return !strcmp(lib, "PED", true);
        case 1190..1191, 1213..1215, 1237..1239, 1251..1252, 1288: return !strcmp(lib, "PED", true);
        case 1293..1297: return !strcmp(lib, "PLAYIDLES", true);
        case 1298..1301: return !strcmp(lib, "POLICE", true);
        case 1308..1310, 1312, 1314, 1316, 1319, 1321, 1325, 1327: return !strcmp(lib, "POOL", true);
        case 1357..1364: return !strcmp(lib, "RAPPING", true);
        case 1370..1374, 1376: return !strcmp(lib, "RIOT", true);
        case 1401..1402: return !strcmp(lib, "RYDER", true);
        case 1437, 1444..1448: return !strcmp(lib, "SHOP", true);
        case 1459..1466: return !strcmp(lib, "SMOKING", true);
        case 1470..1489: return !strcmp(lib, "STRIP", true);
        case 1490..1507: return !strcmp(lib, "SUNBATHE", true);
        case 1532..1534, 1536: return !strcmp(lib, "SWEET", true);
        case 1562..1563, 1565..1566, 1568..1569, 1571..1572, 1574..1575, 1577..1578, 1580..1581: return !strcmp(lib, "TATTOOS", true);
        case 1583..1584, 1586..1590, 1592, 1594, 1596, 1598..1599, 1601..1602, 1604..1605, 1608: return !strcmp(lib, "TATTOOS", true);
        case 1610..1611, 1613..1614, 1616..1617: return !strcmp(lib, "TATTOOS", true);
        case 1656..1661: return !strcmp(lib, "VENDING", true);
        case 1708..1711: return !strcmp(lib, "WUZI", true);
        case 1713..1745: return !strcmp(lib, "WOP", true);
        case 1746..1778: return !strcmp(lib, "GFUNK", true);
        case 1779..1811: return !strcmp(lib, "RUNNINGMAN", true);
        case 1812: return !strcmp(lib, "SAMP", true);
    }
    return false;
}

// Request the library without playing a gesture.
static CopyAnim_Warm(playerid, const library[])
{
    new lib[32], nullAnim[] = "null";
    format(lib, sizeof(lib), "%s", library);
    return ApplyAnimation(playerid, lib, nullAnim, 4.1, 0, 0, 0, 0, 0, 0);
}

static CopyAnim_Preload(playerid)
{
    for (new i = 0; i < sizeof(CopyAnim_Common); i++)
        CopyAnim_Warm(playerid, CopyAnim_Common[i]);
    return 1;
}

// A player may initiate a copy from native idle/movement or a safe RP gesture.
static bool:CopyAnim_CanStart(playerid)
{
    if (!CopyAnim_StateAllowed(playerid)) return false;
    new index = GetPlayerAnimationIndex(playerid);
    if (index == 0) return true;

    new lib[32], name[32];
    if (index < 0 || !GetAnimationName(index, lib, sizeof(lib), name, sizeof(name))) return false;
    if (CopyAnim_IsAllowed(index, lib, name)) return true;
    if (strcmp(lib, "PED", true) || CopyAnim_IsDangerous(name)) return false;
    if (!strcmp(name, "IDLE_stance", true) || !strcmp(name, "woman_idlestance", true)) return true;
    return strfind(name, "walk_", true) == 0 || strfind(name, "run_", true) == 0
        || strfind(name, "sprint", true) == 0;
}

stock CopyAnim_Forget(playerid)
{
    CopyAnim_ActiveIndex[playerid] = 0;
    CopyAnim_Confirmed[playerid] = false;
    return 1;
}

static CopyAnim_Reset(playerid)
{
    CopyAnim_Forget(playerid);
    CopyAnim_LastIndex[playerid] = 0;
    CopyAnim_LastLib[playerid][0] = 0;
    CopyAnim_LastName[playerid][0] = 0;
    return 1;
}

static bool:CopyAnim_OwnsCurrent(playerid)
{
    if (CopyAnim_ActiveIndex[playerid] == 0) return false;
    if (!CopyAnim_StateAllowed(playerid))
    {
        CopyAnim_Forget(playerid);
        return false;
    }
    new current = GetPlayerAnimationIndex(playerid);
    if (current == CopyAnim_ActiveIndex[playerid])
    {
        CopyAnim_Confirmed[playerid] = true;
        return true;
    }

    // Until the first client update, its old animation may still be reported.
    if (!CopyAnim_Confirmed[playerid] && current == CopyAnim_PreviousIndex[playerid]
        && GetTickCount() - CopyAnim_Started[playerid] < COPYANIM_SYNC_MS)
        return true;

    CopyAnim_Forget(playerid);
    return false;
}

stock bool:CopyAnim_Stop(playerid)
{
    if (!CopyAnim_OwnsCurrent(playerid)) return false;
    CopyAnim_Forget(playerid);
    ClearAnimations(playerid, 1);
    return true;
}

static CopyAnim_Play(playerid, index, lib[], name[])
{
    CopyAnim_Forget(playerid);
    CopyAnim_PreviousIndex[playerid] = GetPlayerAnimationIndex(playerid);
    if (strcmp(CopyAnim_LastLib[playerid], lib, true))
    {
        new i;
        while (i < sizeof(CopyAnim_Common) && strcmp(lib, CopyAnim_Common[i], true)) i++;
        if (i == sizeof(CopyAnim_Common)) CopyAnim_Warm(playerid, lib);
    }
    // Both sync to other players and keep the playback in place, cancellable.
    if (!ApplyAnimation(playerid, lib, name, 4.1, 1, 0, 0, 0, 0, 1))
        return SendClientMessage(playerid, COPYANIM_ERROR, "No se pudo aplicar la animacion.");

    CopyAnim_ActiveIndex[playerid] = index;
    CopyAnim_Started[playerid] = GetTickCount();
    CopyAnim_LastIndex[playerid] = index;
    format(CopyAnim_LastLib[playerid], 32, "%s", lib);
    format(CopyAnim_LastName[playerid], 32, "%s", name);
    new message[128];
    format(message, sizeof(message), "Animacion: %s / %s (ID %d). ESPACIO o /stopanim para cancelar.", lib, name, index);
    return SendClientMessage(playerid, COPYANIM_COLOR, message);
}

enum CopyAnim_Result
{
    CA_OK, CA_INVALID, CA_SELF, CA_UNAVAILABLE, CA_AREA, CA_POSITION, CA_FAR,
    CA_STREAM, CA_NOBODY, CA_BLOCKED, CA_NONE, CA_UNKNOWN, CA_DENIED, CA_ACTION
};

// These action codes are independent of GTA animation IDs. Zero means
// information only. No action, equipment, effect or object is transferred.
enum CopyAnim_ActionData
{
    CA_Code, CA_Visual, CA_Label[24]
};
static const CopyAnim_Actions[][CopyAnim_ActionData] = {
    {SPECIAL_ACTION_DUCK, 0, "agachado"},
    {SPECIAL_ACTION_USEJETPACK, 0, "jetpack"},
    {SPECIAL_ACTION_ENTER_VEHICLE, 0, "entrar al vehiculo"},
    {SPECIAL_ACTION_EXIT_VEHICLE, 0, "salir del vehiculo"},
    {SPECIAL_ACTION_DANCE1, 405, "baile 1"},
    {SPECIAL_ACTION_DANCE2, 1745, "baile 2"},
    {SPECIAL_ACTION_DANCE3, 1778, "baile 3"},
    {SPECIAL_ACTION_DANCE4, 1811, "baile 4"},
    {SPECIAL_ACTION_HANDSUP, 1169, "manos arriba"},
    {SPECIAL_ACTION_USECELLPHONE, 1215, "telefono"},
    {SPECIAL_ACTION_SITTING, 1238, "sentado"},
    {SPECIAL_ACTION_STOPUSECELLPHONE, 0, "colgar telefono"},
    {SPECIAL_ACTION_DRINK_BEER, 16, "beber cerveza"},
    {SPECIAL_ACTION_SMOKE_CIGGY, 1464, "fumar"},
    {SPECIAL_ACTION_DRINK_WINE, 16, "beber vino"},
    {SPECIAL_ACTION_DRINK_SPRUNK, 16, "beber Sprunk"},
    {SPECIAL_ACTION_CUFFED, 0, "esposado"},
    {SPECIAL_ACTION_CARRY, 0, "cargar objeto"},
    {68, 984, "orinar"} // SPECIAL_ACTION_PISSING is absent from classic a_samp.
};

static CopyAnim_ActionRow(action)
{
    for (new i = 0; i < sizeof(CopyAnim_Actions); i++)
        if (CopyAnim_Actions[i][CA_Code] == action) return i;
    return -1;
}

static bool:CopyAnim_SameDance(action, index)
{
    switch (action)
    {
        case SPECIAL_ACTION_DANCE1: return 403 <= index <= 415;
        case SPECIAL_ACTION_DANCE2: return 1713 <= index <= 1745;
        case SPECIAL_ACTION_DANCE3: return 1746 <= index <= 1778;
        case SPECIAL_ACTION_DANCE4: return 1779 <= index <= 1811;
    }
    return false;
}

// Report the raw sync separately so a visual substitute is never mistaken
// for the source's actual animation or its special action.
static CopyAnim_ReportAction(playerid, targetid, action)
{
    new row = CopyAnim_ActionRow(action), message[144], label[24];
    if (row == -1) format(label, sizeof(label), "desconocida");
    else format(label, sizeof(label), "%s", CopyAnim_Actions[row][CA_Label]);
    new index = GetPlayerAnimationIndex(targetid), lib[32], name[32];
    if (index > 0 && GetAnimationName(index, lib, sizeof(lib), name, sizeof(name)) && lib[0] && name[0])
        format(message, sizeof(message), "Jugador %d: accion %s (%d). %s / %s (ID %d).", targetid, label, action, lib, name, index);
    else
        format(message, sizeof(message), "Jugador %d: accion %s (%d). %s (ID %d).", targetid, label, action,
            index ? ("Animacion no reconocida") : ("Sin animacion sincronizada"), index);
    return SendClientMessage(playerid, COPYANIM_COLOR, message);
}

static CopyAnim_Result:CopyAnim_Reach(playerid, targetid, &Float:distance)
{
    if (!IsPlayerConnected(targetid) || IsPlayerNPC(targetid)) return CA_UNAVAILABLE;
    if (GetPlayerVirtualWorld(playerid) != GetPlayerVirtualWorld(targetid)
        || GetPlayerInterior(playerid) != GetPlayerInterior(targetid)) return CA_AREA;

    new Float:x, Float:y, Float:z;
    if (!GetPlayerPos(targetid, x, y, z)) return CA_POSITION;
    distance = GetPlayerDistanceFromPoint(playerid, x, y, z);
    if (!(distance >= 0.0)) return CA_POSITION;
    if (distance > COPYANIM_DISTANCE) return CA_FAR;
    if (!IsPlayerStreamedIn(targetid, playerid)) return CA_STREAM;
    return CA_OK;
}

static CopyAnim_Result:CopyAnim_Gesture(targetid, &index, lib[32], name[32])
{
    index = GetPlayerAnimationIndex(targetid);
    new action = GetPlayerSpecialAction(targetid);
    if (action != SPECIAL_ACTION_NONE)
    {
        new row = CopyAnim_ActionRow(action);
        if (row == -1 || !CopyAnim_Actions[row][CA_Visual]) return CA_ACTION;
        if (!CopyAnim_SameDance(action, index)) index = CopyAnim_Actions[row][CA_Visual];
    }
    if (!index) return CA_NONE;
    if (index < 0 || !GetAnimationName(index, lib, sizeof(lib), name, sizeof(name))
        || !lib[0] || !name[0]) return CA_UNKNOWN;
    if (!CopyAnim_BaseAllowed(targetid)) return CA_BLOCKED;
    if (!CopyAnim_IsAllowed(index, lib, name)) return CA_DENIED;
    return CA_OK;
}

static CopyAnim_Result:CopyAnim_Target(playerid, const params[], bool:info, &targetid)
{
    new cursor, Float:distance;
    while (params[cursor] == ' ' || params[cursor] == '\t') cursor++;
    if (params[cursor] != '\0')
    {
        new digits;
        targetid = 0;
        while (params[cursor] >= '0' && params[cursor] <= '9')
        {
            targetid = targetid * 10 + (params[cursor++] - '0');
            if (targetid >= MAX_PLAYERS) return CA_INVALID;
            digits++;
        }
        while (params[cursor] == ' ' || params[cursor] == '\t') cursor++;
        if (!digits || params[cursor] != '\0') return CA_INVALID;
        if (targetid == playerid) return info ? CA_OK : CA_SELF;
        return CopyAnim_Reach(playerid, targetid, distance);
    }

    // /animinfo inspects the closest visible player. /copyanim keeps looking
    // past blocked players, idles and unknown animations for a usable gesture.
    targetid = INVALID_PLAYER_ID;
    new nearest = INVALID_PLAYER_ID, Float:closest, Float:best;
    new CopyAnim_Result:missing = CA_NOBODY;
    for (new candidate = 0, last = GetPlayerPoolSize(); candidate <= last; candidate++)
    {
        if (candidate == playerid) continue;
        new CopyAnim_Result:reach = CopyAnim_Reach(playerid, candidate, distance);
        if (reach == CA_STREAM) missing = CA_STREAM;
        if (reach == CA_POSITION && missing == CA_NOBODY) missing = CA_POSITION;
        if (reach != CA_OK) continue;
        if (nearest == INVALID_PLAYER_ID || distance < closest)
        {
            nearest = candidate;
            closest = distance;
        }
        if (info || (targetid != INVALID_PLAYER_ID && distance >= best)) continue;
        new index, lib[32], name[32];
        if (CopyAnim_Gesture(candidate, index, lib, name) == CA_OK)
        {
            targetid = candidate;
            best = distance;
        }
    }
    // If no gesture qualified, report the nearest visible player's reason.
    if (targetid == INVALID_PLAYER_ID) targetid = nearest;
    return targetid == INVALID_PLAYER_ID ? missing : CA_OK;
}

static CopyAnim_Command(playerid, const params[], bool:info)
{
    if (!info && !CopyAnim_CanStart(playerid))
        return SendClientMessage(playerid, COPYANIM_ERROR, "No puedes copiar una animacion en tu estado actual.");
    new targetid;
    switch (CopyAnim_Target(playerid, params, info, targetid))
    {
        case CA_INVALID: return SendClientMessage(playerid, COPYANIM_ERROR, "ID de jugador invalido. Usa un numero o deja el ID en blanco.");
        case CA_SELF: return SendClientMessage(playerid, COPYANIM_ERROR, "No puedes copiarte a ti mismo. Usa /animinfo con tu ID.");
        case CA_UNAVAILABLE: return SendClientMessage(playerid, COPYANIM_ERROR, "Ese jugador no esta conectado o es un NPC.");
        case CA_AREA: return SendClientMessage(playerid, COPYANIM_ERROR, "El jugador esta en otro mundo virtual o interior.");
        case CA_POSITION: return SendClientMessage(playerid, COPYANIM_ERROR, "La posicion del jugador no esta disponible.");
        case CA_FAR: return SendClientMessage(playerid, COPYANIM_ERROR, "El jugador esta a mas de 15 metros.");
        case CA_STREAM: return SendClientMessage(playerid, COPYANIM_ERROR, "El jugador esta cerca pero no esta visible en tu cliente. Espera a que cargue.");
        case CA_NOBODY: return SendClientMessage(playerid, COPYANIM_ERROR, "No hay otros jugadores a 15 metros en tu mundo e interior.");
    }
    new index, lib[32], name[32], message[144];
    new CopyAnim_Result:result = CopyAnim_Gesture(targetid, index, lib, name);
    new action = GetPlayerSpecialAction(targetid);
    if (action != SPECIAL_ACTION_NONE)
    {
        CopyAnim_ReportAction(playerid, targetid, action);
        if (result == CA_BLOCKED)
            return SendClientMessage(playerid, COPYANIM_ERROR, "Copiable: no. Estado bloqueado.");
        if (result != CA_OK)
            return SendClientMessage(playerid, COPYANIM_ERROR, "Copiable: no. Accion sin gesto visual permitido.");
        if (info)
        {
            format(message, sizeof(message), "Copiable: si, solo el gesto visual %s / %s (ID %d).", lib, name, index);
            return SendClientMessage(playerid, COPYANIM_COLOR, message);
        }
    }
    if (result == CA_OK && !info) return CopyAnim_Play(playerid, index, lib, name);

    if (result == CA_NONE)
        format(message, sizeof(message), "Jugador %d: sin animacion sincronizada (ID 0).", targetid);
    else if (result == CA_UNKNOWN && !lib[0] && !name[0])
        format(message, sizeof(message), "Jugador %d: animacion no reconocida (ID %d).", targetid, index);
    else if (result == CA_UNKNOWN)
        format(message, sizeof(message), "Jugador %d: animacion no reconocida (ID %d). %s / %s", targetid, index,
            lib[0] ? lib : ("?"), name[0] ? name : ("?"));
    else if (info)
        format(message, sizeof(message), "Jugador %d: %s / %s (ID %d). Copiable: %s.", targetid, lib, name, index,
            result == CA_OK ? ("si") : (result == CA_BLOCKED ? ("no (estado bloqueado)") : ("no")));
    else
        format(message, sizeof(message), "Jugador %d: %s / %s (ID %d). %s", targetid, lib, name, index,
            result == CA_BLOCKED ? ("Estado bloqueado.") : ("Animacion no permitida para copiar."));
    return SendClientMessage(playerid, info && result != CA_NONE && result != CA_UNKNOWN ? COPYANIM_COLOR : COPYANIM_ERROR, message);
}

CMD:copyanim(playerid, params[])
{
    return CopyAnim_Command(playerid, params, false);
}

CMD:animinfo(playerid, params[])
{
    return CopyAnim_Command(playerid, params, true);
}

CMD:lastanim(playerid, params[])
{
    #pragma unused params
    if (CopyAnim_LastIndex[playerid] <= 0)
        return SendClientMessage(playerid, COPYANIM_ERROR, "Todavia no has copiado ninguna animacion.");
    if (!CopyAnim_CanStart(playerid))
        return SendClientMessage(playerid, COPYANIM_ERROR, "No puedes reproducir una animacion en tu estado actual.");
    // Local copies prevent overwriting the same arrays in CopyAnim_Play.
    new lib[32], name[32];
    format(lib, sizeof(lib), "%s", CopyAnim_LastLib[playerid]);
    format(name, sizeof(name), "%s", CopyAnim_LastName[playerid]);
    return CopyAnim_Play(playerid, CopyAnim_LastIndex[playerid], lib, name);
}

// Omit this command if the gamemode already has /stopanim and call
// CopyAnim_Stop from its existing handler instead.
#if !defined COPYANIM_EXISTING_STOP_CMD
CMD:stopanim(playerid, params[])
{
    #pragma unused params
    if (!CopyAnim_Stop(playerid))
        return SendClientMessage(playerid, COPYANIM_ERROR, "No tienes una animacion copiada activa.");
    return 1;
}
#endif

hook OnPlayerKeyStateChange(playerid, newkeys, oldkeys)
{
    if ((newkeys & KEY_SPRINT) && !(oldkeys & KEY_SPRINT))
        CopyAnim_Stop(playerid);
    return 1;
}

hook OnPlayerUpdate(playerid)
{
    if (CopyAnim_ActiveIndex[playerid] == 0) return 1;
    new keys, updown, leftright;
    GetPlayerKeys(playerid, keys, updown, leftright);
    if (keys & KEY_SPRINT) CopyAnim_Stop(playerid);
    else CopyAnim_OwnsCurrent(playerid);
    return 1;
}

hook OnPlayerConnect(playerid)
{
    CopyAnim_Reset(playerid);
    if (!IsPlayerNPC(playerid)) CopyAnim_Preload(playerid);
    return 1;
}

hook OnPlayerDisconnect(playerid, reason)
{
    CopyAnim_Reset(playerid);
    return 1;
}

hook OnPlayerDeath(playerid, killerid, reason)
{
    CopyAnim_Forget(playerid);
    return 1;
}

hook OnPlayerStateChange(playerid, newstate, oldstate)
{
    if (newstate != PLAYER_STATE_ONFOOT) CopyAnim_Forget(playerid);
    return 1;
}
