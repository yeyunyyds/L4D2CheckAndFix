#include "decal_render_wrapper.hpp"
#include "decal_material_gate_native.hpp"
#include "decal_cache_route_native.hpp"
#include "studio_log.hpp"
#include <cstdio>
namespace caf_decal {
namespace {
PVOID volatile target=nullptr;
// Per-material, bounded summaries; never emit from per-vertex guard.
volatile LONG draws=0, invalid_materials=0, emitted_routes=0;
void report_once(const char* event,LONG draw_count,LONG rejected_count,
                 LONG paths,int reason=0,unsigned examined=0) noexcept {
    char line[240]{};
    sprintf_s(line,
        "decal_render event=%s draws=%ld rejected=%ld routes=0x%lX reason=%d examined=%u",
        event,draw_count,rejected_count,static_cast<unsigned long>(paths),
        reason,examined);
    caf_studio::logDiagnostic(line);
}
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
    const LONG call=InterlockedIncrement(&draws);
    const auto preflight=native_material_preflight(self,material,studiohdr);
    if(!preflight.valid()) {
        // Parent End() and MarkAsDrawn(); only three bounded failure lines.
        const LONG rejected=InterlockedIncrement(&invalid_materials);
        if(rejected<=3)
            report_once("material_rejected",call,rejected,
                render_route_seen_bits(),static_cast<int>(preflight.reason),
                preflight.examined);
        return false;
    }
    // Do not catch game exceptions in this wrapper. The clone contains one
    // guarded pre-cache branch and preserves native transform and builder.
    const bool result=next(self,builder,material,studiohdr);
    const LONG paths=render_route_seen_bits();
    const bool new_path=(paths & ~emitted_routes)!=0;
    if(call==1 || (call&1023)==0 || new_path) {
        if(new_path) InterlockedOr(&emitted_routes,paths);
        report_once(result?"rendered":"native_declined",
            call,InterlockedCompareExchange(&invalid_materials,0,0),paths);
    }
    return result;
}
#ifdef CAF_DECAL_RENDER_WRAPPER_TEST
void test_set_multi_bone_clone(DrawMultiBoneClone p) noexcept {
    InterlockedExchangePointer(&target,reinterpret_cast<PVOID>(p));
}
#endif
}
