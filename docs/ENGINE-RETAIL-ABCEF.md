# Retail A/B/C/E/F audit — 2026-12-06

Scope: exact three user-supplied PE32 files, static disassembly only. D and G paused. No runtime patch, build, or release. No proprietary DLL distributed. The research consulted a potentially unauthorized L4D2 engine source mirror; names inferred from source and machine-code structure, not PDBs. All offsets are RVAs, not file offsets.

## Identities and reproducibility
See tools/engine_retail_profiles.json for SHA256, PE timestamp, image size and thirty instruction windows (shader 13, studio 17). Client is identity-only. The equivalent local verifier passed all 30 windows on the uploaded originals. Run python tools/verify_engine_retail.py --shader shaderapidx9.dll --studio studiorender.dll --client client.dll. Unknown identities fail closed. This is disk verification, not a live relocated-image check, runtime eligibility or safe patch specification.

## A: index state
0xA230 legacy path: global raw-index-buffer RVA 0xCE438 nonzero enters binding; 0xA269 invokes COM slot 104; 0xA284 updates mesh index metadata; 0xA28C/0xA292/0xA298 update wrapper/raw/index globals. Same-buffer repeat enters branch even if metadata equal. Other representations 0x9AE0 and 0xB740. Never remove branch wholesale: metadata and stats are separate from actual binding; validate lifetime, external setters, reset, state blocks and legacy/new transitions. Extra gain over LDB R3 must be measured.

## B: stream binding
0x76B0 corresponds to legacy vertex stream setup; 0x76F7 active flex stream 2 and 0x776E fallback stream 2, before stream 0 identity tests; 0xB2AE instance flex fallback and 0xB398 instance color stream 1. Both explicitly load device slot 100. Track device/buffer/offset/stride, epoch, external mutations, stream frequency and resource lifetime. Source variant with zero buffer is not proof retail call uses that exact buffer; here fallback loads mesh VB.

## C: skinning constants
0x12A50 is the skinning path. 0x12ACF remapped 3 registers per bone; 0x12B5A contiguous 3*N registers; 0x12BB2 identity 3 registers. All call device slot 94 and preserve matrix-dirty/bookkeeping logic. Source and disassembly indicate forced writes, not duplicate computations. Do not remove force globally; first measure actual repeated bits and invalidations, especially overlapping ranges and external device changes.

## E: repeat preparation, preserve draws
0x10B40 corresponds to R_StudioRenderModel: body selection at 0x10BD4 -> 0x1FD0; opaque/translucent calls at 0x10C2B/0x10C86 -> 0x10AB0 (RenderFinal). 0x10CB0 corresponds to DrawShadows; 0x10DC5/0x10E56 call 0x10B40. Base entry candidate 0x63080 calls render at 0x631C5 and shadows at 0x631EF; static path calls at 0x633B1/0x633D3. Final preparation calls 0x8D60 and 0xE8B0, exact semantics to confirm. Candidate reuse immutable body selection within one draw; profile before touching eyelid, morph/scissor or material state. Separate actual light draws and preparation.

## F: dynamic Flex construction
Native marker ProcessFlexedMesh_SO and cache check 0x9502 identify 0x9480; marker R_StudioFlexMeshGroup identifies 0xDD70. Calls 0xF294 -> 0x9480, 0xF29C -> 0xDD70. Cache hit in former does not skip latter. 0xDE4C acquires flex mesh, 0xDE6C begins mesh, 0xDE87–0xDF79 traverses group indices and writes position/normal/wrinkle or zero values. Candidate CPU packed data reuse first, GPU range reuse only with proven allocator epoch. Source CMeshMgr::GetFlexMesh (meshdx8.cpp 5727) returns shared dynamic flex mesh with 24/28 byte layout by DX level; SetFlexMesh (2709) invokes ShaderUtil, sets offset, count, marks drawn, gets buffer, and disable clears. CVertexBuffer lock (2020–2080) may discard on wrap/flush; pointer identity is insufficient. Queued context GetFlexMesh (cmatqueuedrendercontext.cpp 1815) uses queued mesh; actual hardware lock/offset/copy occurs at 431–460. Need exact materialsystem.dll to establish queue ownership and generation invalidation. Never hold a naked old offset or skip required bind/cleanup. Model-specific CPU staging reuse also needs proof of effective flex weights, mesh-group mapping, cache tag and layout; no cross-model reuse.

## Next evidence
Obtain materialsystem.dll and engine.dll for queue and profiler checks. In parallel use existing VProf to measure ProcessFlexedMesh_SO/R_StudioFlexMeshGroup and rendering hierarchy on/off flashlight with identical scene, and collect LDB R3 counts. Retail markers are present but availability of console commands not yet verified. Compare with profiling disabled for FPS. A–C require targeted caller/payload attribution; E–F require repeat counts and dynamic-buffer generation evidence. Do not use these byte windows as patch instructions; no runtime validation yet.
