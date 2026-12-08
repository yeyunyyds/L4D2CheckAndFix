#pragma once
// Read-only difference classification, not a compatibility authorization.
// This file intentionally does not depend on the game or Windows headers.
#include "decal_clone.hpp"
#include <array>
#include <cstdint>
#include <cstddef>

namespace caf_decal {
constexpr std::size_t max_diff_ranges=64, sample_diff_bytes=16;
enum DiffKind : unsigned {
    outside_cloned_body=0,
    in_cloned_body=1u,
    in_entry_window=2u,
    in_allocation_window=4u,
    in_rel32_call_site=8u,
    near_direct_call_target=16u
};
constexpr bool overlaps(std::uint32_t a,std::uint32_t aSize,
                        std::uint32_t b,std::uint32_t bSize) noexcept {
    return static_cast<std::uint64_t>(a)<static_cast<std::uint64_t>(b)+bSize &&
           static_cast<std::uint64_t>(b)<static_cast<std::uint64_t>(a)+aSize;
}
inline unsigned classify_diff_byte(std::uint32_t rva) noexcept {
    unsigned kind=outside_cloned_body;
    if(overlaps(rva,1,begin_rva,static_cast<std::uint32_t>(original_size))) kind|=in_cloned_body;
    if(overlaps(rva,1,begin_rva,8)) kind|=in_entry_window;
    if(overlaps(rva,1,site_rva,cont_rva-site_rva)) kind|=in_allocation_window;
    for(const auto& call:calls){
        if(overlaps(rva,1,call.site,5)) kind|=in_rel32_call_site;
        // Proximity is not proof that a change affects (or does not affect)
        // the complete transitive call graph or indirect branches.
        if(overlaps(rva,1,call.target,16)) kind|=near_direct_call_target;
    }
    return kind;
}
struct DiffRange {
    std::uint32_t first_rva=0;
    std::uint32_t length=0;
    unsigned kind=0;
    std::uint8_t sample_size=0;
    std::array<std::uint8_t,sample_diff_bytes> expected{},actual{};
};
struct DiffReport {
    std::array<DiffRange,max_diff_ranges> ranges{};
    std::uint32_t total_bytes=0,total_ranges=0;
    std::uint32_t stored_ranges=0;
    std::uint32_t clone_bytes=0,entry_bytes=0,allocation_bytes=0,callsite_bytes=0,near_target_bytes=0;
    bool open=false;
    std::uint32_t last_changed_rva=0;
    bool truncated() const noexcept {return stored_ranges<total_ranges;}
    void feed(std::uint32_t base,const std::uint8_t* expected,const std::uint8_t* actual,
              std::size_t size) noexcept {
        if(!expected || !actual) return;
        for(std::size_t i=0;i<size;++i){
            const auto rva=base+static_cast<std::uint32_t>(i);
            if(expected[i]==actual[i]){open=false;continue;}
            ++total_bytes;
            const unsigned kind=classify_diff_byte(rva);
            if(kind&in_cloned_body) ++clone_bytes;
            if(kind&in_entry_window) ++entry_bytes;
            if(kind&in_allocation_window) ++allocation_bytes;
            if(kind&in_rel32_call_site) ++callsite_bytes;
            if(kind&near_direct_call_target) ++near_target_bytes;
            if(!open || rva!=last_changed_rva+1u){
                ++total_ranges;
                open=true;
                if(stored_ranges<max_diff_ranges){
                    ranges[stored_ranges]=DiffRange{};
                    ranges[stored_ranges].first_rva=rva;
                    ++stored_ranges;
                }
            }
            last_changed_rva=rva;
            // A previous run may have been truncated; keep summary counters.
            if(total_ranges<=max_diff_ranges){
                auto& range=ranges[total_ranges-1];
                ++range.length;range.kind|=kind;
                if(range.sample_size<sample_diff_bytes){
                    const auto n=range.sample_size++;
                    range.expected[n]=expected[i];range.actual[n]=actual[i];
                }
            }
        }
    }
};
}
