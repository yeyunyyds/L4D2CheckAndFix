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
}
