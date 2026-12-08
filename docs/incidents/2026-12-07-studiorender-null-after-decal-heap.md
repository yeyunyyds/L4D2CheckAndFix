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

`src/studiorender/studiorendercontext.cpp`, lines 2367–2440, 2723–2731: DrawModel can be executed immediately or through a material-system call queue; AddDecal uses `QUEUE_STUDIORENDER_CALL_RC`. The exact matching DLL was subsequently supplied and the raw return addresses have now been mapped; see §4.

`r_studiodecal.cpp` lines 1952–2043, 2093–2165 shows `DrawDecalMaterial` and `DrawDecal` read the **persistent copied decal list**, not the short-lived AddDecal vertex buffer. Invalid persistent data can therefore be latent until a later model draw, and the faulting routine has now been specifically mapped to `CCachedRenderData::SetupComputation`, reached while drawing a previously stored multibone decal. `PreDrawDecal` also contains an engine comment about lighting-state overwrite without restoring it [lines 2059–2086]; record as background, **not** as crash attribution.

## 4. Exact DLL disassembly: identified fault and six-frame engine call chain (2026-12-08 update)

The user supplied `studiorender(10).dll`. **SHA256 exactly matches the earlier preflight and incident module**:
`a7efe8304d0e0bb5cfa87193d234670ea59ead1323d43a10da60b2fbd6f65d14` (634672 bytes; PE32 x86, preferred ImageBase `0x10000000`, SizeOfImage `0x453000`, PE timestamp `0x6AF27334`). Binary was disassembled with GNU `objdump -d -Mintel`; RVA arithmetic is independent of runtime ASLR.

**Confirmed machine instruction:** `RVA 0x1415` = bytes `8B 04 82` = `mov eax, dword ptr [edx + eax*4]`. The crash report has `EDX=0` and `EAX=0`, hence effective read address **0x00000000**, exactly matching the `0xC0000005` read violation. This is **not** a control transfer into the private AddDecal clone and is **not** a `0xC00000FD` exception.

The function starts at **RVA 0x13F0** and matches `CCachedRenderData::SetupComputation` in `src/studiorender/flexrenderdata.cpp`, lines 131–151, which trusts `m_CacheDict[m_Body][m_Model][m_Mesh]` to exist.

Register/dataflow analysis in exact binary:

```asm
+0x13F3  mov eax, [ecx+0x3835B8]   ; m_Body
+0x13F9  lea edx, [eax+eax*4]      ; body * 5
+0x13FC  mov eax, [ecx+0x3835BC]   ; m_Model
+0x1403  mov esi, [ecx+0x3835A0]   ; outer m_CacheDict backing pointer
+0x1409  mov edx, [esi+edx*4]      ; m_CacheDict[m_Body] model-vector backing pointer
+0x140C  mov esi, [ecx+0x3835C0]   ; m_Mesh
+0x1412  lea eax, [eax+eax*4]      ; model * 5
+0x1415  mov eax, [edx+eax*4]      ; FAULT: second-level backing pointer EDX == 0
```

**Correction to earlier generic description:** the null was **not proven to be the top-level `m_CacheDict` pointer**. It is the **inner model-vector backing pointer for the selected body part**, read at `+0x1409`. `+0x1409` successfully completed. At the exception, `EAX=0` establishes `m_Model=0`; `ESI=1` establishes `m_Mesh=1`. `m_Body` itself is not directly recoverable from these registers. `ECX=0x78B02940` is the cache object `this` and `EDX=0` is the missing inner backing pointer.

**Confirmed binary return-address chain mapped to source path:**

| Return RVA | Preceding x86 call | Source identity |
|---|---|---|
| `0x50BA` | `+0x50B5 call +0x13F0` | `CStudioRender::DrawMultiBoneDecals` → `CCachedRenderData::SetupComputation` |
| `0x65D8` | `+0x65D3 call +0x4FA0` | `CStudioRender::DrawDecalMaterial` → `DrawMultiBoneDecals` |
| `0x67DC` | `+0x67D7 call +0x6470` | `CStudioRender::DrawDecal` → `DrawDecalMaterial` |
| `0x6321B` | `+0x63216 call +0x6700` | `CStudioRender::DrawModel` → `DrawDecal` |
| `LDGFStudioObserver.dll+0x4A74` | external module frame | Observer frame on DrawModel call path; no causal attribution |
| `0x6A35D` | `+0x6A358 call +0x63080` | `CStudioRenderContext::DrawModel` → `CStudioRender::DrawModel` |

The source match is direct: `r_studiodecal.cpp` lines 1529–1578 uses `m_VertexCache.SetBodyModelMesh(vertex.m_Body,vertex.m_Model,vertex.m_Mesh)`; on a world-vertex cache miss it calls `m_VertexCache.SetupComputation(pMesh)`, exactly matching `+0x50B5`. The preceding `+0x40B0` binary is a bounds-aware setup of the same `m_Body/m_Model/m_Mesh` tuple but can leave current-cache pointers null; the subsequent `SetupComputation` assumes nested vectors are initialized. **This failure occurs while drawing cached multibone decals, not while allocating the large temporary AddDecal array.**

**Cache lifecycle is now the lead investigation.** `flexrenderdata.cpp` lines 51–101 shows `StartModel()` resets tags/counts but does not allocate dictionary vectors; `SetBodyPart()` ensures the outer vector; **`SetModel()` is responsible for allocating the inner model-vector backing array**; `SetMesh()` ensures the third-level mesh vector. `R_StudioRenderFinal` lines 426–440 normally calls `SetBodyPart` and `SetModel` before per-mesh work. Why the requested body/model pair had no inner vector is now the outstanding causal question.

**Concrete alternate execution path:** `R_StudioRenderModel` lines 272–290, also confirmed by branch instructions at `+0x10B64` and `+0x10B7B`, can return early for `m_pRC->m_Config.drawEntities` 2/3 (debug bone/hull rendering) before `R_StudioRenderFinal` initializes the model cache, whereas `DrawModel` lines 466–481 can still call `DrawDecal` afterwards. Other skip/reentrant/inconsistent-model paths remain possible. **No evidence that `drawEntities` was 2/3 in this actual session.**

Also relevant: one of the previously accepted external entry detours is exactly **`RVA 0x63080 = CStudioRender::DrawModel`**; this must be studied for how it forwards/recurses, not automatically blamed. The observer frame also sits on the same path.

What the new file establishes: **specific null cache level, exact rendering path, and the code's initialization contract.** What it does not establish without a process memory dump: why initialization was missing (skipped render phase, nested call, model-data mismatch, race, memory corruption, etc.) or whether the preceding heap migration caused that state.

## 5. Priority and acceptance

1. **P0 completed (instruction/function):** exact matching binary analyzed; null second-level model cache in `CCachedRenderData::SetupComputation` confirmed. **P0 remaining (cause):** determine why the cache model-vector backing array was absent in this DrawModel invocation; a memory dump or narrowly targeted read-only state snapshot would help.
2. **P1:** prioritize the `CCachedRenderData` `StartModel` → `SetBodyPart` → `SetModel` → `SetMesh` contract, exact `DrawModel` detour forwarding and `DrawMultiBoneDecals` cache-miss path; check `drawEntities` early exits or nested calls. `ProjectDecalsOntoMeshes(false)`/model indices remain secondary hypotheses.
3. **P1:** audit temporary heap bounds/ABI and copy-into-persistent-decal path under 174593-vertex synthetic inputs; ensure no data escapes the per-call cleanup scope.
4. **P2:** compare a no-Decal-hook control session and a no-observer control session only if appropriate and feasible; low-frequency crash absence has weak discriminatory value.
5. **Do not** patch the `+0x1415` instruction blindly, expand hooks, or merge Decal into main. The read instruction is understood, but cause of the unexpectedly missing second-level cache is not. Consider a narrow fail-closed render fallback only after examining preconditions.

**Confidence statement:** Very high confidence in exact faulting instruction, `CCachedRenderData::SetupComputation`, the multibone-decal render call chain, and the two large heap calls. Low confidence in WHY the model cache was missing or which plugin/model/engine path caused it. This is not a proof that Decal, LDGF, LDB or CheckAndFix caused the fault.
