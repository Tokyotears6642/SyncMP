# SyncMP 1.4.5

**By [Tokyotears6642](https://github.com/Tokyotears6642)** · GTA San Andreas + SA-MP

**Source available for noncommercial use** · [License and distribution](#license-and-distribution)

[Español](README.md) · [Contributing and building](CONTRIBUTING.en.md) · [Downloads](https://github.com/Tokyotears6642/SyncMP/releases) · [Discord: updates](https://discord.gg/UA5NXUMsGR)

SyncMP is an ASI plugin for managing character-specific custom models in SA-MP, organizing local asset packs and accessing animation and interface tools. It displays custom skins, vehicles, weapons and accessories without replacing the original game files.

## Installation

1. Use 32-bit GTA San Andreas 1.0 US, a compatible ASI loader and SA-MP. The recognized SA-MP client builds are 0.3.DL-1, 0.3.7-R1, 0.3.7-R3-1 and 0.3.7-R5-1.
2. With the game closed, download [SyncMP.asi](https://github.com/Tokyotears6642/SyncMP/releases/latest/download/SyncMP.asi) and [SHA256SUMS.txt](https://github.com/Tokyotears6642/SyncMP/releases/latest/download/SHA256SUMS.txt). In PowerShell, you can verify the file with `Get-FileHash .\SyncMP.asi -Algorithm SHA256` and compare the hash with the one in the release.
3. Copy SyncMP.asi next to gta_sa.exe. Disable CodsMP and CodsMP_Autos if installed to avoid conflicts.
4. Join a server and press **F9** or type **/syncmp**. SyncMP creates its configuration and folders when it first recognizes SA-MP.

To update, close the game and replace only the ASI. Keep SyncMP.ini and the SyncMP folder to preserve your settings and library. To uninstall, remove SyncMP.asi while the game is closed.

## Model library

Create matching DFF and TXD file pairs with the same base name. The character name and server address below are examples. Paths are relative to the game folder.

```text
SyncMP/
  Characters/
    Alex_Example/
      Skins/
        default.dff
        default.txd
        46.dff
        46.txd
        formal.dff
        formal.txd
      Vehicles/
        sultan.dff
        sultan.txd
      Weapons/
        deagle.dff
        deagle.txd
      Accessories/
        watch.dff
        watch.txd
        watch.ini
  Global/Vehicles/infernus.dff
  Global/Vehicles/infernus.txd
  Plates/DEMO-123_sultan.dff
  Plates/DEMO-123_sultan.txd
  Servers/localhost_7777/Characters/Alex_Example/Skins/46.dff
  Servers/localhost_7777/Characters/Alex_Example/Skins/46.txd
  Covers/
  Exports/
  Inbox/
  Packs/
```

- Skin selection uses the current ID (for example, `46`) and falls back to `default` when the pair is missing. Select an alias such as `formal` with `/syncoutfit formal`.
- For the same asset key, precedence is Servers, Characters, Players, Packs and legacy folders. Global acts as a fallback. Lookups are case-insensitive and treat spaces and underscores equivalently.
- Vehicles can be selected by driver and internal model name, or by license plate. When plate matching is enabled, a specific plate takes precedence over the driver. With persistence enabled, each client remembers the last driver it saw while the vehicle is loaded. A standalone TXD can also replace identically named textures.
- Weapons support internal names and IDs (for example, `deagle` or `24`).
- Accessories support up to 16 simultaneous objects per character. Use the menu to adjust their HAnim bone, position, rotation and scale. Local adjustments are saved in Settings/Accessories.
- The library reindexes files every 4 seconds by default. Use `/rld` to reload manually. The cache budget and expiration are configurable through the menu.

Replacements are visual. Every PC needs its own files and matching rules to display the same appearances. Manual outfit changes affect your own screen. Vehicles retain the game's physics, collision and ID. Moving parts, damage and tuning require compatible model hierarchies and materials.

The viewer allows you to inspect, rotate, zoom with the mouse wheel and compare models. It supports TXD textures using DXT1, DXT3 and DXT5.

### A single patrol car with Mod Loader

Keep your usual `copcarla` in Mod Loader. For the Los Santos police car (596) with plate `LSPD-123`, put the replacement in these two files and run `/rld` after changing the library.

```text
SyncMP/
  Plates/
    LSPD-123_copcarla.dff
    LSPD-123_copcarla.txd
```

Enable `Vehicles=1` and `MatchPlate=1` under `[SyncMP]`. Matching uses the vehicle model and the plate text sent by SA-MP. A 3D label alone cannot supply that text. Other plates follow the normal driver and global rules. Without a matching rule, GTA draws the car loaded by Mod Loader. If the geometry is already correct and only the livery differs, a TXD alone replaces matching texture names on the native model.

Version 1.4.3 recognizes `body` and `buda` meshes directly under `chassis_dummy`. Full car replacements use GTA's vehicle material setup and update reflections with local lighting. Matching wheels keep the scale of the car already in memory. F9 preserves decal colors and uses a neutral preview for the four variable paint channels. To compare in game, use the same paint, weather, time and graphics settings. Check the load status in `SyncMP/SyncMP.log` if the base model is still visible.

### Troubleshooting vehicles

With the game closed, replace `SyncMP.asi` and restart GTA. The `/rld` command reloads your library, not the plugin. Open **F9**, rotate the car and check the cabin and all four wheels. The preview draws glass separately and raises the preview limit to 600,000 triangles. In game, SyncMP uses the front and rear sizes in `data/vehicles.ide` to correct wheel scale on compatible cars. GTA keeps control of tuning parts, seats and character animations.

If you still see an empty cabin or a warning such as `0x6E7`, compare the same vehicle with its replacement disabled in F9. Try it stock and with the same upgrade. Report the base model, part, SA-MP version and which combination triggers the issue. A DFF must include the interior geometry. File size alone cannot tell you whether it does.

## Local packs

You can build a package in the game without installing Python. Each package belongs to one character. To share just one vehicle, select it under **Autos**.

1. Open **F9 → Paquetes → Crear paquete** (Packages → Create package) and choose one character from your library.
2. Select individual skins, vehicles, weapons and accessories to include.
3. Enter the package name, author and version. Optionally, choose a JPG or PNG cover of up to **2 MiB** from `SyncMP\Covers`.
4. Review the size and click **Exportar .syncpack** (Export .syncpack). Use **Abrir Exports** to find the file in `SyncMP\Exports`. Share just that file with your friend. If the name already exists, SyncMP saves a numbered copy.

![Creating a vehicle package in F9](docs/crear-paquete.png)

**To receive a package**, copy the `.syncpack` to `SyncMP\Inbox`, type `/rld` and open **F9 → Paquetes → Instalar paquetes** (Packages → Install packages). Click **Instalar** next to the file and confirm if you trust its source. Check the nickname before replacing a package. Existing files for the same model in **Characters** or **Servers** still take priority.

The native exporter creates an uncompressed ZIP (Store method). Limits are **80 MiB per .syncpack archive**, **64 MiB of total content** and **32 MiB per resource**. Recipients need **SyncMP 1.4.0 or later** to install large packages. SyncMP does not send packages to other players.

You can also create, verify and manage packs with the Python 3.11 CLI. From the repository root:

```powershell
$R = "C:\Games\GTA San Andreas\SyncMP"
py -3.11 service/syncmp.py --root $R pack-skin "model.dff" "texture.txd" "Alex.syncpack" --nick Alex_Example --name Skin --author Example --version 1.0
py -3.11 service/syncmp.py --root $R inspect "Alex.syncpack"
py -3.11 service/syncmp.py --root $R install "Alex.syncpack" --consent
py -3.11 service/syncmp.py --root $R list
```

Adjust paths and names to your files. To update an installed pack, use `install` with `--consent --update`. To remove it, use `remove Alex_Example`. Packs with a legacy external origin remain inactive and protected from replacement. Explicitly remove them before replacing them with local packs.

## Animations

Open **F9 → Animaciones** or type `/animsync`. Search for a name, library or ID. Choose **Favoritas** to see starred items. Drag the mannequin to rotate it, pause the preview or scrub through the clip. Select **Repetir** to loop a gesture. **Probar en mi personaje** closes the menu and attempts to play the gesture on your character. Space cancels it.

![The F9 animation browser and pose preview](docs/animaciones.png)

| Source | What you can do |
| --- | --- |
| SA-MP IDs 1–1812 | Identify all 1,812 entries and play 611 on-foot gestures by default. Objects, vehicle tasks and other reserved states remain identifiable. |
| 19 special actions | Inspect the action name and code. Twelve have a visual equivalent, including dancing, smoking and phone calls. No inventory, restraints, effects or gameplay flags are transferred. |
| Adults, local IDs 2001–2040 | All 40 additional clips from `BLOWJOBZ` and `SNM` depend on the installed game libraries. They have no standard SA-MP ID. |
| Cinematics, local IDs 3001–3974 | Browse all 974 entries. The preview supports 548 human clips on the tested installation. Cutscene tasks are never applied to the player. |

The preview reads your local GTA files and uses a generic 3D mannequin. The installation tested also supported 1,715 native previews and all 40 additional clips. Some entries only animate faces, hands or objects. Mod Loader replacements with the same library and clip name are resolved in the running game. A custom file installed on another PC is not transferred.

| Command | Function |
| --- | --- |
| `/animsync` | Open the animation catalog. |
| `/playanim ID` | Play an enabled gesture by catalog ID. Try `/playanim 945` to wave. |
| `/copyanim` | Copy the closest supported gesture within 15 meters. |
| `/copyanim ID` | Copy the specified player's animation within 15 m while on foot. |
| `/animinfo [ID]` | Inspect the specified player or the nearest player. Enter your own ID to check yourself. |
| `/lastanim` | Replay the last copied animation. |

**Try it with a friend.** If player 24 is waving, enter `/animinfo 24`, then `/copyanim 24`. Your friend can stop waving. Press Space to cancel your copy and use `/lastanim` to replay it.

**In a crowd.** With an ID, SyncMP checks only that player. Without an ID it skips players who are idle or performing unsupported actions. Running `/animinfo` without an ID still inspects the nearest visible player.

**If copying fails.** Run `/animinfo 24` to check player 24. With no animation ID or an idle report, the client also checks visible animation layers. A missing character, a different interior, distance, an unavailable library and an unsupported animation have separate messages. The ID in `/copyanim` is a player ID. The ID in `/playanim` is a catalog number.

**Local preferences.** Stars are stored in `SyncMP/Settings/AnimationFavorites.txt`. In the optional `SyncMP/Settings/Animations.txt` add one line per change, e.g. `-945` to disable the wave or `+926` to allow a cowering gesture. Use `/rld` to reload. Only the optional sets 383–384, 606–608, 841–842, 851–852 and 925–931 can be added. The file cannot override server rules.

**With the Pawn module.** The server applies the copied gesture so nearby players can see it even without the ASI. Press Space (sprint on foot) or use `/stopanim` to cancel. See the [server integration guide](server/README.en.md) to enable this mode.

**Other servers.** SyncMP recognizes a selection of roleplay gestures. The ASI plays the gesture locally and leaves the server's `/stopanim` command intact. Visibility to others depends on server and client synchronization. Only use it where allowed. Falling, death and driving states are excluded.

## Local data

Chat logging to `logs` is on by default. To disable it, set `Enabled=false` under `[ChatLogging]` in `SyncMP.ini`. Review logs before attaching them to a bug report. SyncMP has no external model sharing service.

Once per game session, after connecting to a server, SyncMP anonymously checks the latest public version through GitHub REST: `GET /repos/Tokyotears6642/SyncMP/releases/latest`. It requests release metadata only; it does not upload files or install updates automatically. When offline, it displays a neutral message. To disable the check, set `CheckUpdates=0` under `[SyncMP]` in `SyncMP.ini`. Updates are also announced on [Discord](https://discord.gg/UA5NXUMsGR).

The distribution omits game imagery and assets. To use your own viewer background, save a headerless, top-down 612 × 432, 24-bit BGR image as `SyncMP/Settings/castillo.bgr`.

## Client commands

| Command | Function |
| --- | --- |
| F9 / `/syncmp` | Open or close the menu. |
| `/syncoutfit formal`, `/syncoutfit auto` | Select an outfit or restore automatic skin selection. |
| `/syncskin [nick or ID]` | Check the skin ID of a character in range. |
| `/syncmodel Alex_Example formal`, `/syncmodel Alex_Example off` | Apply or remove a local appearance override. |
| `/model name`, `/model off` | Select your own model or restore automatic selection. |
| `/fmodel player model`, `/fmodel player off` | Select or restore another player's local model. |
| `/pedmodels`, `/cmodels`, `/carpreview sultan` | Open the character, library or vehicle viewer. |
| `/rld`, `/reloadmodels`, `/syncreload` | Reload settings and catalog. |
| `/syncoff`, `/syncdebug` | Toggle model replacements and display diagnostics. |
| `/skinid player`, `/modelinfo ID` | Inspect skin and model information. |
| `/optim 0-3`, `/cachereloading` | Configure inactive model unloading and change monitoring. |
| `/phoneanim on`, `/phoneanim off` | Toggle the visual phone animation in a vehicle. |
| `/debuglog`, `/fastquit`, `/sq` | Toggle detailed logging, enable quick exit or request a normal shutdown. |

Close the chat input or an open dialog before using F9. Settings can be changed and saved through the menu. Some features depend on the client version. Commands previously registered by other plugins may retain their own behavior.

## Settings, privacy and diagnostics

- SA-MP handles F7 and F8 even when the menu is open. Use F8 for native screenshots. SyncMP ignores the old [BetterScreenshots] section. F10 temporarily hides UI elements. The initial frame limit is 60 FPS.
- Edit `SyncMP.ini` while the game is closed or save settings through the configuration menu. `SafeMode=1` suspends replacements and the viewer. `LegacyFolder=0` stops SyncMP from reading custom_models.
- If the menu does not work, check `SyncMP-inicio.log` next to gta_sa.exe and `SyncMP/SyncMP.log`. Look for Runtime activo, Interfaz lista and OK /syncmp.
- Use trusted asset files and follow your server's rules.

## License and distribution

You may use, modify and share SyncMP's original code and compiled builds, including `SyncMP.asi`, for noncommercial purposes under the [PolyForm Noncommercial License 1.0.0](LICENSE). Selling SyncMP or a modified version, bundling it in a paid modpack or using it as part of a commercial service requires separate permission from the rights holders.

When sharing a copy, include the [license](LICENSE) or its [official URL](https://polyformproject.org/licenses/noncommercial/1.0.0) and the copyright notice in [NOTICE](NOTICE). Keep the applicable [third-party notices](vendor/NOTICES.txt) for any components you distribute.

Dependencies retain their own licenses. The SyncMP license grants no rights to GTA, SA-MP or any models and textures someone includes in a `.syncpack`.

## Development

The [build and contribution guide](CONTRIBUTING.en.md) covers building the x86 ASI and running local tests. Third-party notices are available in [vendor/NOTICES.txt](vendor/NOTICES.txt).
