# Decal heap migration v0.5.0 — scoped experimental fix

This isolated x86 plugin is an opt-in research test, not part of main, LDB or CheckAndFix. No fixed L4N version or internal L4N offsets.

## Integrity and compatibility
Exactly identify the StudioRender DLL with disk SHA256 a7efe8304d0e0bb5cfa87193d234670ea59ead1323d43a10da60b2fbd6f65d14, file/PE metadata and nine ASLR fixups. Verify the full AddDecal body and the first 32 bytes of 22 direct CALL destinations against the relocated known disk image. The clone builder additionally checks instruction sites and known ABI. Within the remaining text segment ONLY permit up to eight full five-byte E9 detours at original 55 8B EC function entries, with executable targets. No arbitrary differences, no blind scan for unknown StudioRender builds. This addresses the three unrelated entry detours seen in the user's v0.4.3 log (0x63080, 0x647a0, 0x64a60), without identifying their DLL owner.

Note: verification of direct callee prologues does not prove their deeper transitive or indirect calls are unchanged. This is a bounded offline compatibility experiment, not a formal safety guarantee.

## Runtime
Enabled=1 ActiveFix=0: read-only verification and private clone construction. Enabled=1 ActiveFix=1: first observe stable thread identities (100-ms interval, 400-ms window, 1.5-second budget), verify engine code and exact clone, then one safeguarded entry-patch attempt. Existing checks remain: suspend current threads, reject active AddDecal instruction pointers or changing thread sets, compare original full function again, atomic aligned entry exchange, instruction-cache flush, restore protection, resume threads. No retries. New hook count: one internal AddDecal entry. No additional L4N hooks.

The private clone routes large vertex arrays to per-call heap buffers; small arrays with known stack headroom can use the original stack probe; invalid sizes and allocation failures skip safely through the engine cleanup path. SEH finally frees memory. CI tests run synthetic x86 code but NOT L4D2 itself.

## Testing
Place artifact under game root, edit bin/neko/plugins/L4D2DecalResearch.ini: Enabled=1 and ActiveFix=1. Test ONLY offline with -insecure after a complete process restart. Verify decal_scope status=verified and decal_fix status=installed in L4D2DecalResearch.log. Without status=installed there is NO active repair. Test ordinary models before EKU high-poly models; note blood decal visuals, memory and crashes. If any problem occurs, fully exit, set ActiveFix=0, and send logs/dump. VAC safety is not established. This branch is not approved for formal release.
