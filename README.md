# Heartbound - Relationships for OStim Standalone

Source code of **Heartbound**, a Fable-style relationship system for Skyrim SE 1.5.97 and AE 1.6.x (one DLL for both) and OStim Standalone.

Current version: **1.3** (new: pick the voice per person on their page in the Heartbound menu; 1.2.9: fix: relationships no longer grow too fast with SkyrimNet, Awwww or Post-Scene Aftercare; 1.2.8: fix: hugs and kisses find scenes in Auto mode with no scenes picked by hand; setting "The menu pauses the game" (off for Skyrim Souls RE); Stress and Fear goes further (a no stings, a yes eases it, grief), setting for intimate scenes; optional links to Beeing Female NG and SLO Aroused NG (read only); 1.2.7: translations through Polyglot (optional), German translation; optional links to OSL Aroused, OStim Afterglow & Desires, Post-Scene Aftercare, SkyrimNet and Realmforge; hugs, kisses and dances lock OStim's scene menu; futa characters get the matching part; fixes: freeze with the favorites menu, missing first subtitle, English game taken for Chinese; 1.2.6: strangers' lines voiced, E stays working after a hug from the quick dialogue, "Pause Heartbound" first in the H menu, own quick dialogue key, scars vs. war paint and makeup, no questions while a game menu is open, note when the voice files are missing; 1.2.5: clothing from other mods counts (ORF / SexLab Aroused keywords, `Outfits/*.json`, how revealing an outfit is); Fertility Mode Reloaded, Sleep in Bed SKSE and OSpotlight supported; drop-ins for other mods: `Profiles/*.json` and `DateSpots/*.json`; Heartbound Profile Editor; translations also as `.txt`; fixes: crash before the main menu with a broken OStim scene file, "Covered in blood" that never went away, Dirt and Blood's dirt stages, "no starting animation found", Chinese detection; 1.2.4: fix: the left hand can cast and block again after the Heartbound menu on keyboard and mouse; optional links to Awwww - Interactive Touch and OVirginity Reflowered; 1.2.3: fixes: no free camera (tfc) left on after OStim scenes, the menu opens again after someone talks to you, a question that never appeared no longer keeps the controls locked; setting for who gets "About us..." in Skyrim's dialogue; Chinese translation; 1.2.2: start-up fix: menus and the per-second pass start only once the first save or new game is loaded; 1.2.1: plugin header fix: Herzensband.esp loads on 1.5.97 / older 1.6 without BEES; 1.2.0: translatable, OStim On Demand link, quiet during quest scenes, cutscenes and other mods' windows, "Pause Heartbound", Fable-style gift cooldown).

Copyright (C) 2026 LencevioX. Released under the GNU General Public License v3.0 (see `LICENSE`).
The SKSE plugin is built with [CommonLibSSE-NG](https://github.com/alandtse/CommonLibSSE-NG) (GPL-3.0).

## Contents

| Folder | What |
|---|---|
| `native/` | SKSE plugin `HerzensbandCore.dll` (C++23, CMake, CommonLibSSE-NG) |
| `papyrus/` | Papyrus sources of `Herzensband.esp` (`HB_*.psc`) |
| `view/Herzensband/` | UI pages for Magelight UI / Prisma UI (menu, prompts, HUD) |
| `tools/EspBuilder/` | Mutagen-based builder for `Herzensband.esp` |
| `data/` | Drop-in examples shipped in the download: `Outfits/` (clothing values for other mods), `Profiles/`, `DateSpots/` with their READMEs |
| `tools/ProfileEditor/` | Heartbound Profile Editor (C#, Windows Forms; `build.ps1` compiles it with the .NET Framework compiler) |
| `lang/` | Translation kit: `TEMPLATE.json` / `TEMPLATE.txt` (all texts), `CHINESE.txt`, `README-Translators.txt`, MCM files `Interface/Translations/Herzensband_<LANGUAGE>.txt` |

## Building the SKSE plugin

Requirements: Visual Studio 2022 Build Tools (C++), CMake 3.21+, Ninja, a prebuilt CommonLibSSE-NG with
spdlog, fmt and DirectXTK (vcpkg, `x64-windows-static`).

`native/CMakeLists.txt` expects `DIAG` to point to a folder that holds the CommonLibSSE-NG headers in
`DynamicWind-Audit/SDK-Source` and its build in `DynamicWind-Audit/Native-Build`. Adjust the paths
at the top of the file to your own CommonLibSSE-NG setup, then:

```
cmake -S native -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DDIAG=<your folder>
cmake --build build
```

## Translating

See `lang/README-Translators.txt`. Translations go to `Data/SKSE/Plugins/Herzensband/Translations/<LANGUAGE>.json` or `<LANGUAGE>.txt` (English<TAB>translation, like MCM files)
(the word Skyrim uses as `sLanguage`); the MCM page uses `Data/Interface/Translations/Herzensband_<LANGUAGE>.txt`.

## Mod page

Download, requirements and installation: see the Nexus Mods page of Heartbound.
