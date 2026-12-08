#include "decal_entry.hpp"
#include "decal_render_wrapper.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace caf_decal;
namespace caf_studio {void logDiagnostic(const char*,bool) noexcept {}}
namespace {
bool __fastcall fake_clone(void*,void*,void*,void*,void*) {return true;}
DWORD WINAPI idle(void* event) {
    WaitForSingleObject(event,INFINITE);
    return 0;
}
}
int main() {
    static_assert(sizeof(void*)==4,"x86-only entry install test");
    auto* mem=static_cast<unsigned char*>(
        VirtualAlloc(nullptr,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    assert(mem && (reinterpret_cast<std::uintptr_t>(mem)&7u)==0);
    RenderOriginal expected{};
    expected.fill(0x90);
    const unsigned char prologue[]={0x55,0x8b,0xec,0x83,0xec,
                                    0x10,0x8b,0x45};
    memcpy(expected.data(),prologue,sizeof(prologue));
    memcpy(mem,expected.data(),expected.size());
    DWORD old=0;
    assert(VirtualProtect(mem,4096,PAGE_EXECUTE_READ,&old));
    auto clone=reinterpret_cast<DrawMultiBoneClone>(&fake_clone);
    auto mismatch=expected;
    mismatch[100]^=1;
    const auto rejected=install_render_entry(mem,mismatch,clone);
    assert(rejected.result==InstallResult::rejected);
    assert(!rejected.retain_clone);
    assert(memcmp(mem,expected.data(),expected.size())==0);
    // A real concurrent but idle worker exercises suspend/resume ownership.
    HANDLE evt=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    HANDLE thread=CreateThread(nullptr,0,idle,evt,0,nullptr);
    assert(evt&&thread);
    const auto installed=install_render_entry(mem,expected,clone);
    assert(installed.result==InstallResult::installed &&
           installed.retain_clone);
    assert(mem[0]==0xe9 && mem[5]==0x90 &&
           mem[6]==expected[6] && mem[7]==expected[7]);
    const auto resolved=render_rel_target(mem,
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(mem)));
    assert(resolved==reinterpret_cast<std::uintptr_t>(&wrapped_multi_bone_decal));
    MEMORY_BASIC_INFORMATION mbi{};
    assert(VirtualQuery(mem,&mbi,sizeof(mbi)));
    assert(mbi.Protect==PAGE_EXECUTE_READ);
    // Once published, a second install attempt cannot clobber the entry.
    const auto repeat=install_render_entry(mem,expected,clone);
    assert(repeat.result==InstallResult::rejected);
    assert(mem[0]==0xe9);
    SetEvent(evt);
    assert(WaitForSingleObject(thread,5000)==WAIT_OBJECT_0);
    CloseHandle(thread);CloseHandle(evt);
    // The clone was published and therefore must outlive any in-flight
    // wrapper; this synthetic process will exit after the check.
    VirtualFree(mem,0,MEM_RELEASE);
    std::puts("Render entry transaction: strict compare, atomic install, protected page, repeat rejection passed");
}
