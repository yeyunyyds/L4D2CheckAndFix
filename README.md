# L4D2CheckAndFix

An L4N x86 plugin for Left 4 Dead 2 that provides targeted engine stability fixes and optional crash diagnostics in a single DLL. Its goal is to prevent specific known crashes while preserving normal game behavior wherever possible.

**Release candidate:** the current unified framework is undergoing final local/offline validation. See [architecture](https://github.com/yeyunyyds/L4D2CheckAndFix/blob/experimental/framework-v2/docs/architecture.md) and [Decal integration notes](https://github.com/yeyunyyds/L4D2CheckAndFix/blob/experimental/framework-v2/docs/DECAL-V061-FRAMEWORK-INTEGRATION.md).

## VAC and online use / VAC 与联机使用声明

> To the maintainer's knowledge, no VAC ban cases attributable to L4D2CheckAndFix have been reported to date. However, this does not establish VAC safety. The plugin modifies game behavior at runtime, is not endorsed or certified by Valve, and makes no guarantee against VAC detection or bans. It is intended for local/offline use; use on VAC-secured servers is not recommended.

> 据维护者目前所知，尚未收到可归因于 L4D2CheckAndFix 的 VAC 封禁案例报告。但这不代表本插件已被证实为 VAC 安全。本插件涉及游戏运行时行为修改，未经 Valve 官方认证，不保证不会触发 VAC 检测或封禁。本插件面向本地及离线使用，不建议在 VAC 安全服务器上使用。

## Features

| Module | Purpose | Default with packaged INI |
| --- | --- | --- |
| BoneCacheGuard | Protect against a known bone-cache release failure | Enabled |
| WeaponTeleport | Guard against invalid weapon physics transforms | Enabled |
| IVPHullGuard | Guard against a specific empty physics hull-list condition; bounded diagnostics | Enabled |
| StudioModel | Optional model-load fault diagnostics | Disabled |
| Decal | High-poly decal scratch-memory and rendering stability fixes | Disabled |

The modules are independently configurable. The shared framework provides startup configuration, module status reporting, build identity checks, internal conflict tracking and a unified log. No original game DLL is distributed or modified on disk.

## Validation status and limitations

- The unified Windows x86 build has passed CI.
- Integrated Decal runtime logs demonstrate large-model heap allocations and render-path activity, including the 174,593-vertex workload. These observations do not establish complete crash prevention, visual correctness or long-term stability.
- Some modules protect a specific failure path without resolving its underlying cause.
- Unknown game builds or detected conflicts may prevent installation. Internal conflict tracking cannot establish compatibility with all third-party plugins.
- A partially installed Decal module can remain active until the process exits. A rejected module is not necessarily completely inactive.
- Decal remains opt-in pending further visual and performance regression testing. No claim is made that all crashes are fixed.

## Local/offline testing and support

Use the packaged DLL and INI together with a supported L4N installation in a fresh local/offline game process. Keep the supplied default settings unless investigating a specific issue. If the INI is missing, the built-in fallback enables BoneCacheGuard only; WeaponTeleport, IVPHullGuard, StudioModel and Decal default to off. If the log file cannot be opened, startup reports this through debugger output.

The candidate retains the existing packaged configuration. Review the individual module status and relevant diagnostic entries in the unified log; an active module indicates successful installation, not proof that a crash was prevented. Configuration changes require a full game restart. Runtime unloading and hot replacement are unsupported.

When reporting a problem, include the plugin version, relevant configuration, game build, other loaded plugins, a description of the behavior, and the relevant log or crash report. Keep diagnostic modules disabled unless investigating a specific problem.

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
