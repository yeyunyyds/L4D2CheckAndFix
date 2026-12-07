#include "decal_entry.hpp"
#include "decal_thread_stability.hpp"
#include "studio_log.hpp"
#include <tlhelp32.h>
#include <cstdio>
#include <cstring>
namespace caf_decal {
namespace {
PVOID volatile target=nullptr;
volatile LONG route_hits[3]{}, large_hits=0;
constexpr unsigned max_threads=256;
struct Thread {DWORD id;HANDLE h;bool paused;};
struct Threads {
    Thread t[max_threads]{};
    unsigned count=0;
    ~Threads(){resume();}
    bool resume() noexcept {
        bool ok=true;
        for(unsigned i=count;i>0;--i){
            auto& x=t[i-1];
            if(x.paused && ResumeThread(x.h)==DWORD(-1)) ok=false;
            if(x.h) CloseHandle(x.h);
            x.h=nullptr;x.paused=false;
        }
        count=0;return ok;
    }
};
bool collect(DWORD (&ids)[max_threads],unsigned& count) noexcept {
    count=0;
    HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);
    if(snap==INVALID_HANDLE_VALUE) return false;
    THREADENTRY32 item{};item.dwSize=sizeof(item);
    BOOL more=Thread32First(snap,&item);
    if(!more){CloseHandle(snap);return false;}
    const DWORD pid=GetCurrentProcessId(),self=GetCurrentThreadId();
    bool ok=true;
    while(more){
        if(item.dwSize>=FIELD_OFFSET(THREADENTRY32,th32OwnerProcessID)+sizeof(DWORD) &&
            item.th32OwnerProcessID==pid && item.th32ThreadID!=self){
            if(count==max_threads){ok=false;break;}
            ids[count++]=item.th32ThreadID;
        }
        item.dwSize=sizeof(item); more=Thread32Next(snap,&item);
        if(!more && GetLastError()!=ERROR_NO_MORE_FILES) ok=false;
    }
    CloseHandle(snap);return ok;
}
struct PauseReport {
    const char* reason="ok";
    DWORD error=0, tid=0, ip=0;
    unsigned paused=0, after_count=0;
};
bool pause(Threads& group,DWORD (&ids)[max_threads],unsigned count,
           uintptr_t start,uintptr_t end,PauseReport& result) noexcept {
    // Acquire all handles before suspending any thread. Do not log or allocate
    // application heap memory while other threads are suspended.
    for(unsigned i=0;i<count;++i){
        HANDLE h=OpenThread(THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_QUERY_INFORMATION,
            FALSE,ids[i]);
        if(!h){result.reason="thread_open_failed";result.error=GetLastError();result.tid=ids[i];return false;}
        auto& x=group.t[group.count++];x.id=ids[i];x.h=h;
        if(GetProcessIdOfThread(h)!=GetCurrentProcessId()){result.reason="thread_owner_changed";result.tid=x.id;return false;}
    }
    for(unsigned i=0;i<group.count;++i){
        auto& x=group.t[i];
        if(SuspendThread(x.h)==DWORD(-1)){result.reason="thread_suspend_failed";result.error=GetLastError();result.tid=x.id;return false;}
        x.paused=true;++result.paused;
        CONTEXT ctx{};ctx.ContextFlags=CONTEXT_CONTROL;
        if(!GetThreadContext(x.h,&ctx)){result.reason="thread_context_failed";result.error=GetLastError();result.tid=x.id;return false;}
        // Reject any currently executing instruction in the audited function.
        if(ctx.Eip>=start && ctx.Eip<end){result.reason="thread_inside_adddecal";result.tid=x.id;result.ip=ctx.Eip;return false;}
    }
    // Catch observed thread creation/exit during suspension. This is a
    // best-effort experimental startup transaction, not a guarantee against
    // external thread creation after this snapshot.
    DWORD after[max_threads]{};unsigned n=0;
    if(!collect(after,n)){result.reason="thread_resnapshot_failed";result.after_count=n;return false;}
    result.after_count=n;
    if(n!=count){result.reason="thread_count_changed";return false;}
    for(unsigned i=0;i<n;++i){
        bool present=false;
        for(unsigned j=0;j<count;++j) if(after[i]==ids[j]){present=true;break;}
        if(!present){result.reason="thread_set_changed";result.tid=after[i];return false;}
    }
    return true;
}
void __fastcall wrapped(void* self,void*,std::uint32_t a,std::uint32_t b,
    std::uint32_t c,std::uint32_t d,std::uint32_t e,std::uint32_t f,std::uint32_t g,
    std::uint32_t h,std::uint32_t i,std::uint32_t j,std::uint32_t k){
    const auto clone=reinterpret_cast<Clone>(InterlockedCompareExchangePointer(&target,nullptr,nullptr));
    // target is published before entry is modified and is never removed after
    // successful install. There is no normal path with a null target.
    if(!clone) return;
    const Args args{{a,b,c,d,e,f,g,h,i,j,k}};
    Scratch scratch;
    invoke(clone,self,args,scratch);
    if(!scratch.used) return;
    const unsigned route=static_cast<unsigned>(scratch.route);
    const LONG hit=InterlockedIncrement(&route_hits[route]);
    // Large allocations have an independent quota; ordinary heap allocations
    // cannot consume the diagnostic budget for EKU-class models.
    const LONG large_hit=scratch.bytes>small_bytes?InterlockedIncrement(&large_hits):0;
    if(hit<=4 || (large_hit>0 && large_hit<=8) || !scratch.cleanup_ok){
        char line[256]{};
        sprintf_s(line,"decal_fix event=allocation route=%s vertices=%ld bytes=%lu hit=%ld large_hit=%ld cleanup=%s",
            scratch.route==Route::heap?"heap":scratch.route==Route::native?"native":"skip",
            static_cast<long>(scratch.count),static_cast<unsigned long>(scratch.bytes),hit,large_hit,
            scratch.cleanup_ok?"ok":"failed");
        caf_studio::logDiagnostic(line);
    }
}
}
StabilityReport observe_startup_threads() noexcept {
    static_assert(max_threads==stability_capacity);
    StabilityTracker tracker;
    const auto start=GetTickCount64();
    for(;;){
        DWORD ids[max_threads]{};unsigned n=0;
        if(!collect(ids,n)){
            return {false,"snapshot_failed",tracker.samples,tracker.changes,n,GetTickCount64()-start};
        }
        std::uint32_t sampled[max_threads]{};
        for(unsigned i=0;i<n;++i) sampled[i]=ids[i];
        const auto now=GetTickCount64(), elapsed=now-start;
        if(elapsed>=stability_budget_ms)
            return {false,"timeout",tracker.samples,tracker.changes,n,elapsed};
        if(tracker.observe(sampled,n,now))
            return {true,"stable",tracker.samples,tracker.changes,n,elapsed};
        const auto remaining=stability_budget_ms-elapsed;
        Sleep(static_cast<DWORD>(remaining<stability_interval_ms?remaining:stability_interval_ms));
    }
}
InstallReport install_entry(unsigned char* entry,const Original& expected,Clone clone) noexcept {
    const auto address=reinterpret_cast<uintptr_t>(entry);
    if(!entry || !clone || (address&7u) || address>UINTPTR_MAX-expected.size())
        return {InstallResult::rejected,"invalid_entry",0};
    if(InterlockedCompareExchangePointer(&target,reinterpret_cast<void*>(clone),nullptr))
        return {InstallResult::rejected,"already_published",0};
    // Retain the published clone for process lifetime on all exit paths.
    // An uncertain flush/rollback must not leave a dangling executable target.
    auto reject=[&](const char* reason,unsigned n) noexcept {
        // Rejections are confirmed not to own the entry; clear target to
        // allow synthetic retry tests. Clone memory remains resident anyway.
        InterlockedExchangePointer(&target,nullptr);
        return InstallReport{InstallResult::rejected,reason,n};
    };
    unsigned char patch[8]{};
    memcpy(patch,expected.data(),8);
    relative(patch,0xe9,static_cast<std::uint32_t>(address),
        static_cast<std::uint32_t>(reinterpret_cast<uintptr_t>(&wrapped)));
    patch[5]=0x90; // replace two complete instructions; keep bytes 6 and 7
    LONG64 old_word=0,new_word=0;
    memcpy(&old_word,expected.data(),8);memcpy(&new_word,patch,8);
    DWORD ids[max_threads]{};unsigned n=0;
    if(!collect(ids,n)) return reject("thread_snapshot_failed",n);
    // Change permissions before quiescence, restore them on every exit.
    DWORD old_prot=0;
    if(!VirtualProtect(entry,8,PAGE_EXECUTE_READWRITE,&old_prot))
        return reject("entry_protect_failed",n);
    Threads threads;
    bool applied=false,warning=false;
    const char* reason="threads_not_quiescent";
    PauseReport report;
    if(pause(threads,ids,n,address,address+expected.size(),report)){
        if(memcmp(entry,expected.data(),expected.size())!=0) reason="entry_body_changed";
        else {
            const auto found=InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(entry),
                new_word,old_word);
            if(found!=old_word) reason="entry_compare_exchange_failed";
            else {
                applied=true;reason="installed";
                if(!FlushInstructionCache(GetCurrentProcess(),entry,8)){
                    // Roll back only if we still own the entry; retain clone
                    // whenever ownership or instruction visibility is uncertain.
                    if(InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(entry),
                         old_word,new_word)==new_word &&
                         FlushInstructionCache(GetCurrentProcess(),entry,8)){
                        applied=false;reason="flush_failed_rolled_back";
                    } else {warning=true;reason="flush_or_rollback_uncertain";}
                }
            }
        }
    } else {reason=report.reason;}
    DWORD ignored=0;
    if(!VirtualProtect(entry,8,old_prot,&ignored)){
        warning=true;reason="protection_restore_failed";
    }
    if(!threads.resume()){warning=true;reason="thread_resume_failed";}
    // No formatting, logging or application-heap work inside the suspension window.
    if(strcmp(report.reason,"ok")!=0){
        char line[256]{};
        sprintf_s(line,"decal_fix event=quiescence_rejected phase=%s win32=%lu tid=%lu ip=0x%lx paused=%u before=%u after=%u",
            report.reason,report.error,report.tid,report.ip,report.paused,n,report.after_count);
        caf_studio::logDiagnostic(line,true);
    }
    if(!applied) {
        if(warning) {
            // Even when the entry was not changed, don't silently label
            // a failed protection restore or resume as a clean rejection.
            auto result=reject(reason,n);
            return result;
        }
        return reject(reason,n);
    }
    return {warning?InstallResult::installed_warning:InstallResult::installed,reason,n};
}
#ifdef CAF_DECAL_ENTRY_TEST
void* test_wrapper() noexcept {return reinterpret_cast<void*>(&wrapped);}
#endif
}
