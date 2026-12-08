#pragma once
// Read-only/offline x86 code generator for the exact DrawMultiBoneDecals
// function. Only call after full on-disk SHA and full relocated live-body
// comparison. No entry hook or process writes happen here.
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
namespace caf_decal {
constexpr std::uint32_t render_begin_rva=0x4fa0,render_end_rva=0x51f8,
    render_site_rva=0x5037,render_cache_rva=0x503f,
    render_direct_rva=0x50c5,render_abs_rva=0x5105,
    render_abs_target=0x7e294;
constexpr std::size_t render_original_size=render_end_rva-render_begin_rva;
constexpr std::size_t render_stub_size=47;
using RenderOriginal=std::array<std::uint8_t,render_original_size>;
using RenderCode=std::array<std::uint8_t,render_original_size+render_stub_size>;
struct RenderCall {std::uint32_t site,target;};
constexpr RenderCall render_calls[]={
    {0x504d,0x40b0},{0x50b5,0x13f0},{0x50c0,0x1170},
    {0x50d7,0x2520},{0x50f8,0x25f0}
};
inline std::uint32_t render_read32(const std::uint8_t* p) noexcept {
    std::uint32_t n;std::memcpy(&n,p,4);return n;
}
inline void render_write32(std::uint8_t* p,std::uint32_t n) noexcept {
    std::memcpy(p,&n,4);
}
inline std::uint32_t render_rel_target(const std::uint8_t* p,std::uint32_t ip) noexcept {
    return ip+5u+render_read32(p+1);
}
inline void render_put_rel(std::uint8_t* p,std::uint8_t op,std::uint32_t ip,
                           std::uint32_t target) noexcept {
    p[0]=op;render_write32(p+1,target-ip-5u);
}
inline bool build_render_clone(const RenderOriginal& original,std::uint32_t module,
                                std::uint32_t clone,std::uint32_t guard,
                                RenderCode& out) noexcept {
    if(!module || !clone || !guard ||
       module>UINT32_MAX-render_abs_target ||
       module>UINT32_MAX-render_end_rva ||
       clone>UINT32_MAX-out.size()) return false;
    constexpr std::uint8_t prefix[]={0x55,0x8b,0xec,0x83,0xec,0x10};
    constexpr std::uint8_t site[]={0x0f,0xb7,0x4b,0x36,0x0f,0xb7,0x43,0x34};
    const auto so=render_site_rva-render_begin_rva;
    if(std::memcmp(original.data(),prefix,sizeof(prefix)) ||
       std::memcmp(original.data()+so,site,sizeof(site)) ||
       original[0x51f5-render_begin_rva]!=0xc2 ||
       original[0x51f6-render_begin_rva]!=0x0c ||
       original[0x51f7-render_begin_rva]!=0x00 ||
       render_read32(original.data()+render_abs_rva-render_begin_rva)!=
           module+render_abs_target) return false;
    for(const auto& c:render_calls) {
        const auto* at=original.data()+c.site-render_begin_rva;
        if(*at!=0xe8 || render_rel_target(at,module+c.site)!=module+c.target)
            return false;
    }
    RenderCode code{};
    std::memcpy(code.data(),original.data(),original.size());
    code[5]=0x40; // 16-byte-aligned 32-byte scratch in enlarged 0x40 frame
    render_write32(code.data()+render_abs_rva-render_begin_rva,
                   module+render_abs_target);
    for(const auto& c:render_calls) {
        const auto at=c.site-render_begin_rva;
        render_put_rel(code.data()+at,0xe8,clone+at,module+c.target);
    }
    std::size_t offset=render_original_size;
    auto emit=[&](std::initializer_list<std::uint8_t> bytes) noexcept {
        for(auto b:bytes)code[offset++]=b;
    };
    auto rel=[&](std::uint8_t op,std::uint32_t dst) noexcept {
        render_put_rel(code.data()+offset,op,clone+static_cast<std::uint32_t>(offset),dst);
        offset+=5;
    };
    // Entry: EBX is DecalVertex_t*, [ebp-8] is mstudiomesh_t*,
    // [ebp-4] is renderer; guard is __stdcall and cleans three arguments.
    emit({0x53,0xff,0x75,0xf8,0xff,0x75,0xfc});
    rel(0xe8,guard);
    emit({0x85,0xc0,0x74,0x11}); // cached=1, direct=0; direct at +33
    // Restore the three tuple registers before ORIGINAL SetBodyModelMesh.
    emit({0x0f,0xb7,0x53,0x32,0x0f,0xb7,0x4b,0x36,
          0x0f,0xb7,0x43,0x34});
    rel(0xe9,clone+render_cache_rva-render_begin_rva);
    // Uncached: align 32-byte position/normal scratch in [ebp-0x40,-0x11].
    emit({0x8d,0x45,0xc0,0x83,0xc0,0x0f,0x83,0xe0,0xf0});
    rel(0xe9,clone+render_direct_rva-render_begin_rva);
    if(offset!=code.size())return false;
    std::memset(code.data()+so,0x90,sizeof(site));
    render_put_rel(code.data()+so,0xe9,clone+so,clone+render_original_size);
    out=code;
    return true;
}
}
