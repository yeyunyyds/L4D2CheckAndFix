# Decal integration status — 2026-12-07

## Scope and evidence
The x86 L4N standalone Decal v0.5.0 log from a real game process (PID 22708) showed the exact StudioRender disk identity, 3 accepted external function-entry E9 detours (13 changed bytes), successful scoped integrity check, and `decal_fix status=installed` on 19 observed threads. Fifteen subsequent invocations logged `route=native vertices=0 bytes=0 cleanup=ok`. These prove the entry hook and clone executed in the game, **not** that high-poly (`route=heap`) has executed, nor that the rare long-session stack overflow has been prevented.

## Integration
The Decal module is statically compiled into the existing `L4D2CheckAndFix.dll` alongside BoneCacheGuard, WeaponTeleport, IVPHullGuard and StudioModel. No separate Decal plugin should be installed at the same time. Only `[Decal] Enabled=0/1` in `L4D2CheckAndFix.ini`, default 0. The `caf_core` state machine reports waiting/installing/active/rejected and owns its entry bytes through `reserve/commit/cancel`. One worker from the framework's module notification/launch flow performs all hash, relocation and startup-thread checks outside the loader callback. The independent L4N/DLL hook-owner investigation is not included.

One AddDecal entry hook, private relocated clone, conditional heap allocation, native small-buffer path and exception-safe buffer cleanup remain; no extra target Hook, no per-frame scan, no hot reload. Rejection is final until restart. A 4 KiB clone is conservatively retained after an attempted patch to avoid an uncertain executable-pointer lifetime. Log output shares the framework writer and is bounded to 4 early occurrences per route plus 8 large allocations, with exceptional cleanup failures still logged.

## Compatibility and remaining risk
Exact x86 StudioRender disk SHA256, PE properties and ASLR relocation validation, the full AddDecal function body and the first 32 bytes of each of the 22 known direct CALLEE entrypoints remain mandatory. Other changed `.text` bytes are only accepted when they constitute up to eight complete 5-byte E9 function-entry detours with executable destinations. This is still not a transitive/indirect call graph proof. The startup thread-set observation is heuristic rather than an absolute thread-creation barrier. The existing entry patch is an experimental best-effort transaction. No VAC safety guarantee.

## Acceptance
Windows x86 CI must pass all framework and Decal synthetic tests; compile the single plugin and verify exports. Real game use requires offline `-insecure` testing. The decisive missing evidence is `route=heap` with `vertices>0`, correct decal visuals and no new regression. Long multiplayer sessions cannot be treated as a substitute for VAC certification. Keep enabled by default only after separate evidence and an explicit release decision.
