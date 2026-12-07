#pragma once
#include <array>
#include <cstdint>
#include <cstddef>
#include <algorithm>

namespace caf_decal {
// Read-only sampling policy. Equal sampled sets do not prove quiescence.
constexpr unsigned stability_capacity=256;
constexpr std::uint64_t stability_interval_ms=100;
constexpr std::uint64_t stability_window_ms=400;
constexpr std::uint64_t stability_budget_ms=1500;
constexpr unsigned stability_min_samples=5;

struct StabilityTracker {
    std::array<std::uint32_t,stability_capacity> previous{};
    unsigned previous_count=0, consecutive=0, samples=0, changes=0;
    std::uint64_t since=0;
    bool have_previous=false;

    // Input order is irrelevant. Empty sets are allowed (single-thread process).
    bool observe(const std::uint32_t* ids,unsigned count,std::uint64_t now) noexcept {
        if(count>stability_capacity || (!ids && count)){
            have_previous=false;consecutive=0;return false;
        }
        std::array<std::uint32_t,stability_capacity> sorted{};
        if(count) std::copy_n(ids,count,sorted.begin());
        std::sort(sorted.begin(),sorted.begin()+count);
        if(std::adjacent_find(sorted.begin(),sorted.begin()+count)!=sorted.begin()+count){
            have_previous=false;consecutive=0;return false;
        }
        ++samples;
        const bool same=have_previous && previous_count==count &&
            std::equal(sorted.begin(),sorted.begin()+count,previous.begin());
        if(!same || now<since){
            if(have_previous) ++changes;
            previous=sorted;previous_count=count;since=now;consecutive=1;
            have_previous=true;
        } else {
            ++consecutive;
        }
        return consecutive>=stability_min_samples && now-since>=stability_window_ms;
    }
};
}
