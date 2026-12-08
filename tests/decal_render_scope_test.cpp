#include "decal_render_scope.hpp"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
using namespace caf_decal;
int main() {
    constexpr std::uint32_t module=0x10000000,text_rva=0x1000;
    std::vector<std::uint8_t> disk(0x6000,0x90),live=disk;
    auto* body=disk.data()+render_begin_rva-text_rva;
    const std::uint8_t prefix[]={0x55,0x8b,0xec,0x83,0xec,0x10};
    std::memcpy(body,prefix,sizeof(prefix));
    const std::uint8_t site[]={0x0f,0xb7,0x4b,0x36,0x0f,0xb7,0x43,0x34};
    std::memcpy(body+render_site_rva-render_begin_rva,site,sizeof(site));
    render_write32(body+render_abs_rva-render_begin_rva,
                   module+render_abs_target);
    for(const auto& c:render_calls) {
        render_put_rel(body+c.site-render_begin_rva,0xe8,
                       module+c.site,module+c.target);
    }
    body[0x51f5-render_begin_rva]=0xc2;
    body[0x51f6-render_begin_rva]=0x0c;
    body[0x51f7-render_begin_rva]=0;
    live=disk;
    auto inspect=[&](){
        return audit_render_scope(disk.data(),live.data(),
                                  text_rva,static_cast<std::uint32_t>(live.size()),
                                  module);
    };
    assert(inspect().verified);
    live[render_site_rva-text_rva]^=1;
    assert(!inspect().verified &&
           std::strcmp(inspect().reason,"function_changed")==0);
    live=disk;
    live[0x13f0-text_rva]^=1; // separate SetupComputation callee
    assert(!inspect().verified &&
           std::strcmp(inspect().reason,"callee_changed")==0);
    live=disk;
    live[0x1234-text_rva]^=1; // out of guarded body/target ranges
    assert(inspect().verified);
    live=disk;
    disk[0x50b5-text_rva]=0x90; // both images altered: clone contract rejects
    live=disk;
    assert(!inspect().verified &&
           std::strcmp(inspect().reason,"clone_instruction_contract_failed")==0);
    assert(!audit_render_scope(disk.data(),live.data(),text_rva,0x100,module).verified);
    assert(!audit_render_scope(nullptr,live.data(),text_rva,
                  static_cast<std::uint32_t>(live.size()),module).verified);
    std::puts("Strict read-only render scope: full function, calls, identity and mismatches passed");
}
