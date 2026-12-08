#include "decal_material_gate_native.hpp"
#include <windows.h>
#include <cstdint>
#include <cstring>
namespace caf_decal {
namespace {
constexpr std::uint32_t max_mdl_bytes = 64 * 1024 * 1024;
constexpr std::uint32_t max_live_nodes = 8192; // bound render-thread O(vertices)
inline std::uint32_t read_u32(const unsigned char* p) noexcept {
    std::uint32_t n=0;std::memcpy(&n,p,4);return n;
}
inline std::uint16_t read_u16(const unsigned char* p) noexcept {
    std::uint16_t n=0;std::memcpy(&n,p,2);return n;
}
inline const unsigned char* read_ptr32(const unsigned char* p) noexcept {
    std::uint32_t n=read_u32(p);
    return reinterpret_cast<const unsigned char*>(static_cast<std::uintptr_t>(n));
}
}
DecalMaterialVerdict native_material_preflight(const void* renderer,
                                                const void* material,
                                                const void* studiohdr) noexcept {
    if(!renderer || !material || !studiohdr)
        return {DecalMaterialFailure::bad_buffer,0};
    static_assert(sizeof(void*)==4,"Only verified x86 studiorender ABI supported");
    // AVs caused by damaged native pointers are contained to a read-only
    // preflight; no engine writes are attempted before the decision. This
    // is NOT a guarantee against races or state mutation afterwards.
    __try {
        const auto* const r=static_cast<const unsigned char*>(renderer);
        const auto* const m=static_cast<const unsigned char*>(material);
        const auto* const h=static_cast<const unsigned char*>(studiohdr);
        const auto mdl_len=read_u32(h+76); // studiohdr_t.length
        const auto bone_count=read_u32(h+156);
        if(mdl_len<240 || mdl_len>max_mdl_bytes || bone_count<1 || bone_count>128)
            return {DecalMaterialFailure::bad_studio,0};
        const auto alloc=read_u32(m+0x1c); // m_Vertices.m_Memory.NumAllocated
        const auto head=read_u16(m+0x24); // m_Vertices.m_Head
        const auto count=read_u16(m+0x2a); // m_Vertices.m_ElementCount
        const auto last=read_u16(m+0x2e); // m_Vertices.m_LastAlloc
        const auto* const data=read_ptr32(m+0x18); // contiguous node storage
        if(!data || alloc==0 || alloc>max_live_nodes || count==0 ||
           count>alloc || head==0xffff || head>last || last>=alloc)
            return {DecalMaterialFailure::bad_list,0};
        const auto* const pose=read_ptr32(r+0xa0); // m_PoseToWorld
        if(!pose)
            return {DecalMaterialFailure::bad_bone,0};
        return validate_decal_material({h,mdl_len},
            {{data,static_cast<std::size_t>(alloc)*64},head,count,
              static_cast<std::uint16_t>(alloc)},
            {pose,static_cast<std::size_t>(bone_count)*48});
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        return {DecalMaterialFailure::bad_buffer,0};
    }
}
}
