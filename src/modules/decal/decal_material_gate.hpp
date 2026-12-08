#pragma once
// Read-only, allocation-free candidate preflight for a packed L4D2 studio
// decal material. Input buffers MUST have been snapshotted or externally
// bounded before calling this function. No game ABI/hook installed here.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace caf_decal {
struct DecalByteSpan {
    const unsigned char* bytes = nullptr;
    std::size_t length = 0;
};
struct DecalNodeSpan {
    DecalByteSpan nodes;         // contiguous 64-byte linked-list slots
    std::uint16_t head = 0xffff;
    std::uint16_t count = 0;    // number of live list nodes
    std::uint16_t capacity = 0; // number of allocated slots
};
enum class DecalMaterialFailure : unsigned char {
    none, bad_buffer, bad_studio, bad_list, bad_tuple,
    bad_mesh_vertex, bad_bone, bad_number
};
struct DecalMaterialVerdict {
    DecalMaterialFailure reason;
    std::uint32_t examined;
    constexpr bool valid() const noexcept { return reason == DecalMaterialFailure::none; }
};
namespace material_detail {
constexpr std::size_t node_bytes = 64, vertex_bytes = 60;
constexpr std::size_t body_bytes = 16, model_bytes = 148, mesh_bytes = 116;
constexpr std::uint16_t invalid_index = 0xffff;
constexpr std::uint32_t max_studio_bones = 128;
constexpr std::uint32_t max_bodyparts = 1024;
constexpr std::uint32_t max_models_per_bodypart = 512;
constexpr std::uint32_t max_meshes_per_model = 4096;
inline bool range(DecalByteSpan span, std::size_t start, std::size_t n) noexcept {
    return span.bytes && start <= span.length && n <= span.length - start;
}
inline std::uint32_t u32(DecalByteSpan span, std::size_t start) noexcept {
    std::uint32_t x=0; std::memcpy(&x,span.bytes+start,4); return x;
}
inline std::int32_t i32(DecalByteSpan span, std::size_t start) noexcept {
    std::int32_t x=0; std::memcpy(&x,span.bytes+start,4); return x;
}
inline std::uint16_t u16(DecalByteSpan span, std::size_t start) noexcept {
    std::uint16_t x=0; std::memcpy(&x,span.bytes+start,2); return x;
}
inline float f32(DecalByteSpan span, std::size_t start) noexcept {
    float x=0; std::memcpy(&x,span.bytes+start,4); return x;
}
// MDL-relative pointers are signed offsets in official Source structures.
inline bool add_offset(DecalByteSpan span,std::size_t base,std::int32_t delta,
                       std::size_t elem_bytes,std::size_t idx,std::size_t& out) noexcept {
    const std::int64_t pos=static_cast<std::int64_t>(base)+delta+
        static_cast<std::int64_t>(elem_bytes)*static_cast<std::int64_t>(idx);
    if(pos<0 || static_cast<std::uint64_t>(pos)>span.length) return false;
    out=static_cast<std::size_t>(pos);
    return range(span,out,elem_bytes);
}
}

// Returns valid only if every packed decal vertex can be processed without
// out-of-range MDL tuples or bone indices. Does NOT validate hardware meshes,
// pose matrices, cached render dictionary, or concurrent engine mutations.
// 0xfffe is the largest allowed 16-bit linked list slot; 0xffff is sentinel.
inline DecalMaterialVerdict validate_decal_material(DecalByteSpan mdl,
                                                     DecalNodeSpan list,
                                                     DecalByteSpan pose = {}) noexcept {
    using namespace material_detail;
    const auto bad=[](DecalMaterialFailure why,std::uint32_t n) noexcept {
        return DecalMaterialVerdict{why,n};
    };
    if(!range(mdl,0,240) || !range(list.nodes,0,0))
        return bad(DecalMaterialFailure::bad_buffer,0);
    if(std::memcmp(mdl.bytes,"IDST",4)!=0 || u32(mdl,4)!=49 ||
       u32(mdl,76)!=mdl.length)
        return bad(DecalMaterialFailure::bad_studio,0);
    const std::uint32_t bone_count=u32(mdl,156);
    const std::uint32_t body_count=u32(mdl,232), body_array=u32(mdl,236);
    if(bone_count==0 || bone_count>max_studio_bones || body_count==0 ||
       body_count>max_bodyparts ||
       (pose.bytes && !range(pose,0,static_cast<std::size_t>(bone_count)*48)) ||
       !range(mdl,body_array,
                static_cast<std::size_t>(body_count)*body_bytes))
        return bad(DecalMaterialFailure::bad_studio,0);
    if(list.count==0 || list.capacity==0 || list.count>list.capacity ||
       list.capacity==invalid_index ||
       static_cast<std::size_t>(list.capacity)*node_bytes>list.nodes.length)
        return bad(DecalMaterialFailure::bad_list,0);
    std::uint16_t index=list.head, previous=invalid_index;
    for(std::uint32_t i=0;i<list.count;++i) {
        if(index==invalid_index || index>=list.capacity ||
           !range(list.nodes,static_cast<std::size_t>(index)*node_bytes,node_bytes))
            return bad(DecalMaterialFailure::bad_list,i);
        const std::size_t off=static_cast<std::size_t>(index)*node_bytes;
        if(u16(list.nodes,off+60)!=previous)
            return bad(DecalMaterialFailure::bad_list,i);
        const std::uint16_t vertex_idx=u16(list.nodes,off+48),
            body=u16(list.nodes,off+50),model=u16(list.nodes,off+52),
            mesh=u16(list.nodes,off+54);
        if(body>=body_count || model==invalid_index || mesh==invalid_index)
            return bad(DecalMaterialFailure::bad_tuple,i);
        const std::size_t body_off=body_array+static_cast<std::size_t>(body)*body_bytes;
        const std::uint32_t models=u32(mdl,body_off+4);
        std::size_t model_off=0,mesh_off=0;
        if(models==0 || models>max_models_per_bodypart || model>=models ||
           !add_offset(mdl,body_off,i32(mdl,body_off+12),model_bytes,model,model_off))
            return bad(DecalMaterialFailure::bad_tuple,i);
        const std::uint32_t meshes=u32(mdl,model_off+72);
        if(meshes==0 || meshes>max_meshes_per_model || mesh>=meshes ||
           !add_offset(mdl,model_off,i32(mdl,model_off+76),mesh_bytes,mesh,mesh_off))
            return bad(DecalMaterialFailure::bad_tuple,i);
        const auto vertices=u32(mdl,mesh_off+8);
        if(vertices==0 || vertex_idx>=vertices)
            return bad(DecalMaterialFailure::bad_mesh_vertex,i);
        const auto used=list.nodes.bytes[off+47];
        if(used==0 || used>3)
            return bad(DecalMaterialFailure::bad_bone,i);
        for(unsigned j=0;j<used;++j) {
            const auto bone=static_cast<std::int8_t>(list.nodes.bytes[off+44+j]);
            if(bone<0 || static_cast<unsigned>(bone)>=bone_count)
                return bad(DecalMaterialFailure::bad_bone,i);
            if(!std::isfinite(f32(list.nodes,off+32+j*4)))
                return bad(DecalMaterialFailure::bad_number,i);
            if(pose.bytes) {
                const auto transform=static_cast<std::size_t>(bone)*48;
                for(unsigned k=0;k<12;++k)
                    if(!std::isfinite(f32(pose,transform+k*4)))
                        return bad(DecalMaterialFailure::bad_number,i);
            }
        }
        for(unsigned j=0;j<6;++j) {
            if(!std::isfinite(f32(list.nodes,off+j*4)))
                return bad(DecalMaterialFailure::bad_number,i);
        }
        previous=index;
        index=u16(list.nodes,off+62);
    }
    if(index!=invalid_index) // cycle, too many actual nodes or stale count
        return bad(DecalMaterialFailure::bad_list,list.count);
    return bad(DecalMaterialFailure::none,list.count);
}
}
