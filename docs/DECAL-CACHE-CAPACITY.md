# Decal research: separate render-cache capacity and initialization gates

Baseline: research/decal-stack-heap e039d34 (v0.5.1). This follow-up does not modify the game, active repair, entry installation, heap threshold or released plugin. It adds an offline defensive accounting policy and regression tests only.

## Evidence

The existing incident records two successful large scratch allocations (174,593 vertices, 2,095,120 aligned bytes each), followed by a different failure during multibone decal rendering. Successful scratch cleanup does not establish that subsequent render caches were valid. See [incident](incidents/2026-12-07-studiorender-null-after-decal-heap.md).

Observations from the L4D2 engine source mirror:
- flexrenderdata.h: fixed-capacity flex/world storage and index arrays; dictionary and index fields have narrower representations than the aggregate counters.
- flexrenderdata.cpp: model generation resets accounting; per-body/model/mesh setup establishes dictionary storage. Cache accounting and the AddDecal scratch allocator have distinct lifetimes and capacities.
- studiorender.cpp: draw code assumes model rendering has established state before drawing decals.

A larger AddDecal buffer is not a larger rendering cache. Capacity, representability, and cache initialization are separate contracts. The projection count is not the render cache's measured usage; do not substitute one for the other. This source review does not establish that a cache capacity failure occurred in the recorded incident, and does not resolve the missing model dictionary.

## Offline test gate

`src/decal_cache_budget.hpp` expresses a generic checked capacity reservation. `tests/decal_cache_budget_test.cpp` exercises zero-size requests, independent entry-count/index/array limits, exact endpoints, cumulative accounting, arithmetic near the integer limit and unchanged state on rejection. All limits in the test are synthetic. The helper is not linked into the DLL, does not inspect process memory, and is not a game-specific patch. The existing native CI runs this test as an independent gate.

## Next decision

Keep v0.5.1 as the active research baseline. Collect model-cache initialization status and aggregate usage through supported diagnostics or a local crash dump; record whether the current render reached normal cache initialization, whether the requested dictionary exists, and whether capacity accounting remains consistent. Preserve the existing AddDecal telemetry and distinguish unique per-render mesh reservations from projected vertices. A capacity redesign should only be considered after these measurements, and must address storage, field representation, lifecycle, alignment and compatibility together. Do not change an isolated capacity constant or treat the missing cache pointer as proof of insufficient capacity.

No new runtime hooks, binary changes, release, or main/framework merge in this step.

## 2026-12-08: actual EKU source-model geometry confirms an over-capacity *potential*

The original user-supplied Zoey/Francis EKU ZIPs were recovered and parsed **offline** (ZIP → embedded VPK1 → survivor MDL49/VVD4). The internal MDL/VVD checksums match within each pair; no game process or binary was modified. A reproducible, read-only parser is [`tools/decal_model_capacity.py`](../tools/decal_model_capacity.py), with synthetic regression tests in [`tools/test_decal_model_capacity.py`](../tools/test_decal_model_capacity.py).

Both models have the identical relevant mesh topology:

| Actual model property | Verified value |
|---|---:|
| VVD LOD count | 1 |
| VVD vertices in that LOD | **174,593** |
| Bodyparts / selectable models at body=0 | 31 / 31 |
| Meshes (total across selected models) | **48** |
| Meshes with flexes | 0 |
| Largest individual mesh | **19,495** vertices |
| Sum of selected mesh vertex counts | **174,593** |
| `MAXSTUDIOVERTS` in PC source | **65,536** |
| First worst-case cumulative crossing (body order) | body 14, model 0, mesh 0: 53,894 → **72,312** |

The aggregate 174593 matches the real AddDecal projection count in the crash log: this independently connects the uploaded model files to the allocation geometry. No individual mesh exceeds 65536; the risk is **aggregate cache reservations across distinct meshes in one DrawModel render**, not a single oversized mesh.

Relevant engine contracts:
- `studio.h`: `MAXSTUDIOVERTS=65536` on PC.
- `flexrenderdata.h`: three `CacheIndex_t[MAXSTUDIOVERTS+1]` arrays; `CacheIndex_t::m_VertexIndex`, `CacheDict_t::m_FirstIndex` and `m_IndexCount` fields are 16-bit except aggregate `m_IndexCount`.
- `SetupComputation` reserves *an entire mesh* the first time that mesh's cache is computed in a render, rather than reserving only currently drawn decal vertices.
- `CreateWorldVertex` indexes `m_pFirstWorldIndex[vertex]` with no adjacent aggregate bound check. The matching crash DLL's RVA `0x1170` has the same direct memory access and no aggregate range check.
- `StartModel` resets the *per-render* index count, so a large VVD total is not automatically a per-render cache reservation.

The array layout is more concerning than its nominal limit alone: in the matching x86 binary, the world index array begins at renderer-relative offset `0x34359C`; the following `m_CacheDict` vector begins at `0x3835A0`. Their difference is `0x40004 = 4 × 65537`, exactly the size of the `MAXSTUDIOVERTS+1` index array. A constructed case where a cached mesh base plus vertex index reaches **65537** would address the following dictionary metadata. Separately, `m_FirstIndex` is stored as `unsigned short`, so a cumulative base over 65535 can truncate/alias, even if an out-of-bounds access is not taken. This is a verified **index-representation/adjacency hazard**, not proof that the crash instance executed that access.

**Updated decision:** this model-specific evidence raises the priority of the capacity/index hypothesis substantially. It does **not** prove the reason for the observed null model-vector pointer: `m_IndexCount` rises only for distinct meshes for which `SetupComputation` was actually run in the *same draw*. The old log reports projected vertex totals but not the render-cache reservation sequence, so we cannot assert a real overflow. A blind increase in a compile-time limit is not ABI safe because it shifts embedded `CStudioRender` member offsets and leaves 16-bit index fields inadequate.

The next narrowly scoped fix prototype should validate aggregate per-render reserved-mesh index ranges *before* permitting the cached decal path; an unsafe range should use a properly verified **uncached direct-transform fallback** for that vertex/material, or a pre-builder skip with fully balanced mesh state. Preserve existing AddDecal heap allocation and default-off research settings. No DLL, hook or main-branch behavior was changed here.

## 2026-12-08 follow-up: exclude Flex/Eyeball path for the incident model

Additional direct MDL49 field inspection of the original Zoey survivor (not its unrelated view-arm model) finds **0 eyeballs across all 31 selected bodypart models** and **materialtype=0 for all 48 meshes**. The mesh-level Flex count was already 0. The model therefore does not enter `R_StudioDrawEyeball` or the `R_StudioFlexVerts` computation solely by virtue of this geometry. The source's other `SetupComputation` sites, in `R_StudioProcessFlexedMesh_StreamOffset` and the software Eyeball path, do **not** explain this specific survivor's *ordinary no-flex* rendering. The current priority remains the multi-bone decal cache path (or abnormal state/memory interaction), not an all-model software-flex redesign. This narrows the target but does not prove which mesh reservations were reached at the crash.

An offline [cached/direct/reject route policy](../src/decal_cache_route.hpp) and [test](../tests/decal_cache_route_test.cpp) now model three outcomes: use native cache only with consistent dictionary and representable ranges; route to uncached engine transform for verified geometry when cache is missing or saturated; reject corrupt mesh, vertex or transform inputs. `reject` is **not** currently safely handled by a live rendering hook and is a blocker for installation. The helper does not read engine memory and never mutates cached render state.

The [offline DrawMultiBoneDecals clone feasibility builder](../tools/decal_uncached_clone.py) is **not a running plugin**. It verifies the complete 600-byte native function SHA (`da88f859bd737da2ea6d55916eb692a75344169e48014faffdedc190e957800c`), relocates original callsites and its single PE HIGHLOW absolute reference, increases native stack local storage by 32 bytes (`sub esp,0x10 → 0x30`), and replaces 13 bytes at RVA `0x50AD` with an offline dispatch. The test-only hypothetical dispatcher calls a not-yet-implemented `__stdcall(cache*,mesh*,vertexIndex)` callback. If safe, it invokes the original SetupComputation/CreateWorldVertex functions; otherwise it uses `[ebp-0x30]` as the 32-byte position+normal scratch. Both paths converge at native RVA `0x50C5`: the original `R_StudioTransform` (+0x2520), `R_StudioRotate` (+0x25F0), 0.1-normal offset and the native MeshBuilder advance remain unchanged. The exact untouched body in the two archived DLL samples is identical. Independently recreated local assembly verification confirms a **653-byte** prototype, **53-byte** dispatch stub, 29 modified bytes inside the function body, and the original preserved builder output path.

**Remaining critical safety gates before enabling:** the guard needs validated live body/model/mesh dictionary pointers, per-render index/world counters, and the StudioHdr/DecalVertex bone/pose validity; existing three-argument dispatcher does not yet provide enough information to validate every unsafe-input path. A reject decision must avoid beginning or must safely finalize the affected material's MeshBuilder rather than returning mid-vertex-loop. A full SHA plus exact live target-code, entry-point conflict and quiescence check is essential. No new entry hook, CI build job, installed DLL or released game behavior was changed.

**Provenance:** This research consulted a potentially unauthorized L4D2 engine source mirror.
