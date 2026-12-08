#include "guard.hpp"
#include <cassert>
#include <cstdio>
std::uint32_t read32(const std::uint8_t* p) {
    std::uint32_t r=0; for(unsigned i=0;i<4;++i) r|=std::uint32_t(p[i])<<(8*i); return r;
}
int main() {
    for (std::uint32_t base: {0x10000000u,0x26830000u,0x70000000u}) {
        const std::uint32_t at=0x81000000,report=0x01234567;
        const auto p=caf::patch(base,at);
        assert(p[0]==4 && p[1]==0 && p[2]==0xe9 && p[7]==0x90);
        assert(base+caf::patch_rva+5+read32(p.data()+3)==at);
        const auto b=caf::stub(base,at,report);
        assert(b.size()==52);
        assert(b[0]==0x81 && b[1]==0xfe && read32(b.data()+2)==base+caf::manager_rva);
        assert(b[6]==0x75 && 8+b[7]==37);
        assert(b[8]==0x83 && b[9]==0x78 && b[10]==4 && b[11]==0);
        assert(b[12]==0x75 && 14+b[13]==37);
        assert(b[22]==0xe8 && at+27+read32(b.data()+23)==report);
        assert(b[32]==0xe9 && at+37+read32(b.data()+33)==base+caf::unlock_rva);
        assert(b[37]==0x66 && b[38]==0x83 && b[39]==0x38 && b[40]==0);
        assert(b[41]==0x0f && b[42]==0x84 && at+47+read32(b.data()+43)==base+caf::unlocked_rva);
        assert(b[47]==0xe9 && at+52+read32(b.data()+48)==base+caf::locked_rva);
    }
    const auto* at=caf::original.data()+caf::atomic_rva-caf::destroy_rva;
    const std::uint8_t expected[]{4,0,0x66,0x83,0x38,0,0x74,0x0b};
    assert(std::memcmp(at,expected,8)==0);
    std::puts("guard encoding and relocation tests passed");
}
