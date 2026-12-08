#include "decal_render_wrapper.hpp"
#include "decal_material_gate_native.hpp"
namespace caf_decal {
namespace {
PVOID volatile target=nullptr;
}
bool publish_multi_bone_clone(DrawMultiBoneClone clone) noexcept {
    if(!clone) return false;
    return InterlockedCompareExchangePointer(
        &target,reinterpret_cast<PVOID>(clone),nullptr)==nullptr;
}
void discard_uncommitted_multi_bone_clone(DrawMultiBoneClone clone) noexcept {
    if(clone) InterlockedCompareExchangePointer(
        &target,nullptr,reinterpret_cast<PVOID>(clone));
}
bool __fastcall wrapped_multi_bone_decal(void* self,void*,void* builder,
                                         void* material,void* studiohdr) {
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
