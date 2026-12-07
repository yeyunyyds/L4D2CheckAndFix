#pragma once
// Research-only builder. Input MUST already have passed complete disk SHA,
// PE and ASLR-adjusted live-code verification. No patch/install operations.
#include <array>
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <initializer_list>
namespace caf_decal {
constexpr std::uint32_t begin_rva=0x83e0, end_rva=0x891c, site_rva=0x858b,
    cont_rva=0x85a5, clean_rva=0x88f5, probe_rva=0x6ea00;
constexpr std::size_t original_size=end_rva-begin_rva, stub_size=71;
using Original=std::array<std::uint8_t,original_size>;
using Code=std::array<std::uint8_t,original_size+stub_size>;
struct Call { std::uint32_t site, target; };
constexpr Call calls[] = {
    {0x8437,0x2020},{0x8449,0x3210},{0x84ab,0x2180},{0x8538,0x34e0},
    {0x8571,0x6ea00},{0x8586,0x3540},{0x859a,0x6ea00},{0x85ad,0x4a00},
    {0x8603,0x7540},{0x862e,0x7540},{0x8656,0x8330},{0x8695,0x7540},
    {0x86ec,0x8330},{0x8759,0x1fd0},{0x876a,0x8200},{0x87c2,0x45e0},
    {0x87e4,0x71a0},{0x882d,0x4770},{0x884f,0x7230},{0x88c8,0x6c70},
    {0x88dc,0x72c0},{0x8911,0x6e9c1}
};
constexpr std::uint8_t window[] = {
    0x8b,0xd8,0x8d,0x04,0x5b,0x8d,0x04,0x85,0x0f,0,0,0,0x83,0xe0,0xf0,
    0xe8,0x61,0x64,0x06,0,0x8b,0x4d,0xf0,0x89,0x65,0xb0
};
static_assert(sizeof(window)==cont_rva-site_rva);
inline std::uint32_t read32(const std::uint8_t* p) noexcept {
    std::uint32_t n; std::memcpy(&n,p,4); return n;
}
inline void put32(std::uint8_t* p,std::uint32_t n) noexcept { std::memcpy(p,&n,4); }
inline std::uint32_t dest(const std::uint8_t* p,std::uint32_t ip) noexcept {
    return ip+5u+read32(p+1);
}
inline void relative(std::uint8_t* p,std::uint8_t op,std::uint32_t ip,std::uint32_t to) noexcept {
    p[0]=op; put32(p+1,to-ip-5u);
}
inline bool build_clone(const Original& in, std::uint32_t module, std::uint32_t clone,
                        std::uint32_t helper, Code& output) noexcept {
    if (!module || !clone || !helper || clone > UINT32_MAX-output.size()
        || module > UINT32_MAX-end_rva || module > UINT32_MAX-probe_rva) return false;
    constexpr std::uint8_t prefix[]={0x55,0x8b,0xec,0x83,0xec,0x74,0xa1,0x70};
    if (std::memcmp(in.data(),prefix,sizeof(prefix)) ||
        std::memcmp(in.data()+site_rva-begin_rva,window,sizeof(window)) ||
        in[0x8919-begin_rva]!=0xc2 || in[0x891a-begin_rva]!=0x2c ||
        in[0x891b-begin_rva]!=0) return false;
    for (auto c:calls) {
        const auto* p=in.data()+c.site-begin_rva;
        if (*p!=0xe8 || dest(p,module+c.site)!=module+c.target) return false;
    }
    Code code{};
    std::memcpy(code.data(),in.data(),in.size());
    for (auto c:calls) {
        if (c.site==0x859a) continue;
        const auto off=c.site-begin_rva;
        relative(code.data()+off,0xe8,clone+off,module+c.target);
    }
    const auto site=site_rva-begin_rva;
    std::memset(code.data()+site,0x90,sizeof(window));
    relative(code.data()+site,0xe9,clone+site,clone+original_size);
    code[0x891a-begin_rva]=0x30;
    std::size_t at=original_size;
    auto emit=[&](std::initializer_list<std::uint8_t> bytes) {
        for (auto b:bytes) code[at++]=b;
    };
    auto rel=[&](std::uint8_t op,std::uint32_t target) {
        relative(code.data()+at,op,clone+static_cast<std::uint32_t>(at),target); at+=5;
    };
    emit({0x8b,0xd8,0x8b,0xc4,0x50,0x53,0xff,0x75,0x34});
    rel(0xe8,helper);
    emit({0x83,0xc4,0x0c,0x85,0xc0});
    const auto skip=at; emit({0x74,0});
    emit({0x83,0xf8,0x01});
    const auto native=at; emit({0x74,0});
    emit({0x89,0x45,0xb0,0x8b,0x4d,0xf0});
    rel(0xe9,clone+cont_rva-begin_rva);
    code[native+1]=static_cast<std::uint8_t>(at-native-2);
    emit({0x8d,0x04,0x5b,0x8d,0x04,0x85,0x0f,0,0,0,0x83,0xe0,0xf0});
    rel(0xe8,module+probe_rva);
    emit({0x8b,0x4d,0xf0,0x89,0x65,0xb0});
    rel(0xe9,clone+cont_rva-begin_rva);
    code[skip+1]=static_cast<std::uint8_t>(at-skip-2);
    rel(0xe9,clone+clean_rva-begin_rva);
    if (at!=code.size()) return false;
    output=code;
    return true;
}
}
