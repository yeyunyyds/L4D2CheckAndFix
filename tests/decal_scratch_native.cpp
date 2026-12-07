#include "decal_scratch.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace caf_decal;
namespace {
LONG allocations=0, releases=0;
bool fail=false, raise=false, nest=false;
void* allocate(std::size_t bytes) noexcept {
    if(fail) return nullptr;
    void* p=process_allocate(bytes);
    if(p) InterlockedIncrement(&allocations);
    return p;
}
void release(void* p) noexcept {
    InterlockedIncrement(&releases); process_release(p);
}
void setup(Scratch& s) { s.allocate=&allocate; s.release=&release; }
constexpr Args words{{1,2,3,4,5,6,7,8,9,10,11}};
void __fastcall fake(void* self,void*,std::uint32_t a,std::uint32_t b,std::uint32_t c,
    std::uint32_t d,std::uint32_t e,std::uint32_t f,std::uint32_t g,std::uint32_t h,
    std::uint32_t i,std::uint32_t j,std::uint32_t k,Scratch* ctx) {
    assert(self==reinterpret_cast<void*>(0x1234));
    const std::uint32_t actual[]={a,b,c,d,e,f,g,h,i,j,k};
    assert(std::memcmp(actual,words.word,sizeof(actual))==0);
    const auto p=prepare(*ctx,174593,0,false);
    if(fail) { assert(!p && !ctx->raw); return; }
    assert(p>1 && !(p&15u) && ctx->bytes==2095120);
    auto* buf=reinterpret_cast<unsigned char*>(p);
    buf[0]=0x31; buf[ctx->bytes-1]=0x42;
    if(nest) {
        Scratch other; setup(other);
        const auto q=prepare(other,174593,0,false);
        assert(q>1 && q!=p);
        cleanup(other);
        assert(buf[0]==0x31 && buf[ctx->bytes-1]==0x42);
    }
    if(raise) RaiseException(0xe0424242u,0,0,nullptr);
}
void call(Scratch& s) {
    invoke(reinterpret_cast<Clone>(&fake),reinterpret_cast<void*>(0x1234),words,s);
}
bool unwind(Scratch& s) {
    bool caught=false;
    __try { call(s); }
    __except(GetExceptionCode()==0xe0424242u ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) { caught=true; }
    return caught;
}
DWORD WINAPI worker(void*) {
    for(int i=0;i<32;i++) { Scratch s; setup(s); call(s); assert(!s.raw); }
    return 0;
}
}
int main() {
    assert(decide(174593,1048576,true).route==Route::heap);
    assert(decide(10000,1048576,true).route==Route::native);
    assert(decide(10000,131072,true).route==Route::heap);
    assert(decide(10000,0,false).route==Route::heap);
    assert(decide(0,1048576,true).route==Route::native);
    assert(decide(-1,1048576,true).route==Route::skip);
    assert(decide(INT32_MAX,1048576,true).route==Route::skip);
    assert(decide(max_bytes/12,0,false).bytes==max_bytes);
    assert(decide(max_bytes/12+1,0,false).route==Route::skip);
    { Scratch s; assert(prepare(s,0,0,false)>1); cleanup(s); assert(!s.raw && s.cleanup_ok); }
    { Scratch s; setup(s); assert(prepare(s,10000,1048576,true)==1); cleanup(s); }
    { Scratch s; setup(s); assert(prepare_from_stack(&s,-1,0)==0); cleanup(s); }
    { Scratch s; setup(s); call(s); assert(!s.raw); cleanup(s); }
    { Scratch s; setup(s); nest=true; call(s); nest=false; assert(!s.raw); }
    { Scratch s; setup(s); fail=true; call(s); fail=false; assert(!s.raw); }
    { Scratch s; setup(s); raise=true; assert(unwind(s)); raise=false; assert(!s.raw); }
    HANDLE threads[2]={CreateThread(nullptr,0,worker,nullptr,0,nullptr),CreateThread(nullptr,0,worker,nullptr,0,nullptr)};
    assert(threads[0] && threads[1]);
    assert(WaitForMultipleObjects(2,threads,TRUE,INFINITE)==WAIT_OBJECT_0);
    for(auto t:threads) CloseHandle(t);
    assert(allocations==releases && allocations==68);
    std::puts("x86 scratch policy, ABI, nested ownership, OOM, SEH and concurrent tests passed");
}
