#include "decal_cache_route_native.hpp"
#include "decal_cache_route.hpp"
#include <cstdint>
#include <cstring>
namespace caf_decal {
namespace {
inline std::uint32_t load32(const unsigned char* p) noexcept {
    std::uint32_t v=0;std::memcpy(&v,p,sizeof(v));return v;
}
inline std::int32_t load_i32(const unsigned char* p) noexcept {
    std::int32_t v=0;std::memcpy(&v,p,sizeof(v));return v;
}
inline std::uint16_t load16(const unsigned char* p) noexcept {
    std::uint16_t v=0;std::memcpy(&v,p,sizeof(v));return v;
}
inline const unsigned char* pointer32(const unsigned char* p) noexcept {
    return reinterpret_cast<const unsigned char*>(
        static_cast<std::uintptr_t>(load32(p)));
}
// The exact x86 CCachedRenderData layout is validated in the matching
// studiorender.dll. No allocations, patching, logging or memory writes here.
constexpr std::size_t cache_member=0x820;
constexpr std::size_t world_vertex_count=0xc3560;
constexpr std::size_t index_count=0x2c3590;
constexpr std::size_t body_vector=0x3835a0;
constexpr std::size_t body_count=0x3835ac;
constexpr std::size_t tag=0x3835b4;
constexpr std::size_t vec_bytes=20;
constexpr std::size_t mesh_record_bytes=8;
// One-time telemetry only. No log output, allocations or per-vertex atomic
// increments in the guard's hot path. A category bit is published once.
volatile LONG seen_path_bits=0;
inline int record_path(unsigned bit,int result) noexcept {
    const LONG flag=static_cast<LONG>(1u<<bit);
    if(!(seen_path_bits&flag)) InterlockedOr(&seen_path_bits,flag);
    return result;
}
}
long render_route_seen_bits() noexcept {
    return InterlockedCompareExchange(&seen_path_bits,0,0);
}
int __stdcall native_cache_route_guard(const void* renderer,const void* mesh,
                                        const void* packed_vertex) noexcept {
    static_assert(sizeof(void*)==4,"Exact x86 renderer ABI only");
    if(!renderer || !mesh || !packed_vertex) return record_path(1,0);
    // Never run without successful whole-material preflight from an entry
    // wrapper. Native dereferences are enclosed only to avoid propagating an
    // access violation from an already-damaged cache dictionary.
    __try {
        const auto* const cache=static_cast<const unsigned char*>(renderer)+cache_member;
        const auto* const m=static_cast<const unsigned char*>(mesh);
        const auto* const v=static_cast<const unsigned char*>(packed_vertex);
        const auto vertices=load_i32(m+8);
        const auto local_index=load16(v+0x30);
        const auto b=load16(v+0x32),mod=load16(v+0x34),mi=load16(v+0x36);
        const auto reserved=load_i32(cache+index_count);
        const auto worlds=load_i32(cache+world_vertex_count);
        const auto bodies=load_i32(cache+body_count);
        if(vertices<=0 || vertices>65535 || local_index>=vertices ||
           reserved<0 || worlds<0 || bodies<=0 || bodies>1024 || b>=bodies ||
           mod==0xffff || mi==0xffff) return record_path(1,0);

        const auto* const body_data=pointer32(cache+body_vector);
        if(!body_data) return record_path(2,0);
        const auto* const model_vec=body_data+static_cast<std::size_t>(b)*vec_bytes;
        const auto model_count=load_i32(model_vec+12);
        if(model_count<=0 || model_count>512 || mod>=model_count) return record_path(2,0);
        const auto* const model_data=pointer32(model_vec);
        if(!model_data) return record_path(2,0);
        const auto* const mesh_vec=model_data+static_cast<std::size_t>(mod)*vec_bytes;
        const auto mesh_count=load_i32(mesh_vec+12);
        if(mesh_count<=0 || mesh_count>4096 || mi>=mesh_count) return record_path(2,0);
        const auto* const mesh_data=pointer32(mesh_vec);
        if(!mesh_data) return record_path(2,0);
        const auto* const dict=mesh_data+static_cast<std::size_t>(mi)*mesh_record_bytes;
        const auto current=load16(cache+tag);
        const auto dict_tag=load16(dict+4);

        DecalCacheFacts f{};
        // The entry wrapper must have established full geometry, bone and
        // pose validity. These two flags are not standalone validations.
        f.valid_geometry=true;
        f.valid_transform=true;
        f.dictionary_slot_exists=true;
        f.mesh_tag_current=dict_tag==current;
        f.vertex_index=local_index;
        f.mesh_vertices=static_cast<std::uint32_t>(vertices);
        f.aggregate_reserved=static_cast<std::uint32_t>(reserved);
        f.world_vertices_used=static_cast<std::uint32_t>(worlds);
        f.cached_first_index=load16(dict);
        f.cached_extent=load16(dict+2);
        const auto d=choose_decal_vertex_route(f);
        if(d.route==DecalVertexRoute::cached) return record_path(0,1);
        if(d.reason==DecalRouteReason::index_capacity ||
           d.reason==DecalRouteReason::world_vertex_capacity)
            return record_path(3,0);
        if(d.reason==DecalRouteReason::dictionary_missing)
            return record_path(2,0);
        return record_path(1,0);
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        return record_path(4,0);
    }
}
}
