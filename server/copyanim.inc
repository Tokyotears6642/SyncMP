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

// Only explicitly permitted RP gestures and idles may be copied.
static const CopyAnim_Allowed[][2][32] = {
    {"DANCING", "dnce_"},
    {"DANCING", "dance_loop"},
    {"DANCING", "bd_clap"},
    {"DANCING", "DAN_"},
    {"PED", "SEAT_"},
    {"PED", "IDLE_chat"},
    {"PED", "Idle_Gang1"},
    {"PED", "IDLE_HBHB"},
    {"PED", "IDLE_taxi"},
    {"PED", "IDLE_tired"},
    {"ON_LOOKERS", "wave_"},
    {"ON_LOOKERS", "Point"},
    {"ON_LOOKERS", "clap"},
    {"ON_LOOKERS", "shout"},
    {"COP_AMBIENT", "Coplook_"},
    {"GANGS", "prtial_gngtlk"},
    {"GANGS", "smkcig"},
    {"GANGS", "Invite_"},
    {"GANGS", "hndshk"},
    {"GANGS", "leanIDLE"},
    {"DEALER", "DEALER_IDLE"},
    {"SHOP", "SHP_Thank"},
    {"SHOP", "SHP_Rob_HandsUp"},
    {"BEACH", "SitnWait_"},
    {"BEACH", "ParkSit_"},
    {"BEACH", "Lay_Bac_Loop"},
    {"BEACH", "bather"},
    {"BAR", "Barcustom_loop"},
    {"BAR", "Barcustom_get"},
    {"BAR", "Barserve_loop"},
    {"FOOD", "EAT_"},
    {"FOOD", "FF_Sit_Loop"},
    {"SMOKING", "M_smk"},
    {"SMOKING", "F_smk"},
    {"KISSING", "Grlfrd_Kiss"},
    {"GHANDS", "gsign"},
    {"RIOT", "RIOT_ANGRY"},
    {"RIOT", "RIOT_CHANT"},
    {"RIOT", "RIOT_shout"},
    {"RAPPING", "RAP_"},
    {"MISC", "plyr_shkhead"},
    {"MISC", "Idle_Chat"},
    {"MISC", "Plyrlean_loop"},
    {"Attractors", "Stepsit_loop"},
    {"PARK", "Tai_Chi_Loop"}
};

stock bool:CopyAnim_StateAllowed(playerid)
{
    if (!IsPlayerConnected(playerid) || IsPlayerNPC(playerid)
        || GetPlayerState(playerid) != PLAYER_STATE_ONFOOT
        || IsPlayerInAnyVehicle(playerid)
        || GetPlayerSpecialAction(playerid) != SPECIAL_ACTION_NONE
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

static bool:CopyAnim_IsAllowed(const lib[], const name[])
{
    if (CopyAnim_IsDangerous(name)) return false;

    for (new i = 0; i < sizeof(CopyAnim_Allowed); i++)
        if (!strcmp(lib, CopyAnim_Allowed[i][0], true)
            && strfind(name, CopyAnim_Allowed[i][1], true) == 0)
            return true;
    return false;
}

// Warm each distinct animation library for every connecting player.
// The "null" animation requests the library without playing a gesture.
static CopyAnim_Preload(playerid)
{
    new lib[32], nullAnim[] = "null";
    for (new i = 0; i < sizeof(CopyAnim_Allowed); i++)
    {
        if (!strcmp(lib, CopyAnim_Allowed[i][0], true)) continue;
        format(lib, sizeof(lib), "%s", CopyAnim_Allowed[i][0]);
        ApplyAnimation(playerid, lib, nullAnim, 4.1, 0, 0, 0, 0, 0, 0);
    }
    return 1;
}

// A player may initiate a copy from native idle/movement or a safe RP gesture.
static bool:CopyAnim_CanStart(playerid)
{
    if (!CopyAnim_StateAllowed(playerid)) return false;
    new index = GetPlayerAnimationIndex(playerid);
    if (index == 0) return true;

    new lib[32], name[32];
    GetAnimationName(index, lib, sizeof(lib), name, sizeof(name));
    if (CopyAnim_IsAllowed(lib, name)) return true;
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

static bool:CopyAnim_Visible(playerid, targetid, bool:allowSelf)
{
    if (targetid == playerid) return allowSelf;
    if (!IsPlayerConnected(targetid) || IsPlayerNPC(targetid)
        || GetPlayerVirtualWorld(playerid) != GetPlayerVirtualWorld(targetid)
        || GetPlayerInterior(playerid) != GetPlayerInterior(targetid)
        || !IsPlayerStreamedIn(targetid, playerid))
        return false;

    new Float:x, Float:y, Float:z;
    GetPlayerPos(targetid, x, y, z);
    return IsPlayerInRangeOfPoint(playerid, COPYANIM_DISTANCE, x, y, z) != 0;
}

static CopyAnim_Target(playerid, const params[], bool:allowSelf)
{
    new cursor, targetid;
    while (params[cursor] == ' ') cursor++;
    if (params[cursor] != '\0')
    {
        new digits;
        while (params[cursor] >= '0' && params[cursor] <= '9')
        {
            targetid = targetid * 10 + (params[cursor++] - '0');
            if (targetid >= MAX_PLAYERS) return INVALID_PLAYER_ID;
            digits++;
        }
        while (params[cursor] == ' ') cursor++;
        if (!digits || params[cursor] != '\0' || !CopyAnim_Visible(playerid, targetid, allowSelf))
            return INVALID_PLAYER_ID;
        return targetid;
    }

    new Float:x, Float:y, Float:z, Float:nearest = COPYANIM_DISTANCE + 0.001;
    new best = INVALID_PLAYER_ID;
    GetPlayerPos(playerid, x, y, z);
    for (new candidate = 0; candidate <= GetPlayerPoolSize(); candidate++)
    {
        if (!CopyAnim_Visible(playerid, candidate, false) || !CopyAnim_StateAllowed(candidate))
            continue;
        new Float:distance = GetPlayerDistanceFromPoint(candidate, x, y, z);
        if (distance < nearest)
        {
            nearest = distance;
            best = candidate;
        }
    }
    return best;
}

CMD:copyanim(playerid, params[])
{
    if (!CopyAnim_CanStart(playerid))
        return SendClientMessage(playerid, COPYANIM_ERROR, "No puedes copiar una animacion en tu estado actual.");
    new targetid = CopyAnim_Target(playerid, params, false);
    if (targetid == INVALID_PLAYER_ID)
        return SendClientMessage(playerid, COPYANIM_ERROR, "No hay jugador visible a 15 metros. Uso: /copyanim [ID]");
    if (!CopyAnim_StateAllowed(targetid))
        return SendClientMessage(playerid, COPYANIM_ERROR, "El jugador esta en un estado bloqueado.");
    new index = GetPlayerAnimationIndex(targetid), lib[32], name[32];
    if (index <= 0)
        return SendClientMessage(playerid, COPYANIM_ERROR, "El jugador no tiene animacion.");
    GetAnimationName(index, lib, sizeof(lib), name, sizeof(name));
    if (!CopyAnim_IsAllowed(lib, name))
        return SendClientMessage(playerid, COPYANIM_ERROR, "Esa animacion no se puede copiar de forma segura. Usa /animinfo [ID].");
    return CopyAnim_Play(playerid, index, lib, name);
}

CMD:animinfo(playerid, params[])
{
    new targetid = CopyAnim_Target(playerid, params, true);
    if (targetid == INVALID_PLAYER_ID)
        return SendClientMessage(playerid, COPYANIM_ERROR, "Jugador invalido o fuera de alcance. Uso: /animinfo [ID]");
    new index = GetPlayerAnimationIndex(targetid), lib[32], name[32], message[144];
    if (index <= 0)
        return SendClientMessage(playerid, COPYANIM_ERROR, "El jugador no tiene animacion.");
    GetAnimationName(index, lib, sizeof(lib), name, sizeof(name));
    format(message, sizeof(message), "Jugador %d: %s / %s (ID %d). Copiable: %s.", targetid, lib, name, index,
        (CopyAnim_StateAllowed(targetid) && CopyAnim_IsAllowed(lib, name)) ? ("si") : ("no"));
    return SendClientMessage(playerid, COPYANIM_COLOR, message);
}

CMD:lastanim(playerid, params[])
{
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
