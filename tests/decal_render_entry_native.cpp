#include "decal_entry.hpp"
#include "decal_render_wrapper.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>
using namespace caf_decal;
namespace caf_studio {void logDiagnostic(const char*,bool) noexcept {}}
namespace {
void* correct_self=nullptr;
void* correct_builder=nullptr;
void* correct_material=nullptr;
void* correct_header=nullptr;
int clone_calls=0;
bool __fastcall fake_clone(void* self,void*,void* builder,void* material,void* header) {
    assert(self==correct_self && builder==correct_builder &&
           material==correct_material && header==correct_header);
    ++clone_calls;
    return true;
}
void put32(unsigned char* p,unsigned off,std::uint32_t v) {
    std::memcpy(p+off,&v,4);
}
void put16(unsigned char* p,unsigned off,std::uint16_t v) {
    std::memcpy(p+off,&v,2);
}
void ptr(unsigned char* p,unsigned off,const void* v) {
    put32(p,off,static_cast<std::uint32_t>(
        reinterpret_cast<std::uintptr_t>(v)));
}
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
    // End-to-end: patched entry -> __fastcall wrapper -> bounded material
    // validator -> private __thiscall clone, using a genuine packed x86
    // DecalVertex_t linked-list node and minimal MDL49 layout.
    std::vector<unsigned char> renderer(0x200),builder(32),
        material(64),studio(800),node(64),pose(64*48);
    std::memcpy(studio.data(),"IDST",4);
    put32(studio.data(),4,49);put32(studio.data(),76,800);
    put32(studio.data(),156,64);put32(studio.data(),232,1);
    put32(studio.data(),236,240);
    put32(studio.data(),244,1);put32(studio.data(),252,16);
    put32(studio.data()+256,72,1);put32(studio.data()+256,76,148);
    put32(studio.data()+404,8,100);
    put16(node.data(),48,1);
    node[44]=3;node[47]=1;
    put16(node.data(),60,0xffff);put16(node.data(),62,0xffff);
    ptr(material.data(),0x18,node.data());
    put32(material.data(),0x1c,1);put16(material.data(),0x24,0);
    put16(material.data(),0x2a,1);put16(material.data(),0x2e,0);
    ptr(renderer.data(),0xa0,pose.data());
    correct_self=renderer.data();correct_builder=builder.data();
    correct_material=material.data();correct_header=studio.data();
    auto patched=reinterpret_cast<DrawMultiBoneClone>(mem);
    assert(patched(correct_self,correct_builder,correct_material,correct_header));
    assert(clone_calls==1);
    put16(node.data(),50,1); // invalid bodypart should never reach clone
    assert(!patched(correct_self,correct_builder,correct_material,correct_header));
    assert(clone_calls==1);
    put16(node.data(),50,0);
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
    std::puts("Render entry: atomic install, end-to-end wrapper/clone ABI, invalid-material rejection passed");
}
