#include "decal_render_wrapper.hpp"
#include "decal_material_gate_native.hpp"
namespace caf_decal {
namespace {
PVOID volatile target=nullptr;
}
bool __fastcall wrapped_multi_bone_decal(void* self,void*,void* builder,
                                         void* material,void* studiohdr) noexcept {
    const auto next=reinterpret_cast<DrawMultiBoneClone>(
        InterlockedCompareExchangePointer(&target,nullptr,nullptr));
    if(!next) return false; // never occurs after correctly published entry
    const auto preflight=native_material_preflight(self,material,studiohdr);
    if(!preflight.valid()) return false; // parent End(), then MarkAsDrawn()
    // Do not catch game exceptions in this wrapper. The clone contains one
    // guarded pre-cache branch and preserves native transform and builder.
    return next(self,builder,material,studiohdr);
}
#ifdef CAF_DECAL_RENDER_WRAPPER_TEST
void test_set_multi_bone_clone(DrawMultiBoneClone p) noexcept {
    InterlockedExchangePointer(&target,reinterpret_cast<PVOID>(p));
}
#endif
}
