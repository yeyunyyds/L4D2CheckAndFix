> **Render guard diagnostic branch** — Experimental profile checks only. No crash protection is installed by these three options. Set individual Probe keys under [RenderGuardDiagnostics] to 1 and fully restart. At launch, check the CAF log for profile=matched, unverified or missing. A match identifies the on-disk DLL only. No game memory is changed by these checks. Existing guards retain their own settings.

# L4D2CheckAndFix

An L4N x86 plugin for Left 4 Dead 2 that provides targeted engine stability fixes and optional crash diagnostics in a single DLL. Its goal is to prevent specific known crashes while preserving normal game behavior wherever possible.

**Version 1.2.0-dev.** This release is intended for local/offline use. See [architecture](https://github.com/yeyunyyds/L4D2CheckAndFix/blob/main/docs/architecture.md) and [Decal integration notes](https://github.com/yeyunyyds/L4D2CheckAndFix/blob/main/docs/DECAL-V061-FRAMEWORK-INTEGRATION.md).

## VAC and online use / VAC 与联机使用声明

> To the maintainer's knowledge, no VAC ban cases attributable to L4D2CheckAndFix have been reported to date. However, this does not establish VAC safety. The plugin modifies game behavior at runtime, is not endorsed or certified by Valve, and makes no guarantee against VAC detection or bans. It is intended for local/offline use; use on VAC-secured servers is not recommended.

> 据维护者目前所知，尚未收到可归因于 L4D2CheckAndFix 的 VAC 封禁案例报告。但这不代表本插件已被证实为 VAC 安全。本插件涉及游戏运行时行为修改，未经 Valve 官方认证，不保证不会触发 VAC 检测或封禁。本插件面向本地及离线使用，不建议在 VAC 安全服务器上使用。

## Features

| Module | Purpose | Default with packaged INI |
| --- | --- | --- |
| BoneCacheGuard | Protect against a known bone-cache release failure | Disabled |
| WeaponTeleport | Guard against invalid weapon physics transforms | Disabled |
| IVPHullGuard | Guard against a specific empty physics hull-list condition; bounded diagnostics | Disabled |
| StudioModel | Optional model-load fault diagnostics | Disabled |
| SurfaceDecalGuard | Skip a null world surface transition | Disabled |
| DisplacementDecalGuard | Initialize terrain decal mesh before flushing | Disabled |
| StudioLODGuard | Skip invalid static-prop draw batches with unusable hardware LOD data | Disabled |
| Decal | High-poly decal scratch-memory and rendering stability fixes | Disabled |

All repairs, diagnostics and optional audits are disabled by default, including when the INI or an individual setting is missing. Enable only the feature matching a recurring crash report. The shared framework provides startup configuration, module status reporting, build identity checks, internal conflict tracking and a unified log. No original game DLL is distributed or modified on disk.

## Match your crash report / 根据崩溃日志启用修复

Do not enable fixes just because the same DLL appears in a crash. Find the **faulting module + relative offset (RVA)** and exception code in an existing crash report (for example, an LDB exception report or debugger output). A recurring matching signature on a supported game build is a stronger indication than the gameplay symptom alone. The plugin does not automatically select a fix.

以下为已记录的崩溃特征及对应设置。优先匹配重复出现的故障模块、相对偏移和异常码，再参考游戏内表现。仅 DLL 名称相同不足以判定为同一种崩溃。

| Recorded crash signature / 已知崩溃特征 | Typical symptom / 现象 | Set to 1 in the INI / 对应设置 |
| --- | --- | --- |
| `server.dll+0x4D1986`, read address `0x8` | Bone-cache resource release failure / 骨骼缓存释放异常，可能出现在闲置或资源释放时 | `[BoneCacheGuard] Enabled` |
| `vphysics.dll+0x10EEDF`; supporting stack offsets `+0x10F805`, `+0xE9F78`, `+0x96181` | Physics failure in the weapon swap/drop chain / 武器切换或丢弃相关物理异常 | `[WeaponHull] HullGuard`; also consider `TransformGuard` for the matching weapon transform chain |
| `studiorender.dll+0x6E9F7`, exception `0xC00000FD`; supporting return `+0x6B03D` | Decal generation stack overflow, observed with a high-vertex model / 高面数模型贴花栈溢出 | `[Decal] Enabled` and `ActiveFix` |
| `studiorender.dll+0x1415`, exception `0xC0000005`, read address `0x0` | Multibone decal cache fault during rendering / 人物贴花绘制缓存异常 | `[Decal] Enabled` and `RenderFix` |
| Repeated crash during model loading with an unknown signature / 模型加载时反复崩溃但原因不明 | Need further evidence / 需要诊断 | `[StudioModel] Enabled` (diagnostics only / 仅诊断) |
| `engine.dll+0x10216E`, read 0x4 | 普通表面贴花空指针 | `[SurfaceDecalGuard] Enabled` |
| `engine.dll+0xB63D7`, read 0x0 | 地形贴花未初始化批次 | `[DisplacementDecalGuard] Enabled` |
| `studiorender.dll+0x66925`, exception `0xC0000005`, read address `0xC` | Static-prop batch attempts to use a missing hardware LOD array / 静态物件绘制时 LOD 数组无效 | `[StudioLODGuard] Enabled` |

- For the recorded physics signature, the two guards address different stages of the same investigated crash chain. The causal relationship is not fully proven. HullGuard only protects the specific empty-list case; neither guard fixes arbitrary physics crashes.
- For Decal, the master switch and the selected subfeature must both be enabled. If both recorded crash types occur, both fixes may be selected. `RenderAudit` is optional and not required to enable RenderFix.
- For StudioModel diagnostics, disable the corresponding LDB StudioModel diagnostics first if present. This does not repair model loading failures.
- StudioLODGuard, SurfaceDecalGuard and DisplacementDecalGuard each use their own Enabled=1 switch. None requires [Decal]. Restart fully after editing. Check each module's status in the log.
- Both world guards require the matching engine.dll disk SHA-256 (d451800729322f25bfc65d58a408edb4f4243a8ea8c26fabccbba4bc7ecc1db3) and live instruction windows at launch. Invalid surface transitions or out-of-budget terrain fragments may leave missing marks. The terrain guard addresses stale counts before Begin. Neither handles arbitrary dangling pointers. Gameplay validation is pending.
- StudioLODGuard only covers the verified static-prop batch entry. It does not repair failed model loading. An invalid batch is not rendered, possibly leaving invisible geometry with collision intact. It checks the target instructions and original vtable pointer before installation and refuses unexpected layouts. This change has been compiled and tested with x86 synthetic fixtures but has not been verified in-game.
- Offsets refer to the original investigated x86 binary builds, not absolute addresses, and may change after game updates. Do not assume a nearby or different offset is equivalent. If no signature matches, leave the fixes off and report the complete crash information.
- Fully restart the game after each change. Recheck the CAF log for installation status and actual hits; an installed module alone is not proof of crash prevention. Test locally/offline and compare recurrence of the same signature under comparable conditions.

Research evidence: [bone cache and physics crash records](https://github.com/yeyunyyds/L4D2CheckAndFix/blob/91dbafd7a5a1f2e0e72aa9d8b62ffe4c53654319/README.md), [Decal stack-overflow report](https://github.com/yeyunyyds/L4D2CheckAndFix/blob/3a829cf029fe81afd77455e7685e06c2a4b65f36/docs/DECAL-STACK-HEAP-RESEARCH.md), [Decal render incident](https://github.com/yeyunyyds/L4D2CheckAndFix/blob/3a829cf029fe81afd77455e7685e06c2a4b65f36/docs/incidents/2026-12-07-studiorender-null-after-decal-heap.md).

## Validation status and limitations

- The unified Windows x86 build on main has passed CI. The experimental StudioLODGuard Windows x86 policy/ABI tests and full plugin build also passed [this CI run](https://github.com/yeyunyyds/L4D2CheckAndFix/actions/runs/48423323611). A final unreadable-pointer regression test was added afterward; gameplay behavior and long-term compatibility remain unverified.
- Integrated Decal runtime logs demonstrate large-model heap allocations and render-path activity, including the 174,593-vertex workload. The maintainer also observed visible character blood decals with RenderFix enabled. This is preliminary evidence, not a controlled visual equivalence test or proof of long-term stability.
- Some modules protect a specific failure path without resolving its underlying cause.
- Unknown game builds or detected conflicts may prevent installation. Internal conflict tracking cannot establish compatibility with all third-party plugins.
- A partially installed Decal module can remain active until the process exits. A rejected module is not necessarily completely inactive.
- Decal, like every other module, is opt-in. Full visual equivalence, performance and long-term compatibility have not been established. No claim is made that all crashes are fixed.

## Local/offline testing and support

Use the packaged DLL and INI together with a supported L4N installation in a fresh local/offline game process. Keep the supplied default settings unless investigating a specific issue. If the INI is missing, all features remain off. If the log file cannot be opened, startup reports this through debugger output.

Extract the release ZIP into the game root with L4N already installed. The DLL and INI belong together in `bin/neko/plugins/`. The packaged configuration intentionally enables no features. To remove the plugin, completely exit the game and remove its DLL and INI. Review the individual module status and relevant diagnostic entries in the unified log; an active module indicates successful installation, not proof that a crash was prevented. Configuration changes require a full game restart. Runtime unloading and hot replacement are unsupported.

When reporting a problem, include the plugin version, relevant configuration, game build, other loaded plugins, a description of the behavior, and the relevant log or crash report. Keep diagnostic modules disabled unless investigating a specific problem.

## Research history

Earlier experimental notes are preserved in the [previous README](https://github.com/yeyunyyds/L4D2CheckAndFix/blob/91dbafd7a5a1f2e0e72aa9d8b62ffe4c53654319/README.md) and the repository's research branches.
