# Server-side CopyAnim

[Español](README.md) · [Back to SyncMP](../README.en.md)

The Pawn module lets players copy a nearby gesture. Others can see it even if they play without the ASI. The server calls built-in GTA animations. It distributes no models or IFP files.

## Integration

1. Use an SA-MP server that supports `GetPlayerAnimationIndex`, `GetAnimationName` and `IsPlayerStreamedIn`. The reference setup uses SA-MP 0.3.DL, Pawn.CMD and YSI with `y_hooks`. Load the Pawn.CMD server plugin.
2. Copy [copyanim.inc](copyanim.inc) next to your main gamemode source. Adjust the include path if you use a subdirectory.
3. Check for existing handlers named `copyanim`, `animinfo`, `lastanim` and `stopanim`. Keep one handler per command. The section below explains how to reuse an existing `/stopanim`.
4. Compile the gamemode, back up the previous AMX and test the new AMX on a development server before deployment.

```pawn
#include <a_samp>
#include <Pawn.CMD>
#include "copyanim.inc"

main() {}
```

Keep your existing `main` in an established gamemode. Define `COPYANIM_RP_ALLOWED(%0)` before the include to check your own restrictions. Return false while restrained, injured or busy with an incompatible activity. Before another system takes over a player's animation, call `CopyAnim_Forget(playerid)` so Space will no longer control the old copy.

### Reusing /stopanim

Define `COPYANIM_EXISTING_STOP_CMD` **before** including the module. Insert the following line into your existing handler after checking permissions and RP restrictions. When there is no active copy, your original handler continues.

```pawn
if (CopyAnim_Stop(playerid)) return 1;
```

### Choosing server or client handling

Add the exact marker `[CopyAnim]` to your server's hostname to let SyncMP delegate the commands to Pawn. The local Castillo server is also recognized by name. Alternatively, configure the client before opening GTA.

```ini
[SyncMP]
CopyAnimMode=server
```

`auto` is the default. `server` delegates to Pawn. `client` uses the local ASI implementation and should only be used where permitted by the server. Restart the game after changing this setting. The client never registers `/stopanim`.

## Player selection and chat messages

- `/copyanim ID` only tries the specified player. `/copyanim` chooses the closest player with a permitted gesture, streamed to your client, in the same world and interior and within 15 meters. If no one qualifies, chat explains why you cannot copy the closest visible player.
- `/animinfo` inspects the closest visible player in range even if their animation is blocked. `/animinfo ID` also accepts your own ID.
- Chat distinguishes invalid IDs, your own ID, disconnected players or NPCs, another world or interior, missing position data, distance and streaming issues. Separate messages identify missing animation sync (index 0), an unknown index, a blocked player state and a disallowed gesture. They include the animation index, library and name when available.
- Both commands identify all 1,812 native SA-MP 0.3.DL animation indices. Players can copy 611 gestures. The other 1,201 are for inspection only, including object animations 1607 and 1612. Pawn skips cutscenes and animations without native indices. The client handles `/playanim` and F9.

### Special actions

Chat shows the [special action](https://open.mp/docs/scripting/resources/specialactions) name and code alongside the animation index reported to the server. When a permitted visual equivalent exists, it appears on a separate line. For example, a phone action (11) with animation index 0 can be copied as `PED / PHONE_TALK` (1215).

Each of the four dances preserves a synced step from its own dance family. Otherwise the module uses that family's loop. Raising hands, sitting, drinking, smoking and urinating also have visual equivalents. Cuffs, jetpacks, carrying objects and unknown actions are for inspection only.

The module validates the index and library before calling `ApplyAnimation`. It copies and saves only the movement. It never transfers actions, objects or effects. Both players must pass the state and RP checks. The player making the copy must have no active special action.

## Automated test

[test_copyanim.pwn](test_copyanim.pwn) simulates three players and queries the server for real GTA animation names. Compile it alongside `copyanim.inc` with the Pawn compiler, SA-MP headers and YSI. Run the AMX as the only gamemode on an isolated localhost test server. Expect 67 `PASS` lines and `[MOCK] END failures=0`. The test runs both commands against all 1,812 indices and checks special actions, player selection, chat messages, range, restrictions, the sync request and cancellation. Use two clients to verify the visual result.

## Two-player check

1. Put A and B on foot in the same interior and virtual world, within 15 meters. B plays a looping wave such as `ON_LOOKERS / wave_loop`.
2. A enters `/animinfo B_ID` followed by `/copyanim B_ID`, replacing B_ID with the player's number.
3. B stops waving. A should keep waving. Verify A's animation from B's screen. A third player without the ASI can check it as well.
4. A presses Space (sprint on foot by default), enters `/lastanim`, then `/stopanim`. Confirm the gesture stops on both screens.
5. Repeat from outside the radius, in a different world, in a vehicle and during a restricted action. No copy should start. Reconnecting should clear the last saved animation.

The module uses the index and name reported to the server. It loops the gesture in place at a speed of 4.1 with forced sync to streamed players. Original timing, props and speed may differ. The streaming check does not detect intervening walls.

SA-MP API references on open.mp · [indices](https://open.mp/docs/scripting/functions/GetPlayerAnimationIndex) · [names](https://open.mp/docs/scripting/functions/GetAnimationName) · [sync](https://open.mp/docs/scripting/functions/ApplyAnimation) · [keys](https://open.mp/docs/scripting/resources/keys) · [animations](https://open.mp/docs/scripting/resources/animations).
