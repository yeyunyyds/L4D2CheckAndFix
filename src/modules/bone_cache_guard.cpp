#include "bone_cache_guard.hpp"
#include "../core/runtime.hpp"
#include "../guard.hpp"
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <cstdio>
static_assert(sizeof(void*)==4,"x86 only");
namespace bone_cache {
namespace {
volatile LONG reported=0;
bool VerifyImage(HMODULE mod) {
    const auto* base=reinterpret_cast<const std::uint8_t*>(mod);
    const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<64 || dos->e_lfanew>4096) return false;
    const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(base+dos->e_lfanew);
    return nt->Signature==IMAGE_NT_SIGNATURE &&
        nt->FileHeader.Machine==IMAGE_FILE_MACHINE_I386 &&
        nt->FileHeader.TimeDateStamp==caf::timestamp &&
        nt->OptionalHeader.Magic==IMAGE_NT_OPTIONAL_HDR32_MAGIC &&
        nt->OptionalHeader.SizeOfImage==caf::image_size &&
        std::memcmp(base+caf::destroy_rva,caf::original.data(),caf::original.size())==0;
}
template<class T> T Read(const std::uint8_t* p) {
    T result{};
    std::memcpy(&result,p,sizeof(T));
    return result;
}
// Called only on the invalid path, with the native cache lock still held.
// Fixed maximum output, no allocation and no game calls.
void __cdecl Report(const std::uint8_t* manager,const std::uint8_t* slot,
                    std::uint32_t handle,std::uint32_t index) {
    LONG hit=InterlockedIncrement(&reported);
    if(hit>64) return;
    char line[320]{};
    const int n=std::snprintf(line,sizeof(line),
        "[CAF] skipped null bone store hit=%ld tid=%lu handle=%08X index=%u serial=%u lock=%u prev=%u next=%u used=%u\n",
        hit,GetCurrentThreadId(),handle,index,
        static_cast<unsigned>(Read<std::uint16_t>(slot+2)),
        static_cast<unsigned>(Read<std::uint16_t>(slot)),
        static_cast<unsigned>(Read<std::uint16_t>(slot+8)),
        static_cast<unsigned>(Read<std::uint16_t>(slot+10)),
        Read<std::uint32_t>(manager+8));
    if(n>0) caf_core::log(line);
}

}
bool install(HMODULE mod) {
    if(!mod || mod!=GetModuleHandleW(L"server.dll")) {caf_core::log("[CAF] unexpected server module\n");return false;}
    if(!caf_core::verifyDisk(mod,caf::sha256) || !VerifyImage(mod)) {caf_core::log("[CAF] rejected: disk/image identity or original code mismatch\n");return false;}
    auto* base=reinterpret_cast<std::uint8_t*>(mod);
    auto* mem=static_cast<std::uint8_t*>(VirtualAlloc(nullptr,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    if(!mem){caf_core::log("[CAF] allocation failed\n");return false;}
    const auto base32=static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(base));
    const auto stub32=static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(mem));
    const auto report32=static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&Report));
    auto code=caf::stub(base32,stub32,report32);
    std::memcpy(mem,code.data(),code.size());
    DWORD old=0;
    if(!VirtualProtect(mem,4096,PAGE_EXECUTE_READ,&old) ||
       !FlushInstructionCache(GetCurrentProcess(),mem,code.size())) {
        VirtualFree(mem,0,MEM_RELEASE);caf_core::log("[CAF] stub protection/cache failed\n");return false;
    }
    // The L4N v2 ABI has no unload callback. Pin our code for process lifetime
    // so the rare-path reporter cannot dangle. Never install a late fallback.
    HMODULE self=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
           reinterpret_cast<LPCWSTR>(&Report),&self)) {
        VirtualFree(mem,0,MEM_RELEASE);caf_core::log("[CAF] module pin failed\n");return false;
    }
    auto* site=base+caf::atomic_rva;
    if(!caf_core::reserve("BoneCacheGuard",site,8)) {
        VirtualFree(mem,0,MEM_RELEASE);
        caf_core::log("[CAF] bone patch ownership conflict\n");
        return false;
    }
    auto replacement=caf::patch(base32,stub32);
    LONG64 wanted=0,expected=0;
    std::memcpy(&wanted,replacement.data(),8);
    std::memcpy(&expected,caf::original.data()+caf::atomic_rva-caf::destroy_rva,8);
    if(!VirtualProtect(site,8,PAGE_EXECUTE_READWRITE,&old)) {
        caf_core::cancel("BoneCacheGuard",site);
        VirtualFree(mem,0,MEM_RELEASE);caf_core::log("[CAF] site protection failed\n");return false;
    }
    // Preserve the preceding ret immediate and atomically compare/exchange the
    // aligned 8-byte window. This is not a general hot-patching mechanism.
    const LONG64 found=InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(site),wanted,expected);
    const bool applied=found==expected;
    const bool flushed=FlushInstructionCache(GetCurrentProcess(),site,8)!=FALSE;
    DWORD unused=0;
    const bool restored=VirtualProtect(site,8,old,&unused)!=FALSE;
    if(!applied) {
        caf_core::cancel("BoneCacheGuard",site);
        VirtualFree(mem,0,MEM_RELEASE);
        caf_core::log("[CAF] rejected: concurrent site change\n");
    } else {
        caf_core::commit("BoneCacheGuard",site);
        caf_core::log("[CAF] installed bone-cache guard v0.2.0-experimental at RVA 0x504E32\n");
    }
    if(!flushed || !restored) caf_core::log("[CAF] WARNING: instruction cache/protection operation failed; restart\n");
    return applied;
}

}
