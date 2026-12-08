# Decal v0.6.1 in CAF framework v2

The integrated `Decal` module contains the separately tested AddDecal heap migration (RVA 0x83e0) and DrawMultiBoneDecals RenderFix (RVA 0x4fa0). It preserves exact SHA256 and live-code gating, preflight, and bounded telemetry, while routing configuration, hook ownership, and build packaging through CAF.

```ini
[Decal]
Enabled=0
ActiveFix=0
RenderFix=0
RenderAudit=0
```

Default remains disabled. For local offline/-insecure testing, set Enabled=1 and explicitly select ActiveFix and/or RenderFix as appropriate, remove any separately installed `L4D2DecalResearch.dll`, fully restart, and confirm the selected subfeature's `decal_fix status=installed` and/or `decal_render status=installed`, as well as `module=Decal status=active` in `L4D2CheckAndFix.log`. If a later hook is rejected, a previously installed hook can remain active until process exit.

Known supported `studiorender.dll` SHA256:
`a7efe8304d0e0bb5cfa87193d234670ea59ead1323d43a10da60b2fbd6f65d14`.

A separate v0.6.1 research build showed real 174,593-vertex heap allocations, cache route bitmask 0x9, and elimination of a reproducible RenderFix-off impact crash at `studiorender.dll+0x1415`. These are **research build results**. The subsequent integrated v0.6.1 log also records successful large-model heap allocation and render-path activity; it is preliminary runtime evidence, not a full regression pass.

The route value is a cumulative bitmask (0x8 means capacity fallback was selected). The original invalid-cache pointer cause and possible overly strict `bad_tuple` material rejection remain open. Neither synthetic CI nor limited game testing establishes VAC safety.
`RenderAudit` controls the optional startup render-scope audit; RenderFix still requires its own scope validation when enabled. It is not a global runtime logging switch. In v1.0.0 every feature and optional audit defaults to off. RenderFix still performs its required validation when explicitly enabled.
