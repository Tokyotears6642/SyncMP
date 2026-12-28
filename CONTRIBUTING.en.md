# Contributing to and building SyncMP 1.4.5

[Español](CONTRIBUTING.md) · [Back to README](README.en.md)

## Requirements

- Windows with Visual Studio Build Tools and the Desktop development with C++ workload, MSVC x86/x64 tools and Windows SDK. The ASI is built as an x86 DLL, even on 64-bit Windows.
- Git, to fetch the pinned plugin-sdk and SAMP-API revisions.
- Python 3.11 for local tests and the package tool.

## Building

Clone the repository in PowerShell and run the scripts from its root:

```powershell
git clone https://github.com/Tokyotears6642/SyncMP.git
cd SyncMP
.\dependencias.cmd
.\build.cmd
```

`dependencias.cmd` prepares dependencies under ref. `env.cmd` configures the 32-bit compilation tools. Use a normal terminal or an x86 developer shell. The build uses C++ with MSVC's `/std:c++latest` mode and the static `/MT` runtime.

The distributable output is `build/SyncMP.asi`. Use `build/headers.txt` to inspect the binary's architecture and dependencies. For a clean rebuild, remove only the generated build folder and rerun build.cmd. To test the ASI in the game, copy the new binary next to the executable in your test installation while the game is closed.

The package CLI can also run directly from source:

```powershell
py -3.11 service/syncmp.py --help
```

Optionally, `build_service.cmd` builds a standalone CLI distribution with PyInstaller in `build/dist/SyncMP`.

## Testing

```powershell
.\tests\test_local.cmd
```

This script checks character- and server-specific library selection, vehicle persistence, configuration migration and local packs. It requires x86 C++ and Python 3.11. You can also run the C++ package tests or Python CLI tests separately:

```powershell
.\tests\test_packs.cmd
.\tests\test_updates.cmd
.\tests\test_input.cmd
.\tests\test_vehicle_draw.cmd
.\tests\test_showroom_vehicle.cmd
py -3.11 -m unittest discover -s service -p test_syncmp.py
```

### Animation checks

The build includes the identifier table in `src/anim_catalog.inc`. It needs no game files. To audit that table, provide a directory with GTA SA and a plain text list of 1,812 lines in `ID LIBRARY clip` format. Run `py -3.11 tools/animation_catalog.py "GTA_PATH" "ids.txt" --check`. Only metadata belongs in Git. Keep animation files and models local.

After the local suite, run `.\build\local-test\anim_preview_test.exe "GTA_PATH"` with an installation containing the original animation archives and SA-MP. Check F9 search, favorites after reopening, Space and `/stopanim`, and verify the result with two clients. Inspect IDs 0 and 1003, distance 15 m, a nearby idle player, a phone call and an object-only ID. Keep client rules and the [optional Pawn tests](server/README.en.md) aligned.

The vehicle draw script also runs `vehicle_lighting.cpp`. It checks chassis aliases, shared wheels, reflection coefficients and callback order with simulated RenderWare calls. Test a DFF/TXD pair through Mod Loader and then by plate with the same camera, paint, time and weather. Include two cars sharing a model in different lighting, a mismatched plate and a TXD-only replacement. Record any graphics plugins in use.

For vehicle changes, run both vehicle tests. They cover native tuning attachments, changes during drawing, wheel scaling, glass depth, render state restoration and a synthetic 467,500-triangle preview. In game, compare the same car with and without a replacement, before and after tuning and after streaming it back in.

The input test uses a hidden window to check that SA-MP receives F7 and F8 events exactly once, even with the menu open. It also verifies F9 and chat logging.

For exporter changes, check individual asset selection from one character, metadata, the optional JPG/PNG cover of up to 2 MiB and ZIP Store export. Verify the limits of 80 MiB per archive, 64 MiB of total content and 32 MiB per resource, and local installation through Inbox. Large packages require recipients running SyncMP 1.4.0 or later. The [usage guide](README.en.md#local-packs) covers manual sharing.

`tests\test_updates.cmd` checks release metadata handling. When changing this flow, preserve the anonymous check once per session after connecting, the `CheckUpdates=0` opt-out under `[SyncMP]`, the neutral offline message and the absence of uploads and automatic installation.

Local tests use synthetic assets. For changes affecting rendering, animations, input or client-specific patches, test the ASI in GTA SA 1.0 US and the corresponding SA-MP client build. Report the client versions tested and the observed behavior.

## Source layout

| Path | Contents |
| --- | --- |
| src/main.cpp and src/client.cpp | Initialization, commands and SA-MP integration. |
| src/actors.cpp and src/library.hpp | Asset replacement and selection. |
| src/copyanim.cpp, src/copyanim.hpp and src/gesture_ids.inc | Gesture selection, playback ownership and cancellation. |
| src/menu.cpp | Interface and visual catalog. |
| src/roleplay.cpp, src/gameplay.cpp and src/compat.cpp | Gameplay and compatibility features. |
| src/packs.cpp and service/ | Package reading, validation and local CLI. |
| config/SyncMP.ini | Default configuration. |
| tests/ | Reproducible library and package tests. |
| server/ | Pawn animation integration. |

## Submitting a contribution

By submitting original code, you agree to share it under SyncMP's [PolyForm Noncommercial License 1.0.0](LICENSE). If you include third-party code, identify its source and license and check that you have permission to distribute it in this project.

If you change animation handling, run the [Pawn test](server/README.en.md#automated-test) as well. The client table lists names and indices from the [open.mp animation reference](https://open.mp/docs/scripting/resources/animations). Use SA-MP identifiers and check each against its library. Animation assets remain in the game.

1. Open an issue or clearly describe the behavior you wish to change.
2. Work on a branch and limit changes to the subject of your contribution. Preserve game version checks and failure handling.
3. Build the x86 ASI and run the relevant tests. Update the Spanish and English documentation when usage changes.
4. Open a pull request with reproduction steps, the tested client versions and the test results.

For bug reports, include the SyncMP, GTA SA and SA-MP versions, affected commands, reproduction steps and other installed plugins that may influence the behavior. Include relevant excerpts from logs with personal and private server data removed.

Use synthetic test assets or assets you are authorized to share. Exclude game binaries, private DFF/TXD files, screenshots containing private information, complete logs, personal configurations and credentials. Preserve the third-party notices in [vendor/NOTICES.txt](vendor/NOTICES.txt).
