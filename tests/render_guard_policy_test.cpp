#include "../src/modules/render_guard_policy.hpp"
#include <cassert>
using namespace caf_render;
int main() {
    for (unsigned mask=0; mask<8; ++mask) {
        Options o{};
        o.flexVertex = (mask&1)!=0;
        o.decalVertex = (mask&2)!=0;
        o.displacementShadow = (mask&4)!=0;
        const auto f = [&](Decision d){return o.flexVertex ? d : Decision::native;};
        const auto d = [&](Decision v){return o.decalVertex ? v : Decision::native;};
        assert(flex(o,9999,10000,false)==f(Decision::allocate));
        assert(flex(o,10000,10000,true)==f(Decision::reuse));
        assert(flex(o,10000,10000,false)==f(Decision::cancel));
        assert(flex(o,10001,10000,true)==f(Decision::cancel));
        assert(flex(o,0,0,true)==f(Decision::cancel));
        assert(decal(o,65534,65535,true)==d(Decision::reuse));
        assert(decal(o,65535,65536,true)==d(Decision::cancel));
        assert(decal(o,7,7,true)==d(Decision::cancel));
        assert(decal(o,0,1,false)==d(Decision::cancel));
        for(unsigned n=0;n<=32;++n) {
            unsigned calls=0, next=0;
            shadow(o,n,[&]{++calls;},[&](unsigned i){assert(i==next);++next;});
            bool serial=o.displacementShadow && n>=2;
            assert(calls==(serial?0u:1u) && next==(serial?n:0u));
        }
    }
}
