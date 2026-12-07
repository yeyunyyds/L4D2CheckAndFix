#pragma once
// Read-only classification of observed x86 E9 detours. A recognized detour
// is NEVER evidence of permission to patch or of dependency compatibility.
#include "decal_clone.hpp"
#include <array>
#include <cstdint>
#include <cstring>
namespace caf_decal {
struct ObservedDetour {
    std::uint32_t source_rva=0, destination=0;
    unsigned changed_bytes=0;
    std::array<std::uint8_t,5> expected{}, actual{};
};
inline bool decode_observed_detour(std::uint32_t module_base,std::uint32_t source_rva,
    const std::uint8_t (&before)[5],const std::uint8_t (&after)[5],
    ObservedDetour& out) noexcept {
    // Only accept the exact known compiler function prologue and a new E9
    // opcode. This is a conservative observation heuristic, not an installer.
    if(before[0]!=0x55 || before[1]!=0x8b || before[2]!=0xec ||
       after[0]!=0xe9 || module_base==0) return false;
    out={};out.source_rva=source_rva;
    // x86 relative addresses are computed in 32-bit modular arithmetic.
    out.destination=module_base+source_rva+5u+read32(after+1);
    for(unsigned i=0;i<5;++i) {
        out.expected[i]=before[i];out.actual[i]=after[i];
        out.changed_bytes+=(before[i]!=after[i]);
    }
    return out.changed_bytes>0;
}
}
