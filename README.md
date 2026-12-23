# Heartbound - Relationships for OStim Standalone

Source code of **Heartbound**, a Fable-style relationship system for Skyrim SE 1.5.97 and AE 1.6.x (one DLL for both) and OStim Standalone.

Current version: **1.1.0** (friendship, six new personalities, rumours with Legende, "Prepare to uninstall").

Copyright (C) 2026 LencevioX. Released under the GNU General Public License v3.0 (see `LICENSE`).
The SKSE plugin is built with [CommonLibSSE-NG](https://github.com/alandtse/CommonLibSSE-NG) (GPL-3.0).

## Contents

| Folder | What |
|---|---|
| `native/` | SKSE plugin `HerzensbandCore.dll` (C++23, CMake, CommonLibSSE-NG) |
| `papyrus/` | Papyrus sources of `Herzensband.esp` (`HB_*.psc`) |
| `view/Herzensband/` | UI pages for Magelight UI / Prisma UI (menu, prompts, HUD) |
| `tools/EspBuilder/` | Mutagen-based builder for `Herzensband.esp` |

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

## Mod page

Download, requirements and installation: see the Nexus Mods page of Heartbound.
