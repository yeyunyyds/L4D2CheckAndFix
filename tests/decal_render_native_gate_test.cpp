#include "decal_material_gate_native.hpp"
#include "decal_cache_route_native.hpp"
#include "decal_render_wrapper.hpp"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>
using namespace caf_decal;
namespace caf_studio { void logDiagnostic(const char*,bool) noexcept {} }
static_assert(sizeof(void*)==4,"Native ABI test requires x86");
// A fake x86 __thiscall target: self in ECX, three stack args, ret 12.
__declspec(naked) bool __cdecl synthetic_draw_true() {
    __asm { mov al, 1 }
    __asm { ret 12 }
}
static void put32(unsigned char* b,unsigned n,std::uint32_t v) {
    std::memcpy(b+n,&v,4);
}
static void put16(unsigned char* b,unsigned n,std::uint16_t v) {
    std::memcpy(b+n,&v,2);
}
static void ptr(unsigned char* b,unsigned n,const void* p) {
    const auto x=static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(p));
    put32(b,n,x);
}
int main() {
    std::vector<unsigned char> studio(800),node(64),mesh(116),
        material(64),pose(64*48),renderer(0x820+0x3835d0),
        body_vector(20),model_vector(20),mesh_record(8);
    std::memcpy(studio.data(),"IDST",4);
    put32(studio.data(),4,49);put32(studio.data(),76,studio.size());
    put32(studio.data(),156,64);put32(studio.data(),232,1);
    put32(studio.data(),236,240);
    put32(studio.data(),244,1);put32(studio.data(),252,16);
    put32(studio.data()+256,72,1);put32(studio.data()+256,76,148);
    put32(studio.data()+404,8,19495);
    put16(node.data(),48,19494);
    node[44]=3;node[47]=1; // bone 3, 1 influence
    put16(node.data(),60,0xffff);put16(node.data(),62,0xffff);
    put32(mesh.data(),8,19495);
    ptr(material.data(),0x18,node.data());
    put32(material.data(),0x1c,1);put16(material.data(),0x24,0);
    put16(material.data(),0x2a,1);put16(material.data(),0x2e,0);
    ptr(renderer.data(),0xa0,pose.data());
    auto* const cache=renderer.data()+0x820;
    ptr(cache,0x3835a0,body_vector.data());
    put32(cache,0x3835ac,1);
    put16(cache,0x3835b4,1);
    ptr(body_vector.data(),0,model_vector.data());put32(body_vector.data(),12,1);
    ptr(model_vector.data(),0,mesh_record.data());put32(model_vector.data(),12,1);
    put16(mesh_record.data(),4,0); // first-time mesh in current render
    const auto check=[&]() {
        return native_material_preflight(renderer.data(),material.data(),studio.data());
    };
    const auto guard=[&]() {
        return native_cache_route_guard(renderer.data(),mesh.data(),node.data());
    };
    assert(check().valid() && check().examined==1);
    assert(guard()==1);
    // 53,894 reserved + 18,418 vertices cannot fit within the 65,536 slots.
    put32(cache,0x2c3590,53894);
    put32(mesh.data(),8,18418);put32(studio.data()+404,8,18418);
    put16(node.data(),48,18417);
    assert(check().valid() && guard()==0);
    // A valid already-reserved cache is still admitted if its full extent fits.
    put16(mesh_record.data(),4,1);put16(mesh_record.data(),0,20000);
    put16(mesh_record.data(),2,18418);
    assert(check().valid() && guard()==1);
    // Corrupt model vector backing must fail closed before SetBodyModelMesh.
    ptr(body_vector.data(),0,nullptr);
    assert(guard()==0);
    ptr(body_vector.data(),0,model_vector.data());
    put32(cache,0x3835ac,0);assert(guard()==0);
    put32(cache,0x3835ac,1);
    // An invalid studio tuple is rejected by material preflight, not by a
    // mid-builder abort; a null pose is also rejected before execution.
    put16(node.data(),50,1);
    assert(!check().valid());
    put16(node.data(),50,0);
    ptr(renderer.data(),0xa0,nullptr);
    assert(!check().valid());
    ptr(renderer.data(),0xa0,pose.data());
    assert(check().valid());
#ifdef CAF_DECAL_RENDER_WRAPPER_TEST
    test_set_multi_bone_clone(reinterpret_cast<DrawMultiBoneClone>(
        &synthetic_draw_true));
    assert(wrapped_multi_bone_decal(renderer.data(),nullptr,mesh.data(),
                                   material.data(),studio.data()));
    put16(node.data(),50,1); // invalid body -> false before clone execution
    assert(!wrapped_multi_bone_decal(renderer.data(),nullptr,mesh.data(),
                                    material.data(),studio.data()));
    put16(node.data(),50,0);
    test_set_multi_bone_clone(nullptr);
    assert(!wrapped_multi_bone_decal(renderer.data(),nullptr,mesh.data(),
                                    material.data(),studio.data()));
#endif
    // A bad address returns direct-path/invalid rather than propagating AV.
    assert(native_cache_route_guard(renderer.data(),mesh.data(),
        reinterpret_cast<const void*>(1))==0);
    assert(!native_material_preflight(renderer.data(),material.data(),
        reinterpret_cast<const void*>(1)).valid());
    // One-time categories must capture native, invalid input, missing
    // dictionary, index capacity and access-violation fallback.
    assert((render_route_seen_bits() & 0x1f)==0x1f);
    std::puts("Native Decal material+cache preflight: exact x86 offset and overflow cases passed");
}
