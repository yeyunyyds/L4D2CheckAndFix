#include "decal_entry.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace caf_decal;
namespace caf_studio { void logDiagnostic(const char*,bool) noexcept {} }
namespace {
LONG wrapper_calls=0;
volatile LONG spinning=0, stop_spin=0;
void __fastcall fake_clone(void* self,void*,std::uint32_t a,std::uint32_t b,
    std::uint32_t c,std::uint32_t d,std::uint32_t e,std::uint32_t f,std::uint32_t g,
    std::uint32_t h,std::uint32_t i,std::uint32_t j,std::uint32_t k,Scratch* scratch){
    assert(self==reinterpret_cast<void*>(0x1234));
    const unsigned args[]={a,b,c,d,e,f,g,h,i,j,k};
    for(unsigned n=0;n<11;++n) assert(args[n]==n+1);
    const auto p=prepare(*scratch,174593,0,false);
    assert(p>1 && !(p&15));
    memset(reinterpret_cast<void*>(p),0xa5,scratch->bytes);
    InterlockedIncrement(&wrapper_calls);
}
using Entry=void(__thiscall*)(void*,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned);
DWORD WINAPI idle(void* event){WaitForSingleObject(event,INFINITE);return 0;}
}
int main(int argc,char** argv){
    auto* mem=static_cast<unsigned char*>(VirtualAlloc(nullptr,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    assert(mem);
    Original expected{};
    const unsigned char prefix[]={0x55,0x8b,0xec,0x83,0xec,0x74,0xa1,0x70};
    memcpy(expected.data(),prefix,sizeof(prefix));
    // A test-only thread procedure inside the audited function range:
    // publish readiness, spin until main releases it, then return DWORD 0.
    unsigned char loop[]={0xc7,0x05,0,0,0,0,1,0,0,0,
        0xa1,0,0,0,0,0x85,0xc0,0x74,0xf7,0x31,0xc0,0xc2,0x04,0};
    put32(loop+2,static_cast<unsigned>(reinterpret_cast<uintptr_t>(&spinning)));
    put32(loop+11,static_cast<unsigned>(reinterpret_cast<uintptr_t>(&stop_spin)));
    memcpy(expected.data()+128,loop,sizeof(loop));
    memcpy(mem,expected.data(),expected.size());DWORD old=0;
    assert(VirtualProtect(mem,4096,PAGE_EXECUTE_READ,&old));
    auto fake=reinterpret_cast<Clone>(&fake_clone);
    if(argc>1 && strcmp(argv[1],"rollback")==0){
        test_force_flush_failure_once();
        const auto rollback=install_entry(mem,expected,fake);
        assert(rollback.result==InstallResult::rejected);
        assert(rollback.retain_clone);
        assert(strcmp(rollback.reason,"flush_failed_rolled_back")==0);
        assert(test_clone_is_retained());
        assert(memcmp(mem,expected.data(),expected.size())==0);
        VirtualFree(mem,0,MEM_RELEASE);
        std::puts("post-commit flush failure rollback keeps clone reachable passed");
        return 0;
    }
    auto bad=expected;bad[100]=1;
    auto reject=install_entry(mem,bad,fake);
    assert(reject.result==InstallResult::rejected && !reject.retain_clone && memcmp(mem,expected.data(),expected.size())==0);
    assert(FlushInstructionCache(GetCurrentProcess(),mem,expected.size()));
    HANDLE spin=CreateThread(nullptr,0,reinterpret_cast<LPTHREAD_START_ROUTINE>(mem+128),nullptr,0,nullptr);
    assert(spin);
    const auto deadline=GetTickCount64()+5000;
    while(!InterlockedCompareExchange(&spinning,0,0) && GetTickCount64()<deadline) Sleep(1);
    assert(spinning==1);
    auto busy=install_entry(mem,expected,fake);
    assert(busy.result==InstallResult::rejected && strcmp(busy.reason,"thread_inside_adddecal")==0 && memcmp(mem,expected.data(),expected.size())==0);
    InterlockedExchange(&stop_spin,1);
    assert(WaitForSingleObject(spin,5000)==WAIT_OBJECT_0);
    CloseHandle(spin);
    HANDLE event=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    HANDLE thread=CreateThread(nullptr,0,idle,event,0,nullptr);
    assert(event&&thread);
    auto good=install_entry(mem,expected,fake);
    assert(good.result==InstallResult::installed && good.retain_clone);
    assert(mem[0]==0xe9 && mem[5]==0x90 && mem[6]==expected[6] && mem[7]==expected[7]);
    assert(dest(mem,static_cast<unsigned>(reinterpret_cast<uintptr_t>(mem)))==
        reinterpret_cast<uintptr_t>(test_wrapper()));
    auto f=reinterpret_cast<Entry>(mem);
    for(unsigned i=0;i<8;++i) f(reinterpret_cast<void*>(0x1234),1,2,3,4,5,6,7,8,9,10,11);
    assert(wrapper_calls==8);
    MEMORY_BASIC_INFORMATION mbi{};assert(VirtualQuery(mem,&mbi,sizeof(mbi)));
    assert(mbi.Protect==PAGE_EXECUTE_READ);
    SetEvent(event);assert(WaitForSingleObject(thread,5000)==WAIT_OBJECT_0);
    CloseHandle(thread);CloseHandle(event);
    VirtualFree(mem,0,MEM_RELEASE);
    std::puts("startup entry transaction, rejection, wrapper ABI, heap and thread resume passed");
}
