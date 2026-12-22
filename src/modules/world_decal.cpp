// SPDX-License-Identifier: MIT
// MSVC Win32. Install at startup only, before world rendering.
#include "world_decal.hpp"
#include "../core/runtime.hpp"
#include <cstring>
#include <cstdint>

namespace world_decal {
static_assert(sizeof(void*) == 4);
namespace {
constexpr char engineHash[] = "d451800729322f25bfc65d58a408edb4f4243a8ea8c26fabccbba4bc7ecc1db3";
BYTE *surfaceResume, *surfaceNext, *dispResume, *dispBegin, *dispNext;

// ECX already contains surfID. EBX already points to the next list node.
// Preserve the cached surface when skipping a null transition.
__declspec(naked) void surfaceGate() {
    __asm {
        test ecx, ecx
        jz invalidSurface
        movss xmm0, dword ptr [esi+10h]
        jmp dword ptr [surfaceResume]
    invalidSurface:
        jmp dword ptr [surfaceNext]
    }
}

// EAX = fragment vertices, ECX = next fragment, EDX = previous vertex count.
// Save the next link even for a discarded fragment. Begin resets both counters.
__declspec(naked) void dispGate() {
    __asm {
        mov [ebp-0A28h], ecx
        cmp eax, 3
        jl invalidFragment
        cmp eax, [ebp-0A0Ch]
        jg invalidFragment
        lea ecx, [eax+eax*2-6]
        cmp ecx, [ebp-0A20h]
        jg invalidFragment
        cmp byte ptr [ebp-09F9h], 0
        jne firstFragment
        jmp dword ptr [dispResume]
    firstFragment:
        mov [ebp-0A2Ch], eax
        jmp dword ptr [dispBegin]
    invalidFragment:
        jmp dword ptr [dispNext]
    }
}

struct Window { DWORD rva; BYTE bytes[8]; };
constexpr Window surfaces[] = {
    {0x102150,{0xf3,0x0f,0x10,0x46,0x10,0x8b,0xc7,0x83}},
    {0x102144,{0x3b,0x8d,0xc8,0xf5,0xff,0xff,0x0f,0x84}},
    {0x10216e,{0x8b,0x41,0x04,0xf3,0x0f,0x10,0x00,0xf3}},
    {0x102725,{0x85,0xdb,0x0f,0x85,0x95,0xf9,0xff,0xff}}
};
constexpr Window disps[] = {
    {0xb6340,{0x89,0x8d,0xd8,0xf5,0xff,0xff,0x8d,0x0c}},
    {0xb6346,{0x8d,0x0c,0x10,0x89,0x85,0xd4,0xf5,0xff}},
    {0xb63d1,{0x8b,0x8d,0xc8,0xfe,0xff,0xff,0x8b,0x01}},
    {0xb6432,{0x33,0xff,0x80,0xbd,0x07,0xf6,0xff,0xff}},
    {0xb64a7,{0x33,0xdb,0x89,0xbd,0x00,0xf6,0xff,0xff}},
    {0xb66bd,{0xba,0xff,0xff,0x00,0x00,0x89,0x9d,0xe8}}
};

template<size_t N>
bool matches(BYTE* base, const Window (&windows)[N]) noexcept {
    for(const auto& w : windows) {
        BYTE data[8];
        SIZE_T count = 0;
        if(!ReadProcessMemory(GetCurrentProcess(), base+w.rva, data, 8, &count)
            || count!=8 || std::memcmp(data,w.bytes,8)) return false;
    }
    return true;
}

// Replace one complete instruction in an aligned eight-byte window.
// Compare the whole window atomically, preserving adjacent instruction bytes.
bool publish(BYTE* site, const Window& w, void (*gate)(), const char* owner) {
    if((reinterpret_cast<uintptr_t>(site)&7) || !caf_core::reserve(owner,site,8)) return false;
    LONG64 before, after;
    std::memcpy(&before,w.bytes,8);
    after=before;
    BYTE* bytes=reinterpret_cast<BYTE*>(&after);
    bytes[0]=0xe9;
    const DWORD rel=reinterpret_cast<uintptr_t>(gate)-reinterpret_cast<uintptr_t>(site+5);
    std::memcpy(bytes+1,&rel,4);
    DWORD old=0, ignored=0;
    bool ok=false;
    if(VirtualProtect(site,8,PAGE_EXECUTE_READWRITE,&old)) {
        ok=InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(site),after,before)==before;
        if(ok && !FlushInstructionCache(GetCurrentProcess(),site,8))
            caf_core::log("world_decal warning=flush_failed");
        if(!VirtualProtect(site,8,old,&ignored))
            caf_core::log("world_decal warning=restore_failed");
    }
    if(ok) caf_core::commit(owner,site);
    else caf_core::cancel(owner,site);
    return ok;
}
}

bool install(HMODULE engine, bool displacement) noexcept {
    if(!engine || engine!=GetModuleHandleW(L"engine.dll") ||
       !caf_core::verifyDisk(engine,engineHash)) return false;
    auto* base=reinterpret_cast<BYTE*>(engine);
    if(displacement ? !matches(base,disps) : !matches(base,surfaces)) return false;
    HMODULE self=nullptr, held=nullptr;
    constexpr DWORD flags=GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN;
    if(!GetModuleHandleExW(flags,reinterpret_cast<LPCWSTR>(&install),&self) ||
       !GetModuleHandleExW(flags,reinterpret_cast<LPCWSTR>(base),&held) || held!=engine) return false;
    if(displacement) {
        dispResume=base+0xb6346;
        dispBegin=base+0xb6432;
        dispNext=base+0xb66bd;
        return publish(base+disps[0].rva,disps[0],dispGate,"DisplacementDecalGuard");
    }
    surfaceResume=base+0x102155;
    surfaceNext=base+0x102725;
    return publish(base+surfaces[0].rva,surfaces[0],surfaceGate,"SurfaceDecalGuard");
}
}
