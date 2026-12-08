# Decal heap migration v0.5.1 — validation candidate

The known x86 StudioRender AddDecal heap migration remains an optional independent L4N plugin. This is a research candidate, not a release or a claim of VAC acceptance. It does not change LDB, Visual or the main CheckAndFix plugin.

## Unchanged repair baseline
Exact PE metadata and disk SHA256 a7efe8304d0e0bb5cfa87193d234670ea59ead1323d43a10da60b2fbd6f65d14, nine ASLR fixups, the complete cloned AddDecal body and the 32-byte entries of 22 immediate CALL targets are validated. Other altered code is accepted only as up to eight complete E9 detours at known compiler prologues with executable destinations. Unknown changes and uncertain code reject. No new hooks, signature scanner, L4N-specific version requirements or modifications to AddDecal's rendering algorithm.

Large transient vertex buffers go to a per-invocation heap allocation, smaller ones to the original stack path if adequate stack headroom exists, and impossible sizes/OOM skip. The 128 KiB stack threshold and 32 MiB cap are unchanged. Memory is released in an SEH finally block.

## v0.5.1 lightweight telemetry
The wrapper collects relaxed atomic totals for all Clone calls, completed allocation sites, calls that never reached the site, zero and positive vertex counts, native/heap/skip routes, large requests and successful large heap routes, peak vertex count, peak request bytes and cleanup failures. No threads, timers, background logging or additional hooks are used. Existing first 16 events per route and 32 large events remain bounded. Outside these, a log is written on the first nonzero/heap/large/skip/bypass, when allocation-size tier crosses a larger milestone, on cleanup failure at power-of-two failure counts, and once per 1,024 invocations. Summary snapshots are relaxed and can be slightly inconsistent across concurrent threads; they are observational, not decisions for the game.

Example: decal_fix event=summary calls=... zero=... nonzero=... heap=... large_heap=... peak_vertices=... peak_bytes=... cleanup_fail=...

## v0.5.1 lifetime hardening
InstallReport exposes retain_clone. An entry patch that was ever committed preserves the published Clone pointer and its lifetime even if the first instruction-cache flush failed and a subsequent rollback restored original bytes. A new deterministic test injects that failure after the CAS and checks that the entry bytes were restored and ownership retained. If no patch was ever committed, rejection still clears the published pointer and releases the candidate. Existing suspension and atomic CAS logic remain unchanged. Startup patching is still best-effort and not mathematically race-free.

## Validation
Install the artifact to the game root, set bin/neko/plugins/L4D2DecalResearch.ini to Enabled=1 and ActiveFix=1, then fully restart. Prefer local -insecure for stress tests. Examine logs for decal_scope status=verified and decal_fix status=installed, then watch summary counters, especially nonzero, large_heap and peak_bytes. If no installed line occurs, the fix was not active. High-poly real gameplay may be needed to exercise large allocations; a crash is NOT required to validate those counters. Record any crashes with an independent dump for callstack correlation. Multiplayer deployment must respect server rules; VAC compatibility remains unverified. No automatic VAC bypass or concealment behavior is implemented.

Prior v0.5.0 field sample reached decal_fix status=installed with 19 threads, 3 accepted external detours and 15 logged native zero-vertex allocations. Those limited first-route samples do not establish all future invocations remained zero. This version is meant to resolve that observability gap with minimal runtime overhead.
