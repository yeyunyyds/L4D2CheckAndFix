#include <windows.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#include "decal_clone.hpp"
#include "decal_scratch.hpp"
using namespace caf_decal;
namespace {
struct Result {std::uint32_t pointer, ecx, esp;};
bool force_oom=false;
void* noalloc(std::size_t) noexcept {return nullptr;}
std::uintptr_t __cdecl helper(Scratch* s,std::int32_t count,std::uintptr_t) noexcept {
    if(force_oom) s->allocate=&noalloc;
    return prepare(*s,count,1024u*1024u,true);
}
void run(Clone clone,int count,bool oom,Route route) {
    Result result{0xaaaaaaaa,0,0}; Args args{};
    args.word[0]=reinterpret_cast<std::uintptr_t>(&result);
    args.word[1]=static_cast<std::uint32_t>(count);
    void* self=reinterpret_cast<void*>(0x12345678);
    Scratch ctx; force_oom=oom;
    invoke(clone,self,args,ctx);
    assert(ctx.route==route && !ctx.raw && ctx.cleanup_ok);
    if(route==Route::skip) assert(result.pointer==0);
    else {
        assert(result.pointer>1 && result.ecx==reinterpret_cast<std::uintptr_t>(self));
        if(route==Route::native) assert(result.pointer==result.esp);
        if(route==Route::heap) assert((result.pointer&15)==0 && result.pointer!=result.esp);
    }
}
}
int main(){
    // Synthetic x86 function: same entry fingerprint, ABI, allocation window
    // and live stub, fake body/stack probe. Never executes original game code.
    auto* mod=static_cast<unsigned char*>(VirtualAlloc(nullptr,0x70000,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    auto* dst=static_cast<unsigned char*>(VirtualAlloc(nullptr,4096,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    assert(mod && dst);
    const auto m=static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(mod));
    const auto c=static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(dst));
    Original in{};
    const unsigned char prologue[]={0x55,0x8b,0xec,0x83,0xec,0x74,0xa1,0x70,0,0,0,
        0x53,0x56,0x57,0x89,0x4d,0xf0,0x8b,0x45,0x0c};
    memcpy(in.data(),prologue,sizeof(prologue));put32(in.data()+7,m+0x70);
    // EAX holds count; save ECX at [EBP-0x10], jump to audited allocation site.
    relative(in.data()+sizeof(prologue),0xe9,m+begin_rva+sizeof(prologue),m+site_rva);
    for(auto call:calls) relative(in.data()+call.site-begin_rva,0xe8,m+call.site,m+call.target);
    memcpy(in.data()+site_rva-begin_rva,window,sizeof(window));
    // On success load pointer and report it plus restored ECX and current ESP.
    relative(in.data()+cont_rva-begin_rva,0xe9,m+cont_rva,m+0x8638);
    const unsigned char success[]={0x8b,0x45,0xb0,0x8b,0x55,0x08,0x89,0x02,0x89,0x4a,0x04,0x89,0x62,0x08};
    memcpy(in.data()+0x8638-begin_rva,success,sizeof(success));
    relative(in.data()+0x8638-begin_rva+sizeof(success),0xe9,m+0x8638+sizeof(success),m+0x88e1);
    const unsigned char skipped[]={0x8b,0x55,0x08,0x31,0xc0,0x89,0x02};
    memcpy(in.data()+clean_rva-begin_rva,skipped,sizeof(skipped));
    relative(in.data()+clean_rva-begin_rva+sizeof(skipped),0xe9,m+clean_rva+sizeof(skipped),m+0x88e1);
    const unsigned char restore[]={0x8d,0x65,0x80,0x5f,0x5e,0x5b,0x8b,0xe5,0x5d};
    memcpy(in.data()+0x88e1-begin_rva,restore,sizeof(restore));
    relative(in.data()+0x88e1-begin_rva+sizeof(restore),0xe9,m+0x88e1+sizeof(restore),m+0x8919);
    in[0x8919-begin_rva]=0xc2;in[0x891a-begin_rva]=0x2c;
    // Minimal probe ABI for small synthetic stack allocation only:
    // pop return address, subtract requested bytes, re-push return, ret.
    const unsigned char probe[]={0x5a,0x29,0xc4,0x52,0xc3};
    memcpy(mod+probe_rva,probe,sizeof(probe));
    Code out{};
    assert(build_clone(in,m,c,static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&helper)),out));
    memcpy(dst,out.data(),out.size()); DWORD old=0;
    assert(VirtualProtect(mod,0x70000,PAGE_EXECUTE_READ,&old));
    assert(VirtualProtect(dst,4096,PAGE_EXECUTE_READ,&old));
    assert(FlushInstructionCache(GetCurrentProcess(),mod,0x70000));
    assert(FlushInstructionCache(GetCurrentProcess(),dst,out.size()));
    auto clone=reinterpret_cast<Clone>(dst);
    run(clone,174593,false,Route::heap);
    run(clone,8,false,Route::native);
    run(clone,174593,true,Route::skip);
    run(clone,-1,false,Route::skip);
    for(int i=0;i<64;++i) run(clone,174593,false,Route::heap);
    VirtualFree(dst,0,MEM_RELEASE);VirtualFree(mod,0,MEM_RELEASE);
    std::puts("generated x86 allocation stub executed: heap, native, OOM, invalid");
}
