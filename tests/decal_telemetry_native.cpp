#include "decal_telemetry.hpp"
#include <windows.h>
#include <cassert>
#include <cstdio>
using namespace caf_decal;
namespace {
DWORD WINAPI worker(void* arg) {
    auto* t=static_cast<Telemetry*>(arg);
    Scratch s;s.used=true;s.route=Route::native;s.count=0;s.bytes=0;
    for(unsigned i=0;i<4096;++i)t->observe(s);
    return 0;
}
}
int main() {
    static_assert(peak_tier(0)==0 && peak_tier(2095120)==3);
    Telemetry t;
    Scratch unused;
    assert(t.observe(unused).events&event_first_bypass);
    Scratch zero;zero.used=true;zero.route=Route::native;zero.count=0;
    for(unsigned i=0;i<summary_interval-2;++i)t.observe(zero);
    assert(t.observe(zero).events&event_periodic);
    Scratch small;small.used=true;small.route=Route::native;small.count=42;small.bytes=512;
    assert(t.observe(small).events&event_first_nonzero);
    assert(!(t.observe(small).events&event_first_nonzero));
    Scratch large;large.used=true;large.route=Route::heap;large.count=174593;large.bytes=2095120;
    const auto first=t.observe(large);
    assert(first.events&event_first_heap);
    assert(first.events&event_first_large);
    assert(first.events&event_peak_tier);
    assert(!(t.observe(large).events&(event_first_heap|event_first_large|event_peak_tier)));
    Scratch invalid;invalid.used=true;invalid.route=Route::skip;invalid.count=-1;
    assert(t.observe(invalid).events&event_first_skip);
    invalid.cleanup_ok=false;
    assert(t.observe(invalid).events&event_cleanup_failure);
    assert(t.observe(invalid).events&event_cleanup_failure); // second is power of two
    assert(!(t.observe(invalid).events&event_cleanup_failure));
    auto s=t.snapshot();
    assert(s.bypass==1 && s.nonzero==4 && s.peak_vertices==174593 &&
           s.peak_bytes==2095120 && s.large==2 && s.large_heap==2 &&
           s.cleanup_failures==3 && s.skip==4);
    HANDLE threads[2]={CreateThread(nullptr,0,worker,&t,0,nullptr),
                       CreateThread(nullptr,0,worker,&t,0,nullptr)};
    assert(threads[0] && threads[1]);
    assert(WaitForMultipleObjects(2,threads,TRUE,INFINITE)==WAIT_OBJECT_0);
    for(auto h:threads)CloseHandle(h);
    const auto final=t.snapshot();
    assert(final.calls==s.calls+8192 && final.native==s.native+8192 &&
           final.zero_vertices==s.zero_vertices+8192 &&
           final.completed==final.native+final.heap+final.skip);
    std::puts("allocation-free concurrent telemetry, first events, tiers and summaries passed");
}
