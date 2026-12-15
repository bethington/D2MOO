# Patching

There are many ways to patch an executable.
By default D2MOO is based on [D2.Detours](https://github.com/Lectem/D2.Detours) but you could use your own patching mechanism if needed.

## Overview

Diablo II does not load all its `.dll`s on startup.
This means we either need to force it to load its `.dll`s, or patch them as soon as they are loaded. The second approach is the one used by *D2.Detours*.

When *D2.Detours* is injected into the process, it patches the [`LoadLibrary*`](https://learn.microsoft.com/en-us/windows/win32/api/libloaderapi/nf-libloaderapi-loadlibraryw) functions. This way we may act on any `.dll` loaded into the process.

When a `.dll` load attempt is made, we complete the load then patch all newly loaded `.dll`s before returning control to the process. This means we load both the original and patch `.dll`s, and both can call each other.

![Patching Overview](assets/draw.io/PatchingOverview.drawio.svg)

## Patch actions

Each `.dll` in D2MOO exposes a few functions needed to list what functions/pointers needs to be patched. This is located in the [D2.Detours.patches](../D2.Detours.patches/1.13c) folder.

The functions to be implemented (and exported) are the following:

```cpp
extern "C" {
	typedef int(__cdecl* GetIntegerFunctionType)();
	typedef PatchAction (__cdecl *GetPatchActionType)(int ordinal);
	typedef ExtraPatchAction* (__cdecl* GetExtraPatchActionType)(int extraPatchActionIndex);
}

// Must be exposed by the patch dll and return the 1st ordinal to patch
GetIntegerFunctionType GetBaseOrdinal;
// Must be exposed by the patch dll and return the last ordinal to patch
GetIntegerFunctionType GetLastOrdinal;
// Must be exposed by the patch dll and return the action to take for a given ordinal
GetPatchActionType GetPatchAction;

// Must be exposed by the patch dll if extra patches are needed
GetIntegerFunctionType GetExtraPatchActionsCount;
// Must be exposed by the patch dll and return the action to take for a given extra action index
// Note that the returned pointer must be valid until the end of the patching, and not be reused between GetExtraPatchAction calls since we will fill the detouredPatchedFunction field.
GetExtraPatchActionType GetExtraPatchAction;
```


Each `.dll` has its own `NAME.patch.cpp` file containing such functions, which will return for each ordinal (or address), a `PatchAction` (or `ExtraPatchAction`):

```c
enum PatchAction {
	FunctionReplaceOriginalByPatch,
	FunctionReplacePatchByOriginal,
	PointerReplaceOriginalByPatch,
	PointerReplacePatchByOriginal,
	Ignore
};


struct ExtraPatchAction {
	size_t originalDllOffset;
	void* patchData;
	PatchAction action;
	void* detouredPatchedFunction; // Filled with new address of the original function. You can use it to call the old function from your patch.
};
```

As can be seen, we can patch both ways, this is required because we do not want the patch .dll to call its own functions by default. Each patch must be opt-in.

## Patching a .dll with another name

By default, patch `.dll`s will be used to patch the original `.dll` with the same name.
It is however possible to override this by providing a `NAME.patch.rc` file containing the following resource:

```rc
NameOfModuleToPatch 256 { L"OTHERDLLNAME.dll\0" }
```

For example the `D2Debugger.dll` compiles `D2Debugger.patch.rc` which has the resource `NameOfModuleToPatch 256 { L"D2Game.dll\0" }`, because it currently hooks into the `D2Game.dll` functions.

# Live-game patch system (D2Debugger)

The mechanism above is *build-time* patching: which ordinals a patch `.dll`
replaces is decided when D2MOO is compiled. Separately, `D2Debugger.dll` carries
a **runtime** patch system for development work — a uniform set of behaviour
changes applied to the *running* game, each one listable, toggleable, and
reported. It is aimed at making a live D2 pleasant to develop against, not at
shipping game changes.

Source lives under `source/D2Debugger/`:

- `include/D2Debugger.patch.h` — the public `D2Patch` descriptor + API
- `src/D2Debugger.patchconfig.{h,cpp}` — the **pure** config layer (parse /
  serialize / profile overlay / redirect resolution), unit-tested with no game
  (`tests/D2DebuggerPatchTests.cpp`, `ctest -R D2DebuggerPatchTests`)
- `src/D2Debugger.patchcore.cpp` — registry, stage-ordered apply, the
  byte-patch guard, content hashing, and this process's **instance slot**
- `src/D2Debugger.profiles.cpp` — in-process binary redirection + hash tracking
- `src/D2Debugger.patches.dev.cpp` / `.patches.debug.cpp` — the patches
- `src/D2Debugger.patchroutes.cpp` / `.patchpanel.cpp` — HTTP + ImGui surfaces

## What a patch is

One `D2Patch` descriptor: an `id`, a category, a one-line summary, a **stage**
(when it can be applied — `EARLY` in `DllMain` before the game initializes,
`MODULES` once the game's DLLs are mapped, `RUNTIME` any time), and an
`Apply`/`Revert` pair. How a patch achieves its effect is not part of the
contract — most go through a Windows **API seam** (so they work identically on
the stock `Game.exe` and on a reimplementation whose RVAs differ), and the ones
that must write bytes at `module+rva` verify the original bytes **and** a build
fingerprint first and *refuse* on a mismatch rather than corrupting an
instruction stream. A refusal is a first-class, reported state — it shows in the
panel and in `GET /patch/list` with the reason.

Shipped patches:

| id | stage | what |
| --- | --- | --- |
| `multi_instance` | early | Run more than one `Game.exe` — answers D2gfx's `FindWindowA("Diablo II")` single-instance check with NULL, scoped to the D2gfx caller only |
| `force_windowed` | early | Appends `-w` to the command line the game parses, so it never seizes the display mode (needed to observe two instances) |
| `focus_nopause` | modules | Keeps the game running when its window loses focus (swallows `WM_ACTIVATEAPP`/`WM_KILLFOCUS` via a subclass) |
| `diag_capture` | early | Records the diagnostics the game already emits (`OutputDebugString`) instead of dropping them |
| `exception_passthru` | early | Lets faults surface: breaks first-chance under a debugger, and stops Fog's modal "Diablo II Exception" box swallowing them |
| `anti_anti_debug` | early | Undoes D2's own anti-debug — openable process DACL + honest `IsDebuggerPresent`/`NtQueryInformationProcess` + scrubbed PEB — so a booted game can be attached to |
| `wait_for_debugger` | early | Blocks before the game starts until a debugger attaches (off by default; depends on `anti_anti_debug`) |
| `force_load_dlls` | modules | Maps every D2 DLL up front so breakpoints and `module+rva` work from the first instruction |
| `virtual_clock` | modules | A deterministic, freezable clock for the game's modules only — fixed epoch ⇒ reproducible seeds; freeze/step for repro (off by default) |

## Configuration

A `d2patches.json` next to `D2Debugger.dll` (i.e. in `build-1.13c\patch\`) or
in the game folder is the boot-time source of truth. See
`conformance/tools/d2patches.example.json` for a fully-worked file. A patch not
named there uses its compiled-in default. Toggling in the ImGui **Patches**
panel or via HTTP rewrites the file (a 3-key-safe serialize, so live edits and
UI toggles do not clobber each other's unrelated keys).

An `EARLY` patch toggled at runtime is **recorded for the next launch** and says
so — it cannot retroactively have been in force when the game booted, and
pretending otherwise is how you conclude a patch is broken when it simply had
not applied yet.

## Instance slots (running two copies)

D2Debugger used to be a singleton by accident: a fixed control port (8790), a
fixed `imgui.ini`, a fixed crash directory. Making a second `Game.exe` possible
therefore had to make those per-instance. At load, the DLL claims the lowest
free **slot** (a named mutex per slot). **Slot 0 keeps every legacy path and the
legacy ports exactly** — all existing tooling that hardcodes 8790 is untouched.
Ports step by **10** per slot (slot 0 already owns two adjacent ports — 8790 for
the control server and 8791 for the audio stream — so a stride of 1 would put
slot 1's control server on top of slot 0's audio stream). Slot N therefore gets
control `:8790+10N`, audio `:8791+10N`, `imgui.N.ini`, and `crashes.N`.
`GET /instance` reports the slot, PID, port, profile, and the content hash of
every loaded component.

## Launch profiles and alternate binaries

A **profile** selects an alternate build per component and can override
patches/options. The **executable** is chosen by the launcher
(`conformance/tools/launch_profile.ps1 -Profile reimpl`) because a running
process cannot redirect its own image; **every other component** (`D2sound.dll`,
`SGD2FreeRes.dll`, any D2 DLL) is redirected **in-process** by intercepting the
loader, so swapping one costs a config line rather than a second copy of the
install. The original install is never modified.

**Identity is the content hash, not the label.** A variant labelled
`reimpl-dev` means something different after every rebuild, so what gets reported
is the SHA-256 of the file that *actually loaded*, next to the hash registered in
the config, plus whether they agree — a drifted variant is visible rather than a
silent difference between two runs that both claim the same label. A variant
must keep the component's file name (put it in its own directory); a profile
that selects a variant which does not exist is a **loud** issue, never a silent
fall-back to stock.

**Load-order limit on the in-process DLL swap (measured 2026-08-09).** The
redirect is a LoadLibrary hook installed in D2Debugger's `DllMain` — and
D2Debugger.dll is itself loaded by D2.Detours as a patch for D2Game/D2Client. So
the swap only catches DLLs that load *after* that point:

- **Works** for DLLs loaded later by game logic — mods like `SGD2FreeRes.dll`,
  `BH.dll`, `PD2_EXT.dll` (verified: SGD2FreeRes swapped, `/instance` reported the
  variant hash, `hashMatches:true`, game stable to menu).
- **Does not work** for the early/core set already mapped before we hook —
  `D2sound.dll`, `Storm.dll`, `Fog.dll`, `D2Win.dll`, `D2gfx.dll`, etc. Swap
  those through **D2.Detours** (which hooks LoadLibrary at injection, before any
  D2 DLL loads — see the `.patch.rc` mechanism above).

**Version tracking works for every component regardless.** When a redirect does
not take, `/instance` still reports the *actually loaded* hash and flags
`hashMatches:false`, and the log prints a `PROFILE ISSUE … it loaded before our
hook` line — so a missed swap is always visible, never silent.

The **executable** is the other launcher-owned component: a running process
cannot redirect its own image, so `Game.exe` is chosen by `launch_profile.ps1`
and is never hooked in-process (doing so crashed the game — the DLL now excludes
its own image from redirection). Its identity is reported via `exeSha256`.

## HTTP surface

Served on the instance's control port (`8790 + 10*slot`), same loopback-only +
CSRF guard as the rest of the D2Debugger control server:

- `GET  /patch/list` — every patch, its state, and any refusal reason
- `POST /patch/enable` / `POST /patch/disable` `{"id":"..."}`
- `GET  /patch/diag` — captured game diagnostics
- `GET  /instance` — slot / pid / port / profile / component hashes
- `POST /clock` `{"action":"freeze"|"resume"|"step","ms":N}`
