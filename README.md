# L4D2CheckAndFix — 0.1.1-experimental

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
