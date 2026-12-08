# Decal v0.6.1 in CAF framework v2

The integrated `Decal` module contains the separately tested AddDecal heap migration (RVA 0x83e0) and DrawMultiBoneDecals RenderFix (RVA 0x4fa0). It preserves exact SHA256 and live-code gating, preflight, and bounded telemetry, while routing configuration, hook ownership, and build packaging through CAF.

```ini
[Decal]
Enabled=0
ActiveFix=1
RenderFix=1
RenderAudit=1
```

Default remains disabled. For local offline/-insecure testing, set Enabled=1, remove any separately installed `L4D2DecalResearch.dll`, fully restart, and confirm both `decal_fix status=installed` and `decal_render status=installed`, as well as `module=Decal status=active` in `L4D2CheckAndFix.log`. If a later hook is rejected, a previously installed hook can remain active until process exit.

Known supported `studiorender.dll` SHA256:
`a7efe8304d0e0bb5cfa87193d234670ea59ead1323d43a10da60b2fbd6f65d14`.

A separate v0.6.1 research build showed real 174,593-vertex heap allocations, cache route bitmask 0x9, and elimination of a reproducible RenderFix-off impact crash at `studiorender.dll+0x1415`. These are **research build results**. The subsequent integrated v0.6.1 log also records successful large-model heap allocation and render-path activity; it is preliminary runtime evidence, not a full regression pass.

The route value is a cumulative bitmask (0x8 means capacity fallback was selected). The original invalid-cache pointer cause and possible overly strict `bad_tuple` material rejection remain open. Neither synthetic CI nor limited game testing establishes VAC safety.
`RenderAudit` controls the optional startup render-scope audit; RenderFix still requires its own scope validation when enabled. It is not a global runtime logging switch. Retain the packaged settings pending regression tests.
