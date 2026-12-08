#pragma once
#include "decal_material_gate.hpp"
namespace caf_decal {
// Exact x86 studiorender.dll ABI candidate; strictly read-only.
// Only the matching revision and verified .text layout are supported.
// This module does NOT install a game hook.
DecalMaterialVerdict native_material_preflight(const void* renderer,
                                                const void* material,
                                                const void* studiohdr) noexcept;
}
