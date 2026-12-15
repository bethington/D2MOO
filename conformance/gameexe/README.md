> # RETIRED 2026-08-16 — the work moved to d2-decomp
>
> **Nothing here is deleted, and nothing here was wrong.** This lab was overtaken
> rather than abandoned, and the parts worth keeping have been verified and
> absorbed:
>
> | What | Where it lives now |
> | --- | --- |
> | The 10 byte-exact launcher functions | `d2-decomp/functions/game-113c/launcher.c` — recorded in that corpus's `matched.json`, re-verified on every gate run |
> | The reconstruction playbook | `d2-decomp/plans/archive/d2moo-gameexe/playbook.md`, referenced by `plans/03-c-conversion.md` |
> | `EQUIVALENCE_FINDING.md`, `ROADMAP.md`, this file, `src/` | `d2-decomp/plans/archive/d2moo-gameexe/` — verbatim, each under its own tombstone |
> | The stopping rule | folded into `d2-decomp/plans/03-c-conversion.md` |
>
> **Two things below are overruled.**
>
> 1. **The rung ladder.** `CONF_BYTEMATCH > CONF_TRACE > CONF_VECTORS >
>    CONF_DRAFT` is no longer the definition of done. Byte-identical is the gate
>    for anything entering the build; behavioural proof survives as a
>    `c-equivalent` state that is **never spliced**. Admitting a behavioural tier
>    into the artifact dissolves the property that makes `sha256` a total oracle.
> 2. **The trace harness**, in favour of `reimpl`-style differential `/call`.
>
> **And one count here is wrong.** "Reconstruction status: 9/24" is one short —
> ten reproduce. `GAME_InitializeCommandLineFromRegistry` is named in no list in
> this directory; `trace/EQUIVALENCE_FINDING.md` calls it "SaveCmdLine 264B
> first-try" and moves on. Three documents written here on 2026-08-08 say 7, 9
> and 10 respectively, in the order they were written. Ten is right, settled by
> comparing every symbol in the compiled TU against all 24 functions in
> `launcher_manifest.json` rather than by trusting any of the three lists.
>
> Start at `d2-decomp/plans/00-north-star.md`; the salvage record is
> `d2-decomp/plans/archive/d2moo-gameexe/README.md`.
>
> Kept because a decision you cannot re-read is a decision you will re-litigate.

---

# Game.exe conformance — byte-match verification

Game.exe is the worst case for the existing CONF_ ladder: `CONF_BATTLETESTED`
is earned through call volume under live shadow dispatch, but a launcher's
functions run **once at startup** — and its error paths (bad registry,
missing ini, absent renderer DLL) may run **never**. No amount of live
observation accumulates.

So confidence comes from two places instead:

1. **Identity.** If our compiled function is byte-identical to the original
   (relocation sites masked), it *is* that function. Nothing remains to
   observe, which sidesteps the run-once problem entirely.
2. **Forced behaviour.** For what cannot byte-match, *make* the rare paths
   execute in both binaries and diff every observable side effect.

Rungs: `CONF_BYTEMATCH` > `CONF_TRACE` > `CONF_VECTORS` > `CONF_DRAFT`.

## Tools here

| Script | What it answers |
| --- | --- |
| `verify_bytematch.py` | Is this compiled function byte-identical to the original? Takes `--obj/--symbol/--address` or a `--manifest`. |
| `verify_bytematch_control.py` | Does the verification chain work *at all*? Compares Game.exe's CRT against VS2003's `libcmt.lib`, with VC6's as a negative control. |
| `measure_regargs.py` | Which functions take arguments in registers the ABI does not name? |
| `phase2_order.py` | What do we actually have to WRITE, and what can be PROVEN? Consumes the above and produces the work order. |

All three read from a live Ghidra on `:8089` and reuse fun-doc's
`crt_identify` primitives (`coff_functions`, `mask_bytes`) rather than
reimplementing COFF parsing or relocation masking. Set `FUNDOC_DIR` if
fun-doc is not at its default path.

## Measured, 2026-08-08 (PD2-S12 Game.exe, 211 functions)

**The chain is proven.** 103/103 FID-identified CRT functions are
byte-identical to VS2003's `libcmt.lib`; the same comparison against VC6's
`LIBCMT.LIB` matches 11/103 (10.7%), and those 11 are tiny SEH/mbcs helpers
genuinely shared by both toolchains. Bodies up to 829 bytes with 46
relocations match exactly.

**Hand-written C reached an exact match.** `DATATBLS_FindConfigOptionIndex`
@ `0x004078e0` — 92 bytes, 1 relocation, **88/88 informative bytes
identical**; the only raw differences were inside the relocation field
(our `0x00000020` placeholder vs the linked `0x0040bc28`).

**What the binary is made of:**

| Category | Count | Cost |
| --- | --- | --- |
| Library (CRT), byte-identified | 112 | free — link the era `libcmt.lib` |
| CRT the byte lane missed (below `0x407000`) | 37 | free — also linked, not written |
| Import thunks | 35 | free — linker regenerates |
| Ghidra boundary fragments | 9 | not functions |
| **Launcher — the code we write** | **18** | 1,284 instructions |

So Game.exe is **"link the VS2003 CRT and write 18 functions"**. The 37
below `0x407000` are unmistakably runtime — `CRT_strtok`,
`__security_check_cookie`, `__ismbblead`, fourteen copies of
`_unlock_fhandle`, `__doserrno`, malloc/realloc, the locale and codepage
machinery — and land in the "authored" bucket only because the byte lane's
evidence was weak or ambiguous. Several wear game-flavoured names a
documentation pass gave them (`ALLOC_AllocateMemory`,
`D2LANG_LocaleMapString`); `doc_lint` cannot flag those today because they
carry neither a `LIB_*` tag nor a FID match.

**Of the 18, only 4 can be proven by identity.**

| Tier | Count | Functions |
| --- | --- | --- |
| `CONF_BYTEMATCH` | 4 | `FindConfigOptionIndex` ✅, `TrimWhitespaceDelimiters` ✅, `GAME_MigrateBetaRegistryKeys`, `ApplyProcessSecurityRestrictions` |
| `CONF_TRACE` / `CONF_VECTORS` | 14 | everything else, incl. the whole main flow |

**2 of 4 done.** Sources in `src/`, built to `build/`, verified via
`manifest.json`:

```
python verify_bytematch.py --manifest manifest.json
0x004078e0   _FindConfigOptionIndex@4               BYTEMATCH
0x004079d0   _TrimWhitespaceDelimiters@4            BYTEMATCH
CONF_BYTEMATCH: 2/2
```

Build with the era compiler (`/O2`), one object per source file:

```
VS7/Bin/cl.exe /nologo /c /O2 /Fobuild/parse.obj src/parse.c
```

### LTCG contaminates callers, not just callees

This is why the number is 4 and not 8. A function taking only stack
arguments still cannot be byte-matched if it **calls** one that takes
arguments in unnamed registers — the call-site setup is part of its bytes.
`GameEntryPoint` (WinMain) is the clean example: ordinary stack parameters,
but it ends

```
LEA ECX,[ESP]        ; ECX = &argv
MOV EAX,0x2          ; EAX = 2
CALL GAME_InitializeAndStartGame
```

MSVC cannot be asked to emit that from a declaration — `__fastcall` gives
ECX/EDX and there is no spelling for "argument in EAX". The cap propagates
along call edges, and it caught `GameEntryPoint`, `FlushFileDescriptor`,
`ParseAllCommandLineOptions` and `GAME_LoadConfigFromIniFile`.

Worth measuring rather than assuming for those four: they differ from the
original only in the argument-setup instructions before an LTCG call, so
`verify_bytematch.py`'s `DIFF` output (which reports the differing offsets)
is far stronger evidence than a generic behavioural pass. Record the diff
count instead of discarding the comparison.

## Reconstruction status: 9/24, and what the rest needs

Byte-exact (9): `DATATBLS_FindConfigOptionIndex`, `TrimWhitespaceDelimiters`,
`IsWhitespaceOrColon`, `ConvertStringToLowercase`,
`ValidateEntityOperationAlwaysTrue`, `ServiceControlHandler`,
`GAME_TryStartAsWindowsService`, **`D2ServerServiceMain`**, and
**`GameEntryPoint`/WinMain**. The first seven are leaves and standard-convention
functions. The last two are the proof of the interconnected-core thesis: they
were closed not by touching them but by writing a faithful `GameInit` body,
which pinned its private `argc`-in-EAX / `argv`-in-ECX convention -- both
callers then matched in the same compile.

The remaining 15 split by tier (the ladder's point: "done" = highest reachable
tier, never 100% byte-exact):

- **CONF_TRACE, optimiser noise the stopping rule says NOT to grind (6):**
  `ParseCommandLineOption` (−24: a `ret 8` MSVC won't emit + a return-index
  spill), `ParseAllCommandLineOptions` (+17: a pure cascade from the former's
  `ret 0`), `GAME_ParseModStateFromCommandLine` (−2: `ret 4`),
  `ResolveProcAddress` (−4: `ret 4`), `GetInstallRootDirectory` (−5: an extra
  live `edi`), `GAME_MigrateBetaRegistryKeys` (+55: the EBP frame-pointer
  spill). Each is byte-identical but for a register-allocation or callee-clean
  choice C cannot dictate; they get the behavioural gate, not more iterations.
- **Deep hard tail — need the full Config layout + ~30 external DLL signatures,
  then land at CONF_TRACE via the linked binary + trace (9):** `GameStart`
  (683B), `GameInit` (504B, a faithful partial body is in place and pinning
  conventions), `GAME_LoadConfigFromIniFile`, `SaveCmdLine`,
  `ApplyProcessSecurityRestrictions`, `OpenServiceManagerAndService`,
  `ParseCommandLineWrapper`, and the two `RENDER_*` loaders. These are the
  reconstruct worker's real job.

The remaining 15 also divide into two harder groups, and the split matters for how
to schedule them:

* **Register-argument conventions, chicken-and-egg with their callers.**
  `SaveCmdLine` takes `argv` in ESI; `GetInstallRootDirectory` takes its
  buffer in ESI; `ResolveProcAddress` takes hModule/name in ECX/EAX; the
  RENDER pair pass a module name in ESI; `OpenServiceManagerAndService` takes
  two out-pointers in EDI/ESI. MSVC assigns these private conventions from how
  the function is USED, so they only settle once the real callers exist -- and
  the callers are `GameInit` and `GameStart`, the two big functions at the top
  of the graph. So the mid-layer cannot be finished in isolation; the core has
  to come in as one interconnected push (`GameStart` -> `GameInit` -> `WinMain`
  plus the parsers), after which the mid-layer conventions pin themselves.

  **Measured 2026-08-08** — this is no longer a hunch. Every mid-layer
  near-miss on the scoreboard is a caller-pinned `RET n`, byte-identical
  otherwise (relocations masked, verified with `cmp_fn.py`):
  `ResolveProcAddress` −4 = two `ret`→`ret 4`; `GAME_ParseModStateFromCommandLine`
  −2 = one `ret`→`ret 4`; `ParseCommandLineOption` −24 = `ret 8` plus a
  register-allocation spill. Not one is a body bug. The only near-miss that is
  *not* caller-pinned, `GetInstallRootDirectory` −5 (an extra `edi`
  push/xor/pop the original keeps live), is optimiser noise → `CONF_TRACE`.
  Conclusion with teeth: **do not spend iterations on the mid-layer callees.**
  Reconstruct the core, recompile, and the `RET n` residuals close together.

* **A register-allocation gap that is NOT the compiler version.**
  `GAME_MigrateBetaRegistryKeys` is 334 vs 279 because the original repurposes
  the frame-pointer EBP as a general register to hoist a second loop-invariant
  IAT pointer, and our build does not. This was FIRST suspected to be an
  RTM-vs-SP1 difference -- and that was tested and disproved: under the real
  SP1 compiler (C:\VS2003, build 6030, D2's exact toolchain) the output is
  byte-for-byte the same +55. So the gap is source/register-allocation, not
  the toolchain. Removing the compiler-version variable is itself the useful
  result: every remaining gap is now definitively a source question.

**Compiler: use SP1.** `verify_tu.py` defaults to `C:\VS2003` (VS2003 SP1,
cl 13.10.6030) -- the build D2 shipped. The RTM tree under fun-doc matches it
on the 7 functions certified so far (they live in the 87% of CRT objects that
are identical between the two), but SP1 is correct in general and is what the
12.7% of differing objects need. `FUNDOC_CL` overrides.

## The unit of reconstruction is the TRANSLATION UNIT, not the function

The original's "private calling conventions" (an argument arriving in EAX, in
ECX+something, register combinations no ABI names) are not exotic. They are
what MSVC's optimiser chooses for a `static` function that is only ever called
within one source file: with no external caller to constrain it, the compiler
passes arguments wherever is cheapest. Reproducing them needs no `__asm` and
no hand-written assembly -- it needs the caller and callee compiled in the
SAME translation unit, with the internal one `static`, so the compiler makes
the same decision it made originally.

This was measured, not assumed (crux test, 2026-08-08). Reconstructing
`GameEntryPoint` (WinMain) with its three callees as `static` functions in one
`.c`, compiled `/O2`:

* the forced frame pointer **disappears** -- it was an artifact of inline
  `__asm`, nothing more. Prologue byte-identical to the original.
* the compiler **reproduces the register convention on its own**: the first
  29 bytes match byte-for-byte, including `CALL TryStartAsService` with
  `hInstance` passed in EAX -- because the callee is `static` in the TU.
* with the source `if` structured to match the original's branch layout,
  the whole function comes to **73 bytes against 72**, differing only in a
  jump displacement off by one, because one callee was a STUB a byte off the
  real function's length.

So the earlier `__asm` wall (a function coming out 74 bytes vs 72, the frame
pointer un-removable) was self-inflicted by reconstructing one function at a
time. It vanishes entirely at TU granularity. The cost is that the file
GROUPING must be recovered -- which functions shared an object -- because the
compiler's cross-function decisions are per-TU; the `.text` layout (objects
are contiguous and in source order) and D2MOO's existing `source/Game` both
inform it.

**Byte-match verification is now purely static.** Compile the `.c` to a
`.obj`, byte-compare each function against the original with relocations
masked (`verify_bytematch.py`) -- no linking, no tracing, no game. The
trace/patch machinery is the fallback for whatever genuinely cannot
byte-match, and the whole-binary acceptance test.

## Reconstruction playbook

> **This section is the agent's heuristic library** (see ROADMAP.md). Every
> diagnostic below was learned from a manual reconstruction; the reconstruct
> worker reads exactly these signals. Add to it as new function classes are
> solved.

### Diagnostic classes (disasm signal → source decision)

| Signal | Meaning | Fix |
| --- | --- | --- |
| `JB`/`JAE` where you emit `JL`/`JGE` | loop bound is **unsigned** | `size_t`/`unsigned` counter, or `ARRAY_SIZE` |
| `JS`/`JNS` where you emit `JL`/`JGE` | a **high-bit mask** (`x & 0x80000000`), not a signed compare | test the bit, don't cast to signed |
| original saves **more** callee-saved regs | more live values — your structure is too simple | nest under one `if`, single shared `return` |
| a constant materialised **twice** / held in a reg across blocks | a **helper inlined at two sites** | factor it as a `static` function |
| same instructions, different **order** | `for`-increment vs an explicit `i++` in the body | move the increment |
| tail is `RET` vs `RET n` | the arg is **register vs stack** — a *caller* convention | pins when the real caller lands (interconnection) |
| **`sub esp,N` differs** (the prologue immediate) | a **local buffer is the wrong size**. MSVC honours the declared array, so growing it (`szCommand[24]`→`[48]`) grows the frame and byte-matches the prologue. **Verify by disasm, not the scoreboard**: `short -N` is a *total-length* delta and can persist after the frame is fixed — a byte-exact prologue with a length gap means the residual is elsewhere (next row). | size the buffer to the original's `sub esp,N` |
| same CALLs, same memory ops, same control flow, but **different register assignment or a spill the original doesn't have** (return value in a callee-saved reg vs spilled to `[esp+N]`; direct `[eax+esi]` vs stack-relative `[esp+edi+N]`) | **register-allocation noise, not a source bug** — the optimiser's global scheduling, generally NOT reachable by restructuring C | **STOP.** Record the residual, drop to the behavioural (`CONF_TRACE`) tier. Grinding this burns budget for nothing — it is the hard tail the ladder exists for. |
| callee-clean count wrong (`add esp,N` after a call) | the callee's **convention** (`__stdcall` vs `__cdecl`), e.g. Storm's `SStrCopy` is `__stdcall` | fix the declaration |

Order of attack, learned: rule out **flags** first (`/O2` is correct; others
break matched functions), then it is a **source** question — structure,
buffer sizes, or a caller convention.

### The classic worked example

Read the emitted code against the original and let the *differences* name
the next hypothesis. These four diagnostics did all the work so far:

| Symptom | What it means |
| --- | --- |
| `JB`/`JAE` where you emit `JL`/`JGE` | the loop bound is **unsigned** in the source (`sizeof`-based or an `unsigned` counter) |
| original saves **more** callee-saved registers than you | it has more simultaneously-live values — your structure is too simple |
| a constant materialised **twice**, or held in a register across blocks | a helper **inlined at two call sites**, its loop-invariant init then hoisted out of each enclosing loop |
| same instructions, different **order** (e.g. `INC` before vs after a store) | a `for`-increment lands after the body; an explicit `i++` in the body lands where you put it |

Measured iteration cost, `TrimWhitespaceDelimiters` (68 instructions):

| # | Hypothesis | Result |
| --- | --- | --- |
| 1 | D2MOO's `strspn`/`strcspn` source, de-modernised | 109 B vs 170 — wrong shape |
| 2 | explicit loops, one shared separator init | 145 B, 108 differ |
| 3 | separator test as an inlined helper | **170 B**, 5 differ |
| 4 | `i++` before the store, not a `for`-increment | **EXACT** |

Four hypotheses, each one read off the previous diff. Flags stayed
permissive throughout — the match holds under `/O2`, `/Ox`, `/O2 /Gy`,
`/O2 /GF`, `/O2 /Ob2`, `/O2 /Oa`, `/O2 /Gs` — so when something does not
match, suspect the source shape, not the flags.

## In progress: `GAME_MigrateBetaRegistryKeys` @ 0x00407ee0 (279 B)

Structure is understood; two specific gaps remain. Ghidra's boundary spans
**three consecutive statements** of D2MOO's `GameInit`, not just
`MoveBetaSettingsToRelease`: the beta-registry migration, then
`FOG_GetInstallPath` (a `__fastcall`, `ECX`=buffer / `EDX`=0x104), then a
`SetCurrentDirectoryA` guarded on a global. Constants confirm the buffers —
0x104 = `MAX_PATH`, 0x400 = `MAX_REG_KEY`, and 260 + 1024 + 260 + slack ≈
the 0x624 frame. The IAT loads hoisted into EDI/EBP/ESI are loop-invariant
motion the compiler does on its own; nothing to write for them.

First attempt: 310 B vs 279, 241 differing. Open questions:

1. **`AND ESP,0xfffffff8`** — the original realigns the stack to 8 and its
   frame is `0x624` where an unaligned build gives `0x61C`, exactly the 8
   bytes of padding. MSVC emits this for a local needing 8-byte alignment,
   and nothing in the reconstruction requires one. Which local is it?
   Do not paper over this by inventing a `double`; find the local.
2. **`char szPath[MAX_PATH] = {0}` is zeroed AFTER the registry block**,
   on the path both branches join, not at entry.

Cost signal worth carrying into the estimate: pure-logic functions
(`FindConfigOptionIndex`, `TrimWhitespaceDelimiters`) landed in 1 and 4
hypotheses. API-heavy functions with large frames and many relocations are
materially harder — the diagnostics still work, but there are more
independent variables per iteration.

## Two lessons that govern the work

**Read the disassembly first, then write the source.**
`FindConfigOptionIndex` matched on the first hypothesis because the tell was
extracted from the listing beforehand: the original ends its loop with `JB`
(unsigned) where `for (int i = 0; i < 57; i++)` emits `JL` and 4 extra
bytes. Any `ARRAY_SIZE` (sizeof ⇒ `size_t`) or `unsigned` counter matches.
Flags turned out permissive — `/O2`, `/Ox`, `/O2 /Ob0`, `/Gy`, `/GF`, `/Oa`
all give identical bytes — but **VC6 matched zero cells at any setting**.
The compiler identity is not a detail.

**D2MOO's existing source is a semantic starting point, not a byte-match
starting point.** `ParseCmdValue` from `source/Game/src/Main.cpp`,
de-modernized to C89 and compiled with the true toolchain across 24
(source-form × flag) cells, produced no match and was not close — 109 bytes
against the original's 170. The listing says why: the original bounds its
scans with an explicit `strlen` (`CMP ECX,EDI`), which a real `strspn` never
needs, and rebuilds a **4-element** separator array on the stack before each
loop. Hand-written loops over a `char[4]`, not `strspn`/`strcspn`. Same
behaviour, different code. Budget per-function source reconstruction.

## Gotchas the measurement tooling had to learn

* `PUSH` of a callee-saved register is a **save**, not an argument read.
  The standard `SUB ESP,N` + `PUSH EBX/ESI/EDI` prologue otherwise reads as
  three register arguments — a bogus `EBX,EDI,ESI` signature on 13
  functions. Pair each PUSH with its POP: a saved register is always
  restored.
* A `CALL` **defines** EAX/ECX/EDX. Otherwise every `MOV x,EAX` after a call
  reads a return value and is misfiled as an incoming argument.
* VS2003 tail-merges epilogues, so a function can `JMP` away with its `POP`s
  in another function's listing; and a lone `PUSH EAX` with no `RET` is a
  Ghidra boundary artifact, not a function.
* Ghidra's *signature* cannot answer the convention question:
  `GAME_ParseModStateFromCommandLine` reports a `Stack[0x4]` parameter while
  its first real instruction is `MOV EDI,EAX`. The disassembly is the
  authority.

Plan: `~/.claude/plans/game-exe-reimplementation.md`.
