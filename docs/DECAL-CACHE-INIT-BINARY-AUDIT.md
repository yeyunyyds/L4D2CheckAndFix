# Decal render-cache null read: exact binary contract audit

Status: **offline research only**, 2026-12-08 UTC. No runtime fix, new hook, CI, or release.
Follow-up to [INC-2026-12-07](incidents/2026-12-07-studiorender-null-after-decal-heap.md). Engine source consulted: a potentially unauthorized L4D2 engine source mirror.

## Inputs and binary agreement

The incident's `studiorender(10).dll` is SHA256 `a7efe8304d0e0bb5cfa87193d234670ea59ead1323d43a10da60b2fbd6f65d14`, exactly the previously reported crash-target module. Independently supplied `studiorender(20261208-015555).dll` has SHA256 `3f5f5b0f539e8ad22bcfc4381be41571257c0c29e8061057682f9b8525ca7b85`. Both are 634672 bytes, and differ in 5715 file bytes (some in headers / relocation data); this is **not** an execution comparison. The following relevant *file-mapped* code ranges are byte-for-byte identical in both DLLs, with .text RVA 0x1000/file offset 0x400:

| Function / inspected region | RVA interval | Bytes changed |
|---|---|---:|
| SetupComputation | 0x13F0–0x1510 | 0 |
| SetBodyModelMesh | 0x40B0–0x416E | 0 |
| DrawMultiBoneDecals | 0x4FA0–0x5180 | 0 |
| DrawDecalMaterial | 0x6470–0x6800 | 0 |
| DrawModel | 0x63080–0x63400 | 0 |
| DrawModel context caller | 0x6A300–0x6A380 | 0 |
| AddDecal | 0x83E0–0x891C | 0 |

These are **inspected intervals**, not formal whole-function extents or proof that all external state is equivalent. Other parts of the DLL differ. The old file is not established as a clean official build.

## Deterministic invalid-cache transition

The exact binary's `SetBodyModelMesh` at RVA 0x40B0 stores body/model/mesh indices (object offsets 0x3835B8/BC/C0), checks each against nested vector counts (including body count at 0x3835AC), and, if any level is absent/out of range, jumps to RVA 0x414B. That fallback **clears** the three current-cache pointers at 0x3835C4/C8/CC and returns. It does not allocate or report an error. This is a meaningful retail-binary difference from the simple unchecked inline source presentation in flexrenderdata.h: use binary behavior for the crash analysis.

`IsVertexPositionCached` uses the current-world-index pointer and returns false if it is null (see flexrenderdata.h). DrawMultiBoneDecals then follows that false branch to **unconditional** `SetupComputation`: the exact instruction at RVA 0x50B5 calls RVA 0x13F0. No revalidation occurs between them.

`SetupComputation` at RVA 0x13F0 dereferences the nested cache directly. The incident's RVA 0x1415 instruction `8B 04 82` is `mov eax,[edx+eax*4]`. At the exception: EDX=0, EAX=0 (model index 0), ESI=1 (mesh index 1). The backing pointer for the selected body's *model vector* is null. **Body index and its bounds are not recoverable from the recorded exception registers**. This may be a missing vector for a valid body, an invalid/stale body index reading a null-like slot, or corruption. It does *not* demonstrate index capacity exhaustion or corruption by the heap allocator.

Conditional call-flow counterexample, source+binary verified:

```
SetBodyModelMesh(body, model, mesh)
  -> invalid/missing dictionary slot
  -> currentWorldIndex = null; return
IsVertexPositionCached(vertex) -> false
SetupComputation(mesh)
  -> dereference nested vector with no corresponding guard
  -> possible null read at +0x1415
```

This establishes a **specific fail-open handoff**, not which upstream condition produced the invalid dictionary.

## Conditions that can create the missing precondition

- DrawModel calls `StartModel`, then `R_StudioRenderModel`, then draws decals when `m_pStudioMeshes != 0` and selected flags permit. The source comment itself acknowledges that decal drawing assumes the model actually rendered. A non-null mesh-data pointer does **not** establish that cache initialization ran.
- R_StudioRenderModel returns early for `drawEntities == 2` (bones) or `== 3` (hulls), before R_StudioRenderFinal executes `SetBodyPart` and `SetModel`. Ordinary DrawModel flow can still reach DrawDecal if its separate gate allows. This is a source-confirmed route to *skipped initialization*, **not evidence** that drawEntities was 2/3 in the incident.
- On the ordinary non-debug model path, `R_StudioRenderFinal` calls `SetBodyPart` and `SetModel` for every selected body part, whether the meshes are subsequently visible or not. A mere skipped mesh or bodygroup model-index change is **insufficient by itself** to explain the null *model-vector backing pointer*. An invalid stored decal body index, interrupted/nested rendering state, or corruption remains more relevant than mesh-level capacity.
- AddDecal retains body/model/mesh references in decal vertices. Later rendering trusts their compatibility with the current studio header/cache. A stale or inconsistent body index is a separate candidate; the supplied logs do not identify the faulting decal vertex or its body index.
- The incident's observer return frame proves execution passed through LDGFStudioObserver, **not** that observer changed arguments, state, or forwarding. Archived LDGF ZIPs inspected here contain observer **logs only**, not the plugin source/binary used at the incident. Exact forward/trampoline code remains unverified.
- `cl_skipslowpath` exits DrawModel before both render and decals; translucent-only and shadow-depth paths explicitly suppress normal decal drawing. These specific gates should not be treated as independent proofs of the observed fault.

## Recommended minimal repair investigation

1. **Keep the AddDecal heap fix isolated**: the two successful 174593-vertex heap allocations were cleaned up; this distinct later null read is not proof of heap causation. Do not add a cache capacity increase or change 32 MiB scratch policy.
2. **Determine the rejected level before patching**: distinguish (a) valid body index with no model-vector backing, (b) body index outside the current dictionary/header, (c) present vector with corrupt contents. The earlier exception lacks the required `m_Body`, vector counts and decal vertex body ID. Static analysis has narrowed the alternatives but cannot choose among them.
3. **Prototype a narrow, fail-closed *decal-render* precondition**, only after exact binary/ABI and failure-path validation. The intended behavior is to skip affected decal material without drawing or mutating partial mesh state when its body/model/mesh cache contract is invalid. Merely returning early from `SetupComputation` is **not safe**, because the caller unconditionally proceeds to `CreateWorldVertex`. Likewise returning false halfway through `DrawMultiBoneDecals` after writing a partial mesh may break builder/index consistency. A pre-`meshBuilder.Begin` guard is a candidate but might require an expensive walk and a new compatible hook; no patch is authorized by this research alone.
4. If existing native Observer diagnostics can capture the faulting body index and DrawModel flags without adding hooks, prefer that one targeted signal over more heap logging. Do not assume the available zipped observer logs reveal runtime cache structure.
5. Validate a candidate fix with exact binary preflight, explicit reject-on-version/conflict semantics, and a targeted synthetic invalid-cache scenario before any gameplay exposure; no broad instrumentation or repeated full builds.

**Decision:** prioritize cache state *validity and render preconditions*, not allocation size, blanket null-pointer suppression or global decal disable. This report adds no runtime changes.

## 2026-12-08: reproducible offline handoff verifier and repair boundary

Added [`tools/verify_decal_cache_handoff.py`](../../tools/verify_decal_cache_handoff.py) and [`tools/test_decal_cache_handoff.py`](../../tools/test_decal_cache_handoff.py). This checker reads an unmodified **file**; it neither loads the DLL nor opens the game's process. It parses PE32 .text through actual section headers, requires one of the two known SHA256 fingerprints for its normal acceptance result, and verifies ten exact instruction anchors across body/model/mesh bounds checks, the null-world-cache branch, the unconditional SetupComputation call and the later CreateWorldVertex call. It explicitly returns `runtime_patch_authorized=false` even on a passing file. It is NOT an installation preflight or a live-code verification substitute.

Command (optional, Python 3.8+): `python tools/verify_decal_cache_handoff.py PATH_TO_STUDIORENDER_DLL`. Both supplied DLL snapshots pass the offline fingerprint/anchor check. Synthetic tests cover the complete anchor set, fail-closed mutations, unknown identity, invalid PE/architecture and truncated .text. Local tests passed. The existing research CI Python test gate now discovers both evidence and handoff tests; no additional executable build job was added, and commits carry `[skip ci]` to avoid another all-target build for this research-only change.

### Why the tempting tiny patch is not ready

The exact decoder reaches `RVA 0x5052 mov eax,[esi+0x3835CC]`, `+0x5058 test eax,eax`, `+0x505A je +0x50AD`. The cache-miss path at `+0x50B5` calls `SetupComputation (+0x13F0)` and unconditionally calls `CreateWorldVertex (+0x1170)` at `+0x50C0`. Therefore an early return from SetupComputation leaves its caller in an invalid state. Replacing the cache-miss branch with an early return from DrawMultiBoneDecals is also unproven safe: the parent mesh builder has already begun and earlier vertices of the same material may have been emitted.

The two viable candidate boundaries are:

- **Pre-builder material validation (preferred first for safety):** before `CMeshBuilder::Begin`, check each persisted DecalVertex tuple against actual current studiohdr bodypart/model/mesh/vertex limits *and* current cache dictionary existence. If any tuple is not safe, skip drawing **only that affected material**, preserving the rest of the model. Needs accurate DecalMaterial_t/vertex list ABI and a safe interception point; complexity and O(decal-vertex-count) traversal must be measured. Do not allocate missing cache vectors based on untrusted indices.
- **Per-vertex direct-transform fallback (future optimization):** on a null cache route, use the original engine's skin/rotation logic to emit the uncached decal vertex and still advance exactly one builder vertex. This could retain more visuals and avoid whole-material scans, but only after verifying all vertex, bone, matrix, builder and x86 call contracts. No instruction rewrite or clone has been implemented.

A debug-path-only `drawEntities=2/3` suppression is narrower but does not address invalid saved DecalVertex indices under normal rendering. Do not confuse a candidate fallback with established crash cause. Because `m_Body` and the actual decal vertex record were not captured, neither candidate is yet qualified for live installation. A future runtime prototype must have independent default-off enablement, the same strict module/entry identity checks as the heap fix, and exactly scoped failure metrics. No heap policy changes, released DLLs or CheckAndFix main merge in this step.
