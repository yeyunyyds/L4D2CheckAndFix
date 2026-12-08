# L4D2CheckAndFix — v0.6.1 framework-v2 Decal integrated

Single L4N x86 DLL with independent stability guards, intended for **local/offline tests only**. The architecture specification is in [docs/architecture.md](docs/architecture.md).

This branch migrates the previously tested code paths **without changing original game RVA, byte signatures, or native guard behavior**:
- BoneCacheGuard: server bone-cache null-store guard, enabled by default
- WeaponTeleport: A, invalid transform fallback before weapon Teleport
- IVPHullGuard: B empty-list guard plus C read-only diagnostics
- StudioModel: optional StudioRender LoadModel fault diagnostics, off by default
- Decal: opt-in AddDecal stack/heap scratch migration **and** DrawMultiBoneDecals RenderFix/cache route guard from v0.6.1, disabled by default

Decal is compiled into the same DLL and shares the framework registry, logger, conflict claims and one-shot lifecycle. It remains **off by default** pending integrated-build validation. The separate v0.6.1 research build has real high-poly evidence, including 174,593-vertex heap allocations and a RenderFix on/off comparison that prevented a reproducible DrawMultiBoneDecals crash. A single module can be rejected without disabling the others. Hook ownership only detects overlapping CheckAndFix reservations: it does **not** detect arbitrary third-party hooks. Exact disk SHA256 and live-code checks remain mandatory. StudioModel retains its full relocated .text verification; Decal uses precise function/callee-entry verification and accepts only bounded external entry detours.

The plugin now uses a static module registry, once-only install states, shared SHA256 cache for server/vphysics, a byte-range ownership register, and one log writer. Existing StudioModel TLS/SEH, IVP exception observation and verified machine code are retained. This is a framework migration, **not** proof of a native crash fix.

## Install and tests

Use the GitHub Actions artifact for this branch and unpack into the L4D2 root so `L4D2CheckAndFix.dll` and `L4D2CheckAndFix.ini` are adjacent in `bin/neko/plugins/`. Start a fresh game process. Check `L4D2CheckAndFix.log` for distinct `module=... status=active` results and for actual `hit` records. A module may be waiting for its target DLL load event; server/vphysics guard installation never falls back to late patching. Normal play, BOT weapon switches, dropped weapons, altered models, and reload stability still require live verification.

Example experimental config:

```ini
[BoneCacheGuard]
Enabled=1
[StudioModel]
Enabled=0
[WeaponHull]
TransformGuard=1
HullGuard=1
[Decal]
Enabled=0
ActiveFix=1
RenderFix=1
RenderAudit=1
```

Decal creates no second plugin DLL or separate INI. If enabled, inspect **both** `decal_fix status=...` and `decal_render status=...` in the unified `L4D2CheckAndFix.log`; `module=Decal status=active` requires both enabled subfeatures to install. Each hook claims its own eight-byte window. A rejected later hook can leave a previously installed hook active until exit. Do not simultaneously load `L4D2DecalResearch.dll`. In-game validation of this **integrated build** is still required. Test offline/-insecure and completely restart the process for flag changes. No VAC safety guarantee is made.

StudioModel diagnostics still log model load begin/end synchronously when enabled; leave off unless investigating the renderer. LDB `client.studioModelDiagnostics` must be disabled before using the CAF StudioModel module. Avoid hot-reloading the plugin. The CLI or VAC configuration is outside this plugin; **no VAC safety guarantee** is made.

## Legacy v0.3.x research / baseline

# L4D2CheckAndFix — 0.2.0-experimental

An L4N v2 x86 plugin for local offline crash diagnostics. No original game binaries are shipped or modified on disk. This branch is an experimental build, not a release.

## 骨骼缓存空指针修复

Observed repeated server.dll crash: RVA 0x4D1986, read address 0x8. Stack returns: 0x504AE1, 0x504E59, 0x4D130E, 0x39916, 0x1CF88F. Source-level equivalent: DestroyResource -> GetForFreeByIndex -> CBoneCache::Size on null pStore. The first bad transition is not yet proven.

The guard is placed after native handle/index/serial validation and before BreakLock/Unlink. It is restricted to the relocated CBoneCache manager object (RVA 0x8811C8). A null store takes the existing unlock/return path without touching list, counters, serial, or the resource. Non-null and non-bone paths reproduce the original lock comparison and destinations. It does not catch exceptions or patch global FromHandle, purge paths, or other managers. A null slot still indicates an unresolved invariant violation; skipping it may leave stale state.

Supported server.dll: x86, timestamp 0x6AFCCCA0, image size 0x982000, SHA256 6c543884961f87b8a86cebfc980eabc8501b63387397f1ee583d9e32cecc9950. Full 181-byte live DestroyResource body must also match. Unknown builds or code conflicts are rejected. Only the aligned eight-byte window at 0x504E30 is exchanged, preserving the preceding ret immediate; the actual branch site is 0x504E32. The L4N module-loaded event is the only installation point. No late scanning or retry. Start a fresh game process; do not inject/reload while playing. An aligned atomic write reduces torn writes but is not proof of safe hot patching. The plugin and its stub remain resident until process exit; server module reload in the same process is not supported.

## 安装与测试

1. Obtain the x86 artifact from the branch's GitHub Actions run. Extract to the game root so the DLL is in bin/neko/plugins/.
2. The plugin no longer checks the OS command line for -insecure. For experimental testing, use an offline/local session (L4N or Steam may supply -insecure). No claim of VAC safety.
3. Start a fresh process with L4N, retain the same map, Tick, Skeeto and LDB configuration, without -lv. Check bin/neko/plugins/L4D2CheckAndFix.log (beside the actual plugin DLL) for the installed line.
4. Play normally or idle; collect the log and any new crash report. Each of the first 64 guard hits records the handle, index, serial, lock count, previous/next list link and used bytes. If a new crash occurs, preserve its complete dump; this guard does not guarantee other paths are safe.
5. Exit the game completely and remove the DLL to disable it. Any -insecure configuration is independent of this plugin.

A successful compile does not establish runtime callback timing, compatibility, or efficacy. The guard only avoids the verified invalid-release path. The source-level investigation of the first invalid state remains open.

## StudioRender 模型诊断迁移

Source: [LDB research archive](https://github.com/yeyunyyds/L4D2_Dxvk_32to64_Bridge/blob/codex/ldb-v1.4.0-core-optimization/docs/STUDIO-MODEL-DIAGNOSTICS.md) and the four complete studio_model source files in its l4d2-bridge.patch, commit 3cfa267f50f457e3889c41ea3792ef5c274750fb. Preserves the existing exact SHA256 identities (ThinFlex, old Valve, Valve-new), full relocated live .text comparison, PE validation, vtable slot 0x7f064 and LoadModel entry 0x69cd0, x86 thiscall ABI, TLS snapshot/name copying, nested/thread semantics and SEH cleanup. No model data modifications, performance tuning, tangent fault workaround, or new renderer entry hooks.

The plugin uses the L4N studiorender module-loaded callback and one OnGameLaunch check, never loads the game module itself, never polls or touches per-frame rendering. Installation is optional and disabled by default. The original module reference and plugin remain resident until process exit as in LDB. No runtime unload/reload. Existing LDB diagnostics must be disabled before enabling CAF: set client.studioModelDiagnostics = False in bridge.conf; competing vtable ownership is rejected rather than chained. LDB sources remain unchanged during migration validation.

In bin/neko/plugins/L4D2CheckAndFix.ini set:
```ini
[StudioModel]
Enabled=1
```
Restart the game. Logs in the same directory: studio_model config=enabled, status=installed (variant), event=begin/end with per-thread sequence and bounded model name, and event=first_chance_av if an access violation occurs during LoadModel. The first-chance observer only records the current thread's copied context, always returns EXCEPTION_CONTINUE_SEARCH and does not replace LDB's unhandled exception filter. An AV can be handled by the game, so it does not itself prove a crash; correlate the same PID/TID/time with LDB crash report. No LDB dependency; without LDB the CAF log still records model activity. If the optional observer cannot install, begin/end logs still work. LOD is unknown. Default disabled means no hook, observer, or periodic sampling for this module.

CI runs the existing CAF guard encoding tests and ported synthetic x86 StudioRender ABI/TLS/SEH tests, including controlled first-chance AV propagation. Actual StudioRender DLL samples are not distributed; the test executable supports optional "image <path>" verification on a separately supplied exact sample. Real current-version image verification, game integration, performance and efficacy are not established by synthetic CI.

## Weapon Teleport / Hull Synapse Guard — 0.3.0 experimental

Dedicated branch from experimental/bone-cache-guard. Existing bone-cache guard remains enabled; optional StudioModel remains off. Does not merge the decal prototype, alter LDB, or distribute original engine files. Use only in a fresh local/offline process. No claim of VAC safety. Do not inject or hot-reload.

Observed signature: vphysics.dll+0x10EEDF (read 0x8929386B), returns +0x10F805, +0xE9F78, +0x96181; server-side weapon swap/drop via CTerrorPlayer::ThrowWeapon and Teleport. The causal chain from uninitialized matrices to extreme Hull threshold and empty list is still a hypothesis, not a proven root cause. References: ThrowWeapon, [IVP hull loop](https://github.com/theivpdocs/ivp-source1/blob/main/ivp_intern/ivp_hull_manager_macros.hxx), [IVP min list](https://github.com/theivpdocs/ivp-source1/blob/main/ivp_utility/ivu_min_list.hxx).

- A (server): poison two frame-local matrix outputs before native calls; validate both before inversion, then validate the composed matrix and angles before Teleport. Invalid output skips only this Teleport, leaving current placement and continuing native physics/drop logic at 0x248011. Broad finite/magnitude bounds (rotation coefficients <=8, each row has at least one coefficient >=0.1, translation <=1e6 units, angles <=3600 degrees) are sanity checks, not full rigid-transform validation. Does not fix missing models or all transform paths.
- B (vphysics): on each hull loop iteration, only count==0 with both head indices 0xFFFF takes the native return. No synthetic listener, exception recovery, reset, or modification of live list. Check before x87 fld.
- C: inconsistent count/head/capacity/table state logs bounded snapshots and retains native path; first-chance AV observer records the exact fault sites and always continues exception search. This does NOT repair corrupt nonempty lists or prevent crashes on them. A plausible-looking listener may still be dangling. Log includes raw float bits for threshold/min, count, capacity, head and table.

Exact SHA256 of supplied server.dll: `6c543884961f87b8a86cebfc980eabc8501b63387397f1ee583d9e32cecc9950`, timestamp 0x6AFCCCA0, image 0x982000. vphysics.dll: `45aa54cd8907b62ba1e7798ed3b3a27575ba761b500968338dcdfbf3ee93327d`, timestamp 0x6A440DC8, image 0x1B5000. Require exact live code bytes across server 0x247F08..0x248010 plus fallback prefix and vphysics 0x10EEA0..0x10EF21. Patch windows: server 0x247F08, 0x247F90 (branch at +1), 0x247FD8; vphysics 0x10EED0. Aligned 8-byte compare/exchange preserves adjacent bytes; per-module rollback on conflict, no late install. Atomic windows are not proof that patching active threads is safe. L4N OnModuleLoaded only; if vphysics was loaded before callback, the guard will remain uninstalled. No runtime reload; pinned plugin and observer remain until process exit.

Packaged INI:
```ini
[WeaponHull]
TransformGuard=1
HullGuard=1
```

Disable either with 0, restart. If no INI is present both default off. In CAF log check A installed and B+C installed separately. Test normal player/BOT weapon swaps, dropped weapons and physics behavior, then the prior mod/map workload. Collect complete CAF log and new crash bundle. A or B hit with the original signature no longer reproduced supports the corresponding mechanism, not necessarily the entire causal chain. No hit means no observed trigger. A build or synthetic policy tests do not establish native stub correctness or actual game compatibility.

**Provenance:** This research consulted a potentially unauthorized L4D2 engine source mirror.
