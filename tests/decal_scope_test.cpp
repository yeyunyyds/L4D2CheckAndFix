#include "decal_scope.hpp"
#include <vector>
#include <cassert>
#include <cstdio>
using namespace caf_decal;
namespace {
bool executable(std::uint32_t dest,void*) noexcept {return dest==0x783b4a10 || dest==0x783b1730 || dest==0x783b17b0;}
}
int main(){
    const std::uint32_t text=0x1000,base=0x7ab00000;
    std::vector<std::uint8_t> disk(0x70000,0x90);
    constexpr std::uint32_t addresses[]={0x63080,0x647a0,0x64a60};
    constexpr std::uint32_t targets[]={0x783b4a10,0x783b1730,0x783b17b0};
    for(unsigned i=0;i<3;++i){
        const auto off=addresses[i]-text;
        disk[off]=0x55;disk[off+1]=0x8b;disk[off+2]=0xec;
    }
    disk[addresses[0]-text+3]=0x51;disk[addresses[0]-text+4]=0xa1;
    disk[addresses[1]-text+3]=0x83;disk[addresses[1]-text+4]=0xec;
    disk[addresses[2]-text+3]=0x83;disk[addresses[2]-text+4]=0xec;
    auto live=disk;
    for(unsigned i=0;i<3;++i) relative(live.data()+addresses[i]-text,0xe9,base+addresses[i],targets[i]);
    auto verify=[&](){return audit_scope(disk.data(),live.data(),text,static_cast<std::uint32_t>(live.size()),base,executable);};
    auto result=verify();
    assert(result.ok && result.detours==3 && result.changed==13);
    live[begin_rva-text+100]^=1;assert(!verify().ok);live[begin_rva-text+100]^=1;
    live[calls[0].target-text]^=1;assert(!verify().ok);live[calls[0].target-text]^=1;
    live[0x60000-text]^=1;assert(!verify().ok);live[0x60000-text]^=1;
    live[addresses[0]-text+1]^=1;assert(!verify().ok);live[addresses[0]-text+1]^=1;
    assert(verify().ok);
    assert(protected_rva(begin_rva) && protected_rva(site_rva) && protected_rva(calls[0].target));
    for(auto a:addresses) assert(!protected_rva(a));
    std::puts("scoped entry and direct-call validation, external detour policy passed");
}
