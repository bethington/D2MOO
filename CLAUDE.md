# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

D2MOO (Diablo II Method and Ordinal Overhaul) is a re-implementation of Diablo II's game engine coupled with patching facilities for modders. It uses D2.Detours to intercept LoadLibrary calls and replace/patch original DLLs with reimplemented versions. The project stays close to the original game behavior and intentionally does not fix known game bugs.

**Target Version:** Project Diablo 2 (built on 1.13c) exclusively. Multi-version support (1.00/1.10f/1.14d) was removed.
**Platform:** Windows 32-bit only (x86)

## Build Commands

```sh
# Clone with submodules (required for D2.Detours, doctest, imgui, squall)
git clone --recursive <repo>
# Or update submodules after clone
git submodule update --init --recursive

# Configure (VS2019, VS2022, or ninja presets available)
cmake --preset VS2022

# Build
cmake --build --preset VS2022 --config Release

# Run tests
ctest --preset VS2022 --config Release --extra-verbose

# Install
cmake --build --preset VS2022 --config Release --target install
```

**Build directory:** `out/build/VS2022/`
**Install directory:** `out/install/VS2022/`

Key CMake options:
- `D2MOO_ORDINALS_VERSION` - Hardcoded to "1.13c" (PD2); no longer a cache option
- `D2MOO_BUILD_TESTS` - Enable unit tests (doctest framework)
- `ENABLE_D2DETOURS_EMBEDDED_PATCHES` - Include patching code

## Architecture

### Core Components
- **D2Common** - Core game mechanics (items, units, collision, DRLG level generation, pathfinding). Largest module, most complete.
- **D2Game** - Game state, server logic, quests, skills, AI, unit control
- **D2.Detours** (submodule) - DLL patching/hooking infrastructure

### Supporting Libraries
- **D2CommonDefinitions** - Header-only shared definitions, constants, structs
- **Fog** - Utility library (memory, strings, math, logging, Excel file parsing)
- **Storm** - Wrapper around squall library for resource access
- **D2Debugger** - Optional ImGui-based runtime debugger (`-debug` flag or `D2_DEBUGGER=1` env var)
- **D2Lang, D2CMP, D2Hell, D2Net, D2Gfx, D2Win, D2Sound, D2MCPClient** - Other game subsystems (partial implementations)

### Patching System
Located in `D2.Detours.patches/VERSION/`:
- Each DLL has a `NAME.patch.cpp` defining which ordinals to patch
- `GetPatchAction()` returns: `FunctionReplaceOriginalByPatch`, `FunctionReplacePatchByOriginal`, `PointerReplace*`, or `Ignore`
- Patching is bidirectional and opt-in per function

### Live-game patch system (D2Debugger, runtime — distinct from the above)
`source/D2Debugger/` carries a **runtime** patch system for development work: a
uniform, listable, toggleable set of behaviour changes applied to the *running*
game, config-driven via `d2patches.json`. Full docs: `doc/Patching.md`
("Live-game patch system"); worked config: `conformance/tools/d2patches.example.json`;
launcher: `conformance/tools/launch_profile.ps1`.
- Descriptor + API: `include/D2Debugger.patch.h`. Each `D2Patch` has a **stage**
  (early/modules/runtime) and an Apply/Revert pair. Prefer an **API seam** (works
  on stock and reimplemented `Game.exe` alike); the byte-patch fallback verifies
  original bytes + a build fingerprint and **refuses** on mismatch (a refusal is a
  reported state, never a silent no-op).
- Pure config layer `src/D2Debugger.patchconfig.{h,cpp}` is unit-tested with no
  game: `ctest -R D2DebuggerPatchTests` (needs `-DBUILD_TESTING=ON`).
- Shipped patches: `multi_instance` (D2gfx `FindWindowA("Diablo II")` seam),
  `exception_passthru`, `anti_anti_debug` + `wait_for_debugger`, `force_windowed`,
  `focus_nopause`, `force_load_dlls`, `virtual_clock`, `diag_capture`.
- **Instance slots**: the DLL claims the lowest free slot; **slot 0 keeps the
  legacy ports 8790 (control) + 8791 (audio stream) + `imgui.ini` + crash dir
  exactly** (existing tooling untouched). Ports step by **10** per slot (slot 0
  owns two adjacent ports, so a stride of 1 would collide slot 1's control with
  slot 0's audio) → slot N gets control `:8790+10N`, audio `:8791+10N`,
  `imgui.N.ini`, `crashes.N`.
- **Profiles** select alternate binaries; the launcher picks `Game.exe`, the DLL
  redirects the rest in-process. Identity is the **content hash**, not the label —
  `GET /instance` reports what actually loaded and flags drift.
- HTTP (on `8790+slot`): `GET /patch/list`, `POST /patch/enable|disable`,
  `GET /instance`, `GET /patch/diag`, `POST /clock`.

## Code Conventions

### Style
- **Indentation:** Tabs, size 4
- **Type naming:** Fortification/community style — bare PascalCase, no `D2` prefix, no `Strc` suffix (e.g., `UnitAny`, `Game`, `Room1`/`Room2`, `StatList`). Community-canonical names win where they exist; `…Txt` = data-table row, `…Data` = per-unit payload. Full old→new ledger: `conformance/naming_simplification_map.json`; standard: `doc/NamingSimplification.md`
- **Function naming:** `<COMPONENT>_<Action>()` uppercase (e.g., `DUNGEON_GameToClientCoords()`)
- **Calling conventions:** `__stdcall`, `__fastcall` for Windows DLL compatibility
- **Ordinals:** Functions reference ordinals in comments like `#10892`

### Reverse-Engineered Code
Some code uses generic parameter names (`a1`, `a2`, ...) from reverse engineering tools. These are gradually cleaned up to use meaningful names.

### Module Structure
```
ModuleName/
├── include/           # Public headers
├── src/               # Implementation
├── definitions/       # .def files for ordinal exports per version
├── tests/             # Unit tests (doctest)
└── statictests/       # Compile-time struct layout checks
```

## Testing

- **Framework:** doctest (header-only)
- **Run single test:** Build the test executable and run with doctest filters
  ```sh
  D2CommonTests.exe --test-case="*TestName*"
  ```
- **Static tests:** Compile-time `static_assert` checks for struct layouts

## Key Subsystems

**D2Common:**
- `DataTbls/` - Static game data tables (items, monsters, skills)
- `Drlg/` - DRLG (procedural level generation)
- `Path/` - Pathfinding (A*, IDA*, wayfield)
- `Units/` - Entity management (Player, Monster, Item, Object)

**D2Game:**
- `GAME/` - Game state, client management
- `QUESTS/` - Quest logic organized by act (Act1-5)
- `SKILLS/` - Skill implementations
- `MONSTER/` - Monster AI and spawning
- `AI/` - Monster behavior

## Coordinate System

Game uses two coordinate systems (see `doc/Coordinates.md`):
- **Game coordinates:** Tile-based grid, 8 subtiles per floor tile, 16-bit fixed point precision
- **Client coordinates:** Dimetric (isometric) projection for rendering
- Convert with: `DUNGEON_GameToClientCoords()`, `DUNGEON_ClientToGameCoords()`

## Debugging

- Use Visual Studio with Microsoft Child Process Debugging Power Tool (original game spawns as child process)
- Symbols available only for functions patched with `FunctionReplaceOriginalByPatch`
- Runtime debugger: Start with `-debug` flag or `D2_DEBUGGER=1` environment variable
