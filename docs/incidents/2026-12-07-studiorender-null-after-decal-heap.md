# INC-2026-12-07: StudioRender null read immediately after real high-poly AddDecal heap allocation

**Status:** open / cause unconfirmed / no production code change recommended  
**Tracking:** [Issue #1](https://github.com/yeyunyyds/L4D2CheckAndFix/issues/1)  
**Research baseline:** `research/decal-stack-heap` at v0.5.1 (`27ef124`)  
**Source consulted:** A potentially unauthorized L4D2 engine source mirror.  
**Observed date:** 2026-12-08 01:18:29.183 UTC / 2026-12-07 17:18:29.183 PST.

## 1. Raw observations and provenance

- Exception text inside user-supplied `9c3f1958-4a26-4f2c-8aa2-318ee856ab16.zip` (archive SHA256: `b82280ed7f7333afe2ec21eecbb3a85725edaa3cd5fb9ca6b356fa00489cad7e`). Contents: client and host bridge logs, exception snapshot, session info, lock marker; **no minidump/full dump**.
- Session client PID=4136, 32-bit, bridge build `l4d2-1.3.6+7b299c1447a1a216`. Thread TID=7600.
- **Fault:** `0xC0000005`, READ address 0. `EIP=0x78A51415`, `studiorender.dll` base `0x78A50000`, RVA `0x1415`; `EAX=0`, `EDX=0`, `ECX=0x78B02940`, `EBX=0xCCB20F50`, `ESI=1`, `EDI=0x0115A344`, `ESP=0x0115A2E0`, `EBP=0x0115A2E4`.
- Best-effort frame-pointer trace (addresses are return frames, **not yet proven function entrypoints**): `studiorender +0x1415 <- +0x50BA <- +0x65D8 <- +0x67DC <- +0x6321B <- LDGFStudioObserver +0x4A74 <- studiorender +0x6A35D <- left4neko +0x6222A`. The observer's appearance is **not proof** of blame.
- Decal v0.5.1 installed successfully at `01:14:49.858Z`: `decal_scope status=verified`, three validated external entry detours, `retain_clone=1`, 19 threads.
- At `01:18:29.116Z` and `01:18:29.179Z`, TID=7600, two **actual** `route=heap vertices=174593 bytes=2095120 cleanup=ok` entries. First was ~67 ms before the fault; second ~4 ms. `174593*12=2095116`, aligned to 16 bytes => `2095120`.
- After the first large allocation summary: 201 wrapper calls, 168 allocation-site hits, 33 bypasses; 16 zero and 152 nonzero-vertex calls, 167 native and one heap; `large_heap=1`, `peak_bytes=2095120`, `cleanup_fail=0`. A second large heap route follows.
- Same session CheckAndFix: `IVPHullGuard`, `BoneCacheGuard`, `WeaponTeleport` active; `StudioModel` disabled. There are **no new guard-hit records** for that session.
- LDB `CreateTexture` HRESULT `0x8876086C` at ~01:17:17.664Z (~71.5s before exception). It does **not** coincide with the fatal instruction, so causal relationship unknown.
- **Different exception class from original suspected `0xC00000FD` stack overflow.** The present evidence confirms the large-heap workaround was used; it does not prove the workaround caused or prevented this new null read.

Source files supplied: `L4D2DecalResearch(9).log` SHA256 `94bf93ccc748d958d87d90e1c496fec99425b9e7e7bf86ad646e6d81c6990d1a`, `L4D2CheckAndFix(7).log` SHA256 `af23d294f0e8a3e8ca55c4da359232a421064e3a4411780296fa717a9b0d56e3`.

## 2. Source-level path A: producing projected vertices

`src/studiorender/r_studiodecal.cpp`, lines 995–1054:

`ComputeVertexAllocation` walks model body parts, meshes and LODs, avoids duplicate mesh allocation, and sums `pMesh->numvertices` when materials permit decals. A count of 174593 is therefore the transient per-model projection count, **not** a count of actually visible decal triangles. The function itself warns in source that it projects every vertex and is costly for high-polygon models.

Same file lines 1296–1326: desktop `CStudioRender::AddDecal` originally allocates `m_pMeshVertices` and then `m_pVertexBuffer` with `stackalloc`. Research clone changes **only the second large transient vertex-buffer allocation** from stack to per-invocation heap, preserving the rest of the engine sequence and per-call SEH cleanup.

Read ProjectDecalsOntoMeshes, lines 1060–1201: it stores projected result data into `build.m_pVertexBuffer`. Then `AddDecalToMesh` lines 689–735 reads the transient buffer; `AddVertexToDecal` lines 447–483 **copies** attributes into persistent `m_pDecalMaterial->m_Vertices`. This visible path does not appear to deliberately store the temporary buffer's raw pointer beyond `AddDecal`. That weakens a simple 'expected pointer stays alive after return' theory, **but does not exclude a write out of bounds or a hidden pointer retention path**.

**Additional unvalidated index trust boundary:** In `ProjectDecalsOntoMeshes` lines 1130–1176, `nMeshIndex = pGroup->m_pGroupIndexToMeshIndex[v]` is used to address `meshBitVec` and `pVertexInfo[nMeshIndex]` without an adjacent explicit `0 <= nMeshIndex < pMesh->numvertices` bounds check. An internally inconsistent model VTX/VVD/meshgroup mapping could therefore affect projected scratch-buffer bounds. This is a **source-visible trust boundary**, **not evidence** that the involved model had an invalid mapping. Any proposed guard must be based on audited actual mesh sizes, not a blind exception suppression.

**Concrete pre-existing fragility:** `ProjectDecalsOntoMeshes` returns `false` when a model has neither normal nor thin vertex data lines 1100–1109. `AddDecal` calls it line 1326 **without testing its boolean return**, then continues with decal generation. If a model in fact hits that false path with nonzero vertices, uninitialized/partially initialized temporary vertex entries can be consumed. This deserves follow-up but is **not proven** to be the present fault.

## 3. Source-level path B: subsequent model render / shared state

`src/studiorender/studiorender.cpp`, lines 419–508: `CStudioRender::DrawModel` sets renderer member pointers (`m_pRC`, `m_pStudioHdr`, `m_pBoneToWorld`), traverses skinning/rendering, calls `DrawDecal` for existing decals, then clears selected member pointers. This is global object state and is sensitive to invalid input or reentrant call sequences.

`src/studiorender/r_studiodecal.cpp`, lines 1213–1237, 1454–1457: `AddDecal` also overwrites and later **clears** `m_pRC`, `m_pStudioHdr`, `m_pBoneToWorld` rather than restoring previous state. If nested calls ever reach these methods on the same `CStudioRender` instance, an outer render could see unexpected null state. This is a **conditional reentrancy hypothesis**, not an assertion that reentrancy occurred.

`src/studiorender/studiorendercontext.cpp`, lines 2367–2440, 2723–2731: DrawModel can be executed immediately or through a material-system call queue; AddDecal uses `QUEUE_STUDIORENDER_CALL_RC`. Neither path can be assigned to current raw return addresses absent binary symbolization.

`r_studiodecal.cpp` lines 1952–2043, 2093–2165 shows `DrawDecalMaterial` and `DrawDecal` read the **persistent copied decal list**, not the short-lived AddDecal vertex buffer. Invalid persistent data can therefore be latent until a later model draw, but the present faulting routine is **not mapped yet**. `PreDrawDecal` also contains an engine comment about lighting-state overwrite without restoring it [lines 2059–2086]; record as background, **not** as crash attribution.

## 4. Critical unknown: RVA 0x1415 has not been mapped to source

The provided archive has no `studiorender.dll` executable image, disassembly, PDB, instruction bytes, or memory dump. A source-code function name cannot be deduced from RVA by file order; compiler optimization, linker order and binaries matter. The register dump (`EAX=0`, `EDX=0`) **does not prove** which object pointer was dereferenced because the actual faulting instruction is unknown.

Required next diagnostic: inspect **the exact SHA256-matching** `studiorender.dll` with x86 disassembler or debugger. At minimum capture bytes around `0x1415`, locate containing function start and control-flow predecessors for `0x50BA`, `0x65D8`, `0x67DC`, `0x6321B`; map the null base and member offset to relevant source. Avoid mapping raw RAs to symbols by guess. Then inspect the actual installed `LDGFStudioObserver.dll` and corresponding code around its `+0x4A74` frame for any non-transparent DrawModel forwarding or reentrancy, without assuming the observer caused the fault.

## 5. Priority and acceptance

1. **P0:** preserve crash snapshot and identify exact fault instruction + pointer chain using matching game binary/dump.
2. **P1:** validate whether projection failure (`ProjectDecalsOntoMeshes(false)`) and/or nested StudioRender state mutation is plausible for the model and the observer's callbacks. Only add read-only bounded evidence if necessary.
3. **P1:** audit temporary heap bounds/ABI and copy-into-persistent-decal path under 174593-vertex synthetic inputs; ensure no data escapes the per-call cleanup scope.
4. **P2:** compare a no-Decal-hook control session and a no-observer control session only if appropriate and feasible; low-frequency crash absence has weak discriminatory value.
5. **Do not** land a null guard at 0x1415, expand hooks, rework cache code, or merge Decal into main without determining the actual dereference. Keep the current v0.5.1 research fix isolated.

**Confidence statement:** High confidence in fault code/offset, the two real heap events, and the concrete code paths cited. Low confidence in causal attribution. This is not a proof that Decal, LDGF, LDB or CheckAndFix caused the fault.
