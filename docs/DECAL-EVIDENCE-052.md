# v0.5.2 evidence kit (no new runtime repair)

Goal: determine the cause of the later multibone decal cache failure without redesigning the renderer. Retain the verified v0.5.1 runtime and configuration. The sparse-cache architecture investigation is suspended; its tests remain historical regression checks, not an implementation target.

## One normal local play session

Keep the current v0.5.1 DLL, installed settings, model, and other plugins unchanged initially. Fully restart the game. Play normally; no forced crash or special stress workload is required. Preserve the fresh Decal log and existing CheckAndFix/LDB crash report if a crash occurs. Record whether LDGF Observer was enabled, whether the game was local/offline, map/model selection, and whether a dump was produced. Preserve timestamps and process identity.

The package includes an optional read-only parser (Python 3.8+):
    python tools/decal_evidence.py PATH_TO_L4D2DecalResearch.log > decal-evidence.json

It separates process sessions, retains a bounded sample of large successful/failed allocation records, and reports separately observed counter maxima. It does not inspect live processes or modify files. A JSON report is optional; the raw log is sufficient if Python is unavailable.

A crash dump, if already produced by an approved local diagnostic mechanism, can be examined locally using standard debugger facilities. Microsoft documents per-application WER local dumps at https://learn.microsoft.com/en-us/windows/win32/wer/collecting-user-mode-dumps ; applications with their own crash reporting are not supported by that mechanism, so a dump is not guaranteed in the current plugin environment. Do not change global crash settings or upload full process memory automatically. Review diagnostic files for private data before sharing.

## Decision gates

| Question | Evidence currently available | Required additional evidence |
|---|---|---|
| Was heap migration used? | Allocation log and counters | Same-session log |
| Did owned allocation cleanup fail? | Existing cleanup samples/counter | Same-session log; absence is not proof |
| Did the renderer initialize the selected cache? | Not measured | Local diagnostic evidence |
| Was capacity exceeded? | Not measured | Actual per-render cache occupancy and limits |
| Was the render path nested or interrupted? | Not measured | Local diagnostic evidence |
| Is persistent decal data coherent? | Not measured | Local diagnostic evidence |

Do not treat timing, missing logs, or the earlier projection count as proof of cache corruption or capacity exhaustion. No new live hooks, binary patch, or engine modifications in this kit. A second session with the observer disabled is a conditional control only if the first session provides useful evidence. Do not change multiple variables at once.

No full-dump collection, live debugger, or gameplay test was performed for this commit. The new parser has synthetic unit tests in CI. The artifact includes the unchanged v0.5.1 DLL and the v0.5.2 offline evidence kit; it is not a new runtime version.

## Archived-log baseline audit (2026-12-08 UTC)

Re-read the previously supplied cumulative `L4D2DecalResearch(9).log` (179 lines; same archive referenced in the incident, not a new gameplay test). Grouped the log by observed launch/process and counted explicit allocation samples, not inferred total calls.

| Runtime | Installed sessions | Explicit native allocation samples | Explicit heap allocation samples | Largest sampled vertex count |
|---|---:|---:|---:|---:|
| v0.5.0 | 3 | 15 | 0 | 0 |
| v0.5.1 | 1 | 16 | 2 | 174593 |

Two v0.5.0 sessions end at installation in this log; the other contains fifteen zero-vertex allocation samples. None provides a positive high-vertex exposure control. The v0.5.1 session has two successful large heap samples, both 2095120 bytes, and a later separate render fault documented in the incident. The final available summary precedes the second heap sample, so its heap count of one must not be mistaken for the final session total. Absence of further log entries is not evidence of successful shutdown or proof of no additional work.

**Decision:** no retrospective evidence supports attributing the new fault to the heap route or clearing it as a cause. The next useful evidence is a fresh v0.5.1 session with unchanged environment and ordinary gameplay; collect its raw log even if no crash occurs. If the same render fault recurs, preserve its ordinary crash diagnostic and compare session identity and actual allocation exposure. If it does not recur, record observed high-vertex exposure rather than treating elapsed play time alone as proof. No new runtime build, capacity experiment, or engine modification is justified by this archived log.
