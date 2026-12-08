#pragma once
#include <windows.h>
namespace caf_decal {
// Experimental x86-only read-only cache precondition callback.
// Must be called ONLY after an entire material passes native_material_preflight.
// Return 1 when original SetBodyModelMesh + cache path is safe, 0 for uncached
// original engine transform. Never installs a hook or modifies engine memory.
int __stdcall native_cache_route_guard(const void* renderer,
                                       const void* mesh,
                                       const void* packed_vertex) noexcept;
// Bitmask of first-observed runtime route categories. One atomic update per
// category maximum; does not log from the per-vertex hot path.
// bit 0 native, bit 1 invalid tuple/cursor, bit 2 missing dictionary,
// bit 3 index/world capacity, bit 4 caught invalid pointer.
long render_route_seen_bits() noexcept;
}
