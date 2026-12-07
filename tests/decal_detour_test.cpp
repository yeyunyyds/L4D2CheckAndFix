#include "decal_detour.hpp"
#include <cassert>
#include <cstdio>
using namespace caf_decal;
int main(){
    constexpr std::uint32_t base=0x7ab00000;
    const std::uint8_t a0[5]={0x55,0x8b,0xec,0x51,0xa1};
    const std::uint8_t b0[5]={0xe9,0x8b,0x19,0x85,0xfd};
    const std::uint8_t a1[5]={0x55,0x8b,0xec,0x83,0xec};
    const std::uint8_t b1[5]={0xe9,0x8b,0xcf,0x84,0xfd};
    const std::uint8_t b2[5]={0xe9,0x4b,0xcd,0x84,0xfd};
    ObservedDetour d{};
    assert(decode_observed_detour(base,0x63080,a0,b0,d));
    assert(d.destination==0x783b4a10 && d.changed_bytes==4);
    assert(decode_observed_detour(base,0x647a0,a1,b1,d));
    assert(d.destination==0x783b1730 && d.changed_bytes==4);
    assert(decode_observed_detour(base,0x64a60,a1,b2,d));
    assert(d.destination==0x783b17b0 && d.changed_bytes==5);
    std::uint8_t bad0[5]={0x90,0x8b,0xec,0x83,0xec};
    assert(!decode_observed_detour(base,0x63080,bad0,b0,d));
    assert(!decode_observed_detour(base,0x63080,a0,a0,d));
    std::puts("read-only x86 detour reconstruction and rejection tests passed");
}
