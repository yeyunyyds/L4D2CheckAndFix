# L4D2CheckAndFix

An L4N x86 plugin for Left 4 Dead 2 that provides targeted engine stability fixes and optional crash diagnostics in a single DLL. Its goal is to prevent specific known crashes while preserving normal game behavior wherever possible.

**Version 1.0.0 — release candidate.** The first public release is intended for local/offline use. See [architecture](https://github.com/yeyunyyds/L4D2CheckAndFix/blob/experimental/framework-v2/docs/architecture.md) and [Decal integration notes](https://github.com/yeyunyyds/L4D2CheckAndFix/blob/experimental/framework-v2/docs/DECAL-V061-FRAMEWORK-INTEGRATION.md).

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
- Integrated Decal runtime logs demonstrate large-model heap allocations and render-path activity, including the 174,593-vertex workload. The maintainer also observed visible character blood decals with RenderFix enabled. This is preliminary evidence, not a controlled visual equivalence test or proof of long-term stability.
- Some modules protect a specific failure path without resolving its underlying cause.
- Unknown game builds or detected conflicts may prevent installation. Internal conflict tracking cannot establish compatibility with all third-party plugins.
- A partially installed Decal module can remain active until the process exits. A rejected module is not necessarily completely inactive.
- Decal remains opt-in for the initial public release because visual equivalence, performance and long-term compatibility have not been fully established. No claim is made that all crashes are fixed.

## Local/offline testing and support

Use the packaged DLL and INI together with a supported L4N installation in a fresh local/offline game process. Keep the supplied default settings unless investigating a specific issue. If the INI is missing, the built-in fallback enables BoneCacheGuard only; WeaponTeleport, IVPHullGuard, StudioModel and Decal default to off. If the log file cannot be opened, startup reports this through debugger output.

The release candidate retains the existing packaged configuration. To remove the plugin, completely exit the game and remove its DLL and INI. Review the individual module status and relevant diagnostic entries in the unified log; an active module indicates successful installation, not proof that a crash was prevented. Configuration changes require a full game restart. Runtime unloading and hot replacement are unsupported.

When reporting a problem, include the plugin version, relevant configuration, game build, other loaded plugins, a description of the behavior, and the relevant log or crash report. Keep diagnostic modules disabled unless investigating a specific problem.

## Research history

Earlier experimental notes are preserved in the [previous README](https://github.com/yeyunyyds/L4D2CheckAndFix/blob/91dbafd7a5a1f2e0e72aa9d8b62ffe4c53654319/README.md) and the repository's research branches.
