# ABCEF research checkpoint — paused 2026-12-06 (Pacific time)

Status: user requested suspension and archival. Do not continue implementation, instrumentation, data collection, CI or release until explicitly requested. This checkpoint is documentation only. Existing CAF repair/diagnostics and LDB branches are unchanged.

## Retained material

- [Source audit and experimental design](ENGINE-OPTIMIZATION-RESEARCH.md), commit `cebbd22d`.
- [Retail A/B/C/E/F call paths](ENGINE-RETAIL-ABCEF.md), commit `e6643c21`.
- [MaterialSystem queue and VProf audit](ENGINE-QUEUE-VPROF-AUDIT.md), commit `eee69b17`.
- `tools/engine_retail_profiles.json`: identities of five supplied x86 DLL samples and 44 recorded instruction windows; offline verifier `tools/verify_engine_retail.py`. No proprietary game binaries included. Static evidence is not live-image or runtime verification.
- LDB R3 baseline research record: `625d66416bacf77bc1510ac95c9e1b82010e7db4`; API-to-wire difference 6,538,244 in 100.344 s, reconstructed 10.765% command reduction (not an independent dedup-only counter or measured FPS gain).
- Historical research consulted a potentially unauthorized L4D2 source mirror as a mechanism reference, not proven exact retail source. The direct identifier is withheld to avoid further distribution; independent verification using authorized sources is required.

## Disposition

| Direction | Retained result | Remaining gate |
|---|---|---|
| A | Legacy index binding path mapped; repeated binding condition identified | Preserve metadata and actual device-state validity; measure incremental cost over R3 |
| B | Flex and instance color stream bindings mapped | Complete tuple/epoch and external state validation |
| C | Forced skinning constant writes mapped | Measure redundant values and prove state validity; do not globally remove force |
| E | Base/light pass and repeated model preparation mapped | Establish actual timing and input/output equivalence; never omit lighting pass |
| F | Native Flex calculation cache and separate per-group dynamic packing mapped; immediate and queued submission distinguished | Measure packing cost first; CPU data reuse only if beneficial and equivalent; GPU offset reuse blocked pending lifetime proof |
| D/G | Paused/excluded | No work authorized |

No new runtime hook or optimization implementation from this research. No measured incremental FPS gain or verified runtime safety. Keep LDB R3 as generic state filtering. Do not lower visual fidelity.

## Last field attempt

User tested flashlight OFF then ON and uploaded console.log (3192 lines). Previous review did not locate VProf reports in that file. User subsequently confirmed there is console output but could not locate saved reports. The actual VProf report contents, renderer node timing and comparable FPS samples remain unavailable; neither absence of VProf output nor a failed profiler is established. No performance conclusion from this attempt. Do not treat report commands as proof of successful file capture. No raw log or DLL committed.

If explicitly resumed, obtain two labeled reports (OFF then ON) and repeat matched captures if necessary. Manual commands are sufficient; key bindings are optional and not recommended if they replace user bindings. Issue vprof_on, vprof_reset, report command, and vprof_off separately with at least one frame between commands because the deferred callback can be replaced. Use native output or copy console text; report file location remains unconfirmed. VProf ConsoleLogger may override con_logfile when con_debuglog is off, so setting con_logfile alone does not guarantee capture at that filename. Measure FPS separately with profiler disabled. If native profiler cannot provide the required nodes, reconsider a narrowly scoped attribution experiment only with user approval. Do not assume D/G are authorized.

Research paused at static evidence plus incomplete field measurement; no build, no CI, no release.
