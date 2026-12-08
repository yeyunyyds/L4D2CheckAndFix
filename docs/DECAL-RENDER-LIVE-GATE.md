# Decal rendering guard — ABI verification and install gate

Date: 2026-12-08 UTC. Research branch only; no live hook installed in this revision.

## Verified retail DLL instructions

Two previously uploaded 634,672-byte `studiorender.dll` variants share the
exact 600-byte `DrawMultiBoneDecals` body at RVA `0x4FA0..0x51F7`.
Disassembling the crash DLL with an independent x86 decoder verified:

- RVA `0x4FA0`: `push ebp; mov ebp,esp; sub esp,0x10`.
- RVA `0x4FAD`: `mov [ebp-4],ecx` stores the `CStudioRender*`.
- RVA `0x4FE3`: `mov [ebp+8],ebx` retains current `DecalVertex_t*`.
- RVA `0x502B`: `mov [ebp-8],ecx` stores the `mstudiomesh_t*`
  or null for sentinel vertices.
- RVA `0x5037..0x503E`: two 4-byte `movzx` instructions, corresponding
  to the proposed first safe per-vertex detour. The preceding back edge
  at `0x502E` targets `0x5037` in every iteration.
- RVA `0x504D`: `SetBodyModelMesh` entry, not reached on direct path.
- RVA `0x50B5`: `SetupComputation` call in native miss path; must be
  **relocated** into any cloned function (previous draft initially omitted
  this, now fixed).
- RVA `0x50C0`: `CreateWorldVertex` call, bypassed on direct path.
- RVA `0x50C5`: join point for original transforms.
- RVA `0x50D7`/`0x50F8`: original `R_StudioTransform` and
  `R_StudioRotate` calls.
- RVA `0x51F5`: `ret 0x0C`; the private clone accepts three explicit
  x86 stack arguments, with renderer in ECX.
- RVA `0x13F3`: `CCachedRenderData` body index at offset `0x3835B8`.
  RVA `0x142A`: aggregate index count `0x2C3590`. RVA `0x1495`
  returns via `ret 8` (the helper is `__thiscall`).
- RVA `0x1173`: world cache pointer `0x3835CC`; RVA `0x1190`:
  world vertex count `0xC3560`.
- RVA `0x50C8`: `m_PoseToWorld` at renderer-relative `0xA0`.
  RVA `0x5044`: cache object at renderer-relative `0x820`.

The offline candidate `tools/decal_uncached_clone.py` retains the source
transform and MeshBuilder writer. It supplies aligned local scratch for the
non-cache path, **not** a replacement model shader. The helper's function
fingerprint, relocations, branch targets, and x86 stack storage are separately
tested. It is not an installation binary or proof of correct handling for all
models.

## Materials and failure behavior

`CStudioRender::DrawDecalMaterial` calls `meshBuilder.Begin`, then calls
`DrawMultiBoneDecals`, **then always executes `BuildDecalIndices` and
`meshBuilder.End`**. A false result skips the actual draw via
`pMesh->MarkAsDrawn()`. Therefore the wrapper may return false only **before
any vertex has been emitted**. The native material validator intentionally
visits every packed linked-list vertex before entering the clone. It will
reject invalid vertices, tuple bounds, bone counts, invalid pose matrices and
malformed links; a rejection suppresses that decal material, not the model.

The cached/direct vertex guard is O(1), called before
`SetBodyModelMesh` for each valid vertex. A missing dictionary or a
non-representable 16-bit mesh-cache reservation selects the original engine
transforms with aligned scratch. The native guard does not itself validate
the entire material; its input validity is a **strict precondition of the
entry wrapper**.

## Required gates before any game installation

1. **Native test gate:** run existing CI with MSVC x86 (`/W4`) on pure
   policies, packed material validator, native guard adapter and wrapper.
   Confirm any compile or test failures before proceeding; no green status
   is assumed from commits tagged `[skip ci]`.
2. **ABI gate:** independent x86 disassembly of compiled wrapper and guard,
   confirming `__fastcall` entry, `__stdcall` callback, `__thiscall`
   clone, callee-cleanup stack sizes, and preserved nonvolatile registers.
3. **Identity gate:** verify full on-disk SHA256, mapped PE32 identity,
   complete ASLR-adjusted **live** function body, all direct-call sites,
   and the unmodified entry. A pre-existing detour or uncertain module
   identity must reject install.
4. **Transaction gate:** pinned modules and cloned RX memory, published
   original-function pointer, correctly quiesced thread range and
   failure-safe revert/retain. Installing an AddDecal hook first and a new
   render hook second is not an atomic joint transaction; define failure
   behavior explicitly.
5. **Targeted gameplay gate:** run on user-approved experimental build,
   with ordinary models and EKU, and confirm a model remains visible when
   decals are skipped, with no new native crashes or performance regression.

**Current state:** no installer, entry patch, DLL build inclusion, or main
merge for this branch of render protection. Runtime v0.5.1 retains its
existing AddDecal heap migration. This report does not equate potential
cache-capacity overflow with observed root cause of the null pointer.

## Native clone build gate (2026-12-08)

The offline Python instruction model has now been ported into
[`src/decal_render_clone.hpp`](../src/decal_render_clone.hpp).
It constructs the 647-byte x86 private clone, validating the original
prologue, 8-byte pre-cache window, five exact original CALL destinations,
one relocated absolute address, and original return opcode. It emits the
47-byte dispatch stub with aligned scratch and relocates all five native
CALL sites. A rejected input leaves its output buffer untouched.

[`tests/decal_render_clone_native.cpp`](../tests/decal_render_clone_native.cpp)
performs two independent tests: static relocation to synthetic module,
clone, and guard addresses; and execution of the clone in a private RX page,
using an x86 synthetic function that implements only the setup and returns.
The latter calls a real `__stdcall` mock guard, verifies its three argument
positions and performs native `__thiscall` forwarding with balanced
`ret 12`. Both cached and direct branches execute; the direct branch
returns success only if the temporary pointer is 16-byte aligned. No game
DLL is loaded and no live engine memory is modified.

This remains a *code-generation component*, not a live installer. The
new test is integrated into the **existing** Windows native job, with no
new matrix or parallel build.

## New independently switchable runtime candidate (v0.6.0, Windows CI required)

The branch now contains a **default-off** candidate under the standalone
`L4D2DecalResearch` L4N plugin:

- `Enabled=0` (default): all research startup work disabled.
- `Enabled=1, RenderAudit=1, RenderFix=0, ActiveFix=0`: perform the old
  exact-build preflight plus a **read-only** full render-function and five
  32-byte direct-callee comparisons. Log
  `decal_render_scope status=verified|rejected`; do not install any Hook.
- `Enabled=1, RenderFix=1`: **experimental** exact-build render fix attempt.
  This implies the strict render-scope check irrespective of `RenderAudit`.
  It initializes a private RX copy, publishes its pointer first, then uses
  the existing startup-only thread quiescence/8-byte CAS installer mechanism
  for entry RVA `0x4FA0`. If preflight, clone construction, RX conversion,
  quiescence or entry comparison fails, no render entry patch is installed;
  a clone pointer remains pinned if an uncertain post-commit rollback could
  have exposed it to another thread. Log `decal_render status=...`.
- `ActiveFix=1` independently enables the v0.5.1 AddDecal heap migration
  at `0x83E0`; `RenderFix` does *not* implicitly enable that fix.

These two entry installations are **independent**, not an atomic two-entry
transaction. If one succeeds and the other fails, the successful one remains
active until process exit. The entire plugin and `studiorender.dll` are
pinned when an active patch may be installed; the tested rollback rules keep
private clones alive on a possibly exposed wrapper path. Unknown module SHA,
live-code differences, active third-party entry patches or thread-quiescence
failure fail closed. The old v0.5.1 runtime remains unchanged when
`RenderFix=0`.

The [native render entry test](../tests/decal_render_entry_native.cpp)
uses an isolated test-only x86 page and validates full-function comparison,
8-byte atomic entry replacement, pointer publication, page protection and
thread resume. This is synthetic. **Actual game play, patch interoperation,
VAC behavior and reliability of this candidate have NOT been established.**
No changes to CheckAndFix `main`, LDB, Visual or LDGF.

**Release gate:** run updated MSVC x86 CI, inspect native integration test
results and the built standalone DLL first. Only if all pass is the artifact
eligible for a strictly local `-insecure` opt-in test. Do not describe this
as a released or complete repair without gameplay evidence.

## End-to-end isolated entry regression

The synthetic [render entry test](../tests/decal_render_entry_native.cpp)
now goes beyond byte comparison: after installing the entry detour into an
isolated RX memory page, it calls the patched entry through the actual
x86 `__thiscall` interface. The detour calls the actual
`__fastcall` material-preflight wrapper and then a tiny stub clone.
A valid MDL49/packed DecalVertex linked list must reach the clone exactly once;
an out-of-range bodypart ID must return `false` without calling the clone.
The test also checks strict whole-function mismatch rejection, 8-byte entry
replacement, thread resume, page protection and repeat-install refusal.

This tests the entire **synthetic Hook → wrapper → validator → clone**
call chain, but does not exercise actual graphics, mesh buffers, hardware
model data, injected third-party hooks, or L4D2 itself. The resulting DLL is
only a default-off `research/decal-stack-heap` experimental candidate.
