#pragma once
#include <cstdint>
#include <cstring>

namespace weapon_hull {
constexpr std::uint32_t sentinel=0xffffu;
constexpr std::uint32_t poison=0x7fc00000u;
inline std::uint32_t bits(const void* p) noexcept {
    std::uint32_t v; std::memcpy(&v,p,4); return v;
}
inline bool bounded(const void* p,std::uint32_t max) noexcept {
    return (bits(p)&0x7fffffffu)<=max;
}
// Deliberately broad sanity bounds, NOT world-coordinate enforcement.
// Rotation coefficient <=8, translation <=1e6 Source units.
inline bool matrix(const void* p) noexcept {
    auto b=static_cast<const unsigned char*>(p);
    for(unsigned row=0;row<3;++row) {
        bool nonzero=false;
        for(unsigned col=0;col<3;++col) {
            const auto v=bits(b+4*(row*4+col))&0x7fffffffu;
            if(v>0x41000000u) return false;
            if(v>=0x3dcccccdu) nonzero=true;
        }
        if(!nonzero || !bounded(b+4*(row*4+3),0x49742400u)) return false;
    }
    return true;
}
inline bool angles(const void* p) noexcept {
    auto b=static_cast<const unsigned char*>(p);
    for(unsigned i=0;i<3;++i) if(!bounded(b+4*i,0x45610000u)) return false; // 3600 degrees
    return true;
}
enum class ListState : unsigned { normal, empty, inconsistent };
inline ListState list(unsigned count,unsigned first,unsigned first_long,unsigned capacity,bool table) noexcept {
    if(!count) return first==sentinel && first_long==sentinel ? ListState::empty : ListState::inconsistent;
    if(count>capacity || first>=capacity || !table) return ListState::inconsistent;
    return ListState::normal;
}
}
