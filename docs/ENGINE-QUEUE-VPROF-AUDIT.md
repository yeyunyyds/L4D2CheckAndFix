# MaterialSystem queue and engine VProf retail audit (ABCEF)

Exact user-supplied PE32 binaries; source comparison only. No game code executed or modified. The source mirror is used as a mechanism reference, not exact retail source. No PDB. RVAs relative to module base, not disk offsets. Adds 14 byte windows to existing 30; five module identities.

## F: queued vs immediate Flex
MaterialSystem RTTI locates CMatQueuedRenderContext vtable RVA 0x9BF9C, CMatRenderContext 0x9EB6C. Slot 128 (+0x200) is called by StudioRender 0xDE56 and resolves respectively to 0x251F0 and 0x2E720. Queued entry 0x251F0 calls 0x24E50 on object at context+0x220, then returns that shared object; 0x24E50 clears numerous transient fields. Immediate 0x2E720 jumps through shader interface slot +0x2B8. This does not mean the returned mesh pointer owns a stable vertex allocation.
 
The queued hardware reconstruction candidate at 0x235F0 distinguishes flex flag at object+0x3D, calls hardware GetFlexMesh at 0x23668, and if counts nonzero calls mesh slot +0x48 at 0x236A1. Offset is calculated from lock descriptor at 0x236A3–0x236B8 and stored on the queued object. Vertex payload size is multiplied at 0x236C9–0x236CC; copy helper 0x23550 called at 0x2381D; mesh slot +0x54 called at 0x2391E. This matches CMatQueuedMesh reconstruction and copy in source. Preserve queue ordering and lock/unlock. The actual allocation offset is generated at playback, not when StudioRender creates the logical mesh. No reuse of queued mesh identity or old offset; no skip of SetFlexMesh or DisableFlexMesh. Immediate path also has ring/DISCARD lifetime. GPU range reuse remains blocked until full allocator generation and consumers are proven. Prefer CPU packed-data candidate only if repeat cost and exact input equivalence are measured; if copying packed CPU data does not beat current packing, close F rather than adding overhead. E: bodypart selection and eyelid/morph prep may repeat but source already reuses pose and SW flex tags; never remove the lighting pass.

## E/F: original VProf, no CAF hook needed
Engine exact retail command strings and registration constructors:
- vprof_on 0x345B70
- vprof_off 0x345BD0
- vprof_reset 0x345C00
- vprof_generate_report_hierarchy_per_frame_and_count_only 0x345CF0

The last command's callback 0x209610 sets a shared deferred function pointer to 0x208E70. The report implementation calls ConsoleLogger candidate 0x208930; format string at RVA 0x39A820 is vprof/vprof%d.txt. One deferred callback can be overwritten if multiple commands are issued in the same frame. Commands are registered in retail; actual availability of named renderer profile nodes and output still requires field confirmation. Follow docs/ENGINE-OPTIMIZATION-RESEARCH.md and the test procedure below. No change in cvar defaults; no need to use wait.

## Field experiment R0
Use fixed camera in heavy model scene, local session, same R3 options and rendering/queue settings, no CAF model diagnostics. If possible run ordinary scene as a control. For each condition, flashlight OFF then ON, close console and issue via separate bound keys (example in tools/caf_vprof_sample.cfg) at distinct times:
1. F9 enables VProf; F10 resets after a frame; record ~20–30 seconds.
2. F11 requests report; after a frame F12 stops VProf.
3. Repeat 3 matched pairs; retain generated vprofN.txt files in chronological order and identify ON/OFF, map and settings. If con_debuglog already enabled, capture its log; no assertion of path without actual output. If bindings occupied, edit cfg or enter each command separately.
4. Inspect calls and ms/frame of R_StudioFlexMeshGroup, ProcessFlexedMesh_SO, R_StudioRenderFinal, DrawShadows, and other available nodes. Never sum nested inclusive costs; do not assume unknown nodes are zero. Collect FPS with VProf off separately; use LDB R3 attribution to compare A–C. No expected gain claim from static proof.

A/B/C retain prior callsite mapping. No patch yet: engine cached state cannot generally prove current D3D state with other modules and external setters; no second general D3D state cache. Next experimental changes gated by measured overhead and exact live identity; D/G remain paused.
