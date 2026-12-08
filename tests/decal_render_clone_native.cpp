#include <windows.h>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "decal_render_clone.hpp"
using namespace caf_decal;
namespace {
int route=0, calls=0;
void* expected_renderer=nullptr;
void* expected_mesh=nullptr;
void* expected_vertex=nullptr;
int __stdcall mock_guard(void* renderer,void* mesh,void* vertex) {
    assert(renderer==expected_renderer);
    assert(mesh==expected_mesh);
    assert(vertex==expected_vertex);
    ++calls;
    return route;
}
void put_jump(std::uint8_t* code,std::uint32_t from,std::uint32_t to,
              std::uint32_t module) {
    render_put_rel(code+from-render_begin_rva,0xe9,module+from,module+to);
}
}
int main() {
    static_assert(sizeof(void*)==4,"x86-only synthetic executable test");
    constexpr auto len=render_original_size;
    static_assert(len==600 && render_stub_size==47);
    auto* module=static_cast<std::uint8_t*>(VirtualAlloc(nullptr,0x80000,
        MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    auto* clone=static_cast<std::uint8_t*>(VirtualAlloc(nullptr,4096,
        MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    assert(module&&clone);
    const auto m=static_cast<std::uint32_t>(
        reinterpret_cast<std::uintptr_t>(module));
    const auto dest=static_cast<std::uint32_t>(
        reinterpret_cast<std::uintptr_t>(clone));
    const auto helper=static_cast<std::uint32_t>(
        reinterpret_cast<std::uintptr_t>(&mock_guard));
    RenderOriginal body{};
    body.fill(0x90);
    // Synthetic function: x86 thiscall, 3 stack args. Preserve EBX and
    // simulate the real frame locals before entering the guarded window.
    const std::uint8_t prefix[]={
        0x55,0x8b,0xec,0x83,0xec,0x10,
        0x89,0x4d,0xfc,0x89,0x5d,0xf0,
        0x8b,0x5d,0x08,0x8b,0x45,0x0c,0x89,0x45,0xf8
    };
    std::memcpy(body.data(),prefix,sizeof(prefix));
    render_put_rel(body.data()+sizeof(prefix),0xe9,
        m+render_begin_rva+static_cast<std::uint32_t>(sizeof(prefix)),
        m+render_site_rva);
    const std::uint8_t site[]={0x0f,0xb7,0x4b,0x36,0x0f,0xb7,0x43,0x34};
    std::memcpy(body.data()+render_site_rva-render_begin_rva,site,sizeof(site));
    render_write32(body.data()+render_abs_rva-render_begin_rva,
                   m+render_abs_target);
    for(const auto& call:render_calls) {
        render_put_rel(body.data()+call.site-render_begin_rva,0xe8,
                       m+call.site,m+call.target);
    }
    // Cached resume: synthetic return 1, then jump epilogue.
    const auto cached=render_cache_rva-render_begin_rva;
    body[cached]=0xb0;body[cached+1]=1;
    render_put_rel(body.data()+cached+2,0xe9,
                   m+render_cache_rva+2,m+0x51ed);
    // Direct resume: check EAX is an aligned local scratch pointer,
    // return true if aligned, then jump epilogue.
    const auto direct=render_direct_rva-render_begin_rva;
    const std::uint8_t check[]={0xa9,0x0f,0,0,0,0x0f,0x94,0xc0};
    std::memcpy(body.data()+direct,check,sizeof(check));
    render_put_rel(body.data()+direct+sizeof(check),0xe9,
                   m+render_direct_rva+sizeof(check),m+0x51ed);
    const auto ep=0x51ed-render_begin_rva;
    body[ep]=0x8b;body[ep+1]=0x5d;body[ep+2]=0xf0; // restore EBX
    body[ep+3]=0x8b;body[ep+4]=0xe5;             // restore ESP
    body[ep+5]=0x5d;                            // pop EBP
    body[0x51f5-render_begin_rva]=0xc2;
    body[0x51f6-render_begin_rva]=0x0c;
    body[0x51f7-render_begin_rva]=0;
    const auto original=body;
    RenderCode output{};
    assert(build_render_clone(body,m,dest,helper,output));
    assert(std::memcmp(body.data(),original.data(),len)==0);
    assert(output[5]==0x40);
    assert(render_rel_target(output.data()+render_site_rva-render_begin_rva,
                             dest+render_site_rva-render_begin_rva)==dest+len);
    for(const auto& call:render_calls) {
        const auto offset=call.site-render_begin_rva;
        assert(render_rel_target(output.data()+offset,dest+offset)==m+call.target);
    }
    // All mutation failures must leave caller's output unchanged.
    auto mutated=body;mutated[render_site_rva-render_begin_rva]^=1;
    const auto clean=output;
    assert(!build_render_clone(mutated,m,dest,helper,output));
    assert(std::memcmp(output.data(),clean.data(),output.size())==0);
    assert(!build_render_clone(body,m,0,helper,output));
    std::memcpy(clone,clean.data(),clean.size());
    DWORD previous=0;
    assert(VirtualProtect(clone,4096,PAGE_EXECUTE_READ,&previous));
    assert(FlushInstructionCache(GetCurrentProcess(),clone,clean.size()));
    alignas(16) std::uint8_t packed[64]{};
    auto* mesh=reinterpret_cast<void*>(0x12340000);
    auto* renderer=reinterpret_cast<void*>(0x11220000);
    expected_renderer=renderer;expected_mesh=mesh;expected_vertex=packed;
    // Stub restores body/model/mesh from these packed 16-bit fields.
    packed[0x32]=1;packed[0x34]=2;packed[0x36]=3;
    using Member=bool (__thiscall*)(void*,void*,void*,void*);
    const auto execute=reinterpret_cast<Member>(clone);
    for(int i=0;i<16;++i) {
        route=i%2;
        assert(execute(renderer,packed,mesh,nullptr));
    }
    assert(calls==16);
    assert(VirtualFree(clone,0,MEM_RELEASE));
    assert(VirtualFree(module,0,MEM_RELEASE));
    std::puts("Synthetic executable x86 render clone: both dispatches, ABI, aligned scratch and relocation passed");
}
