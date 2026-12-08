#include "decal_clone.hpp"
#include <cassert>
#include <cstdio>
using namespace caf_decal;
int main() {
    // Synthetic fixture checks the builder; not a substitute for a real DLL.
    Original in{};
    const unsigned char prefix[]={0x55,0x8b,0xec,0x83,0xec,0x74,0xa1,0x70};
    std::memcpy(in.data(),prefix,sizeof(prefix));
    constexpr std::uint32_t module=0x12270000, clone=0x70000000, helper=0x60001000;
    for(auto c:calls) relative(in.data()+c.site-begin_rva,0xe8,module+c.site,module+c.target);
    std::memcpy(in.data()+site_rva-begin_rva,window,sizeof(window));
    in[0x8919-begin_rva]=0xc2; in[0x891a-begin_rva]=0x2c;
    Code out{};
    assert(build_clone(in,module,clone,helper,out));
    for(auto c:calls) if(c.site!=0x859a)
        assert(dest(out.data()+c.site-begin_rva,clone+c.site-begin_rva)==module+c.target);
    assert(dest(out.data()+site_rva-begin_rva,clone+site_rva-begin_rva)==clone+original_size);
    assert(out[0x891a-begin_rva]==0x30);
    const auto* s=out.data()+original_size;
    const auto sb=clone+original_size;
    assert(s[9]==0xe8 && dest(s+9,sb+9)==helper);
    assert(s[19]==0x74 && s[20]==45); // skip -> stub +66
    assert(s[24]==0x74 && s[25]==11); // native -> stub +37
    assert(s[32]==0xe9 && dest(s+32,sb+32)==clone+cont_rva-begin_rva);
    assert(s[50]==0xe8 && dest(s+50,sb+50)==module+probe_rva);
    assert(s[61]==0xe9 && dest(s+61,sb+61)==clone+cont_rva-begin_rva);
    assert(s[66]==0xe9 && dest(s+66,sb+66)==clone+clean_rva-begin_rva);
    // Reject modified input; never publish partially constructed output.
    auto previous=out;
    in[site_rva-begin_rva]^=1;
    assert(!build_clone(in,module,clone,helper,out) && out==previous);
    std::puts("clone builder synthetic tests passed");
}
