#include "../src/modules/studio_lod_policy.hpp"
#include <cassert>
using namespace caf_studio_lod;
int main() {
    DrawInfoPrefix info {};
    HardwarePrefix hw {0, 1, 0x123456};
    info.hardwareData = 0x1000;
    assert(classify(true, true, info, hw) == Reason::Ok);
    assert(classify(false, true, info, hw) == Reason::UnreadableInfo);
    info.hardwareData = 0;
    assert(classify(true, true, info, hw) == Reason::MissingHardware);
    info.hardwareData = 0x1000;
    assert(classify(true, false, info, hw) == Reason::UnreadableHardware);
    hw.lods = 0;
    assert(classify(true, true, info, hw) == Reason::MissingLods);
    hw.lods = 0x123456;
    hw.numLods = 0;
    assert(classify(true, true, info, hw) == Reason::BadLodCount);
    hw.numLods = 33;
    assert(classify(true, true, info, hw) == Reason::BadLodCount);
    hw.numLods = 3;
    hw.rootLod = 3;
    assert(classify(true, true, info, hw) == Reason::BadRootLod);
    hw.rootLod = 1;
    info.lod = 3;
    assert(classify(true, true, info, hw) == Reason::BadRequestedLod);
    info.lod = 0;
    assert(classify(true, true, info, hw) == Reason::Ok); // engine clamps to root LOD
    info.lod = 2;
    assert(classify(true, true, info, hw) == Reason::Ok);
}
