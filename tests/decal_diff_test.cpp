#include "decal_diff.hpp"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace caf_decal;
int main(){
    assert(classify_diff_byte(begin_rva)&in_entry_window);
    assert(classify_diff_byte(site_rva)&in_allocation_window);
    assert(classify_diff_byte(0x85ad)&in_rel32_call_site);
    assert(classify_diff_byte(0x6ea00)&near_direct_call_target);
    assert(classify_diff_byte(0x63080)==outside_cloned_body);
    std::vector<std::uint8_t> disk(4097,0x90),live=disk;
    // The observed first difference belongs outside the clone, but cannot
    // yet be approved as compatible with all transitive dependencies.
    const auto start=0x63080u;
    for(unsigned i=0;i<13;++i) live[i]=static_cast<std::uint8_t>(0xe9+i);
    live[4095]=0xcc;live[4096]=0xcc; // one range across chunk boundary
    DiffReport report;
    report.feed(start,disk.data(),live.data(),4096);
    report.feed(start+4096,disk.data()+4096,live.data()+4096,1);
    assert(report.total_bytes==15 && report.total_ranges==2);
    assert(report.ranges[0].first_rva==start && report.ranges[0].length==13);
    assert(report.ranges[0].expected[0]==0x90 && report.ranges[0].actual[0]==0xe9);
    assert(report.ranges[1].first_rva==start+4095 && report.ranges[1].length==2);
    assert(report.clone_bytes==0 && !report.truncated());
    // Mark entry, allocation, and direct-call target as potential dependencies.
    const std::uint8_t before[]={0x90,0x90,0x90}, after[]={0xeb,0x90,0xe9};
    DiffReport scoped;
    scoped.feed(begin_rva,before,after,3);
    scoped.feed(site_rva,before,after,3);
    scoped.feed(0x6ea00,before,after,3);
    assert(scoped.clone_bytes==2 && scoped.entry_bytes==2);
    assert(scoped.allocation_bytes==2 && scoped.near_target_bytes==2);
    assert(scoped.total_ranges==3);
    // Range budget is bounded even if an unexpected module is heavily patched.
    std::vector<std::uint8_t> a(140,0),b=a;
    for(unsigned i=0;i<a.size();i+=2)b[i]=1;
    DiffReport limited;limited.feed(start,a.data(),b.data(),a.size());
    assert(limited.total_ranges==70 && limited.stored_ranges==max_diff_ranges);
    assert(limited.truncated() && limited.total_bytes==70);
    std::puts("read-only diff range, flags, chunk continuity and truncation passed");
}
