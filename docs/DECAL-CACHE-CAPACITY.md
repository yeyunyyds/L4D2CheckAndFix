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

### Revised safe single-entry design (supersedes the prior 0x50AD prototype)

The first offline prototype branched only at the SetupComputation miss site (RVA 0x50AD); it was **too late** to protect the preceding SetBodyModelMesh dictionary access and required special handling to bypass the following CreateWorldVertex call. That prototype is obsolete. The active [offline clone verifier](../tools/decal_uncached_clone.py) now redirects just the 8-byte instruction window at **RVA 0x5037**, directly **before** SetBodyModelMesh (RVA 0x504D), the cache-pointer reads (RVA 0x5052) and SetupComputation (RVA 0x50B5). It therefore never touches the dangerous dictionary on the direct path.

The cloned function's exact full 600-byte SHA256 is `da88f859bd737da2ea6d55916eb692a75344169e48014faffdedc190e957800c`, identical in both archived versions. The prototype becomes **647 bytes (47-byte dispatch stub)** with 29 altered bytes in the cloned native body. It relocates **all five** native calls at 0x504D, **0x50B5** (SetupComputation), 0x50C0, 0x50D7 and 0x50F8; also handles one absolute reference at RVA 0x5105. The original backward vertex loop and all original mesh-builder advancement remain unchanged. Exact x86 disassembly independently confirms the 0x50B5 relocation to module + 0x13F0. The guard callback has three x86 `__stdcall` arguments `(CStudioRender*, mstudiomesh_t*, DecalVertex_t*)`; a positive result restores EDX/body, ECX/mesh, EAX/model and joins at **0x503F**. Any non-positive result uses a 16-byte-aligned 32-byte scratch within [EBP-0x40, EBP-0x11], then joins the **unchanged** native transformation at **0x50C5**.

The newly implemented, but **not installed**, code components are:

- [`decal_material_gate.hpp`](../src/decal_material_gate.hpp): allocation-free, byte-bounded validation of every 64-byte linked-list node and packed 60-byte DecalVertex, referencing StudioHdr MDL49 BodyPart/Model/Mesh, mesh vertex indices, valid bone indices and finite referenced pose matrices. Rejects cycles, malformed model offsets and non-finite data. Pure C++17 regression and the original Zoey/Francis MDLs were tested locally.
- [`decal_material_gate_native.cpp`](../src/decal_material_gate_native.cpp): read-only exact-x86 adapter for known `DecalMaterial_t` and `CStudioRender` offsets. SEH encloses potentially damaged data pointers; 8192-node and 64 MiB MDL bounds cap traversal. Requires exact module identity and correct native packing. No data is written to the renderer.
- [`decal_cache_route_native.cpp`](../src/decal_cache_route_native.cpp): read-only, O(1) pre-cache guard checking current body/model/mesh dictionary, 16-bit bounds, per-render cache cursor and cached world vertex count **before native SetBodyModelMesh**. It chooses cached only when the dictionary and all bounds are demonstrably safe; otherwise it chooses original-engine uncached transformation.
- [`decal_render_wrapper.cpp`](../src/decal_render_wrapper.cpp): future single-entry `__fastcall` detour wrapper with x86 `__thiscall` clone forwarder. An invalid material returns **false before any vertex has been emitted**; original `DrawDecalMaterial` still balances MeshBuilder::End and calls MarkAsDrawn rather than drawing. It does not suppress or swallow exceptions from original engine code.

Dedicated synthetic C++ tests for the native adapter/route/wrapper were added to the **existing** Windows research job, with no additional build job or new artifacts. Pure C++17 tests have run locally; **MSVC x86 tests and runtime installation have NOT been run**. The latest check-in uses `[skip ci]`, so a green CI status must not be inferred. There is no separate installation or detour: none of these new modules are included in the v0.5.1 DLL build, and the AddDecal stack/heap fix remains unchanged.

**Remaining installation gate:** construct and pin a clone with fully verified ASLR-adjusted live code, validate the exact 8-byte entry detour and interactions with existing hooks, install using a properly quiesced atomic transaction, and run dedicated x86 ABI/instruction tests. Only then enable by explicit default-off experiment. A confirmed current-build-specific guard is preferable to a broad capacity expansion or a new hook on every renderer helper. The original crash attribution (capacity overflow vs stale tuple/reentrancy) remains unproven; the design safely covers both *as candidate routes*.

**Provenance:** This research consulted a potentially unauthorized L4D2 engine source mirror.
