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

**Provenance:** This research consulted a potentially unauthorized L4D2 engine source mirror.
