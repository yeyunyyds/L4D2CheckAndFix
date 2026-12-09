// SPDX-License-Identifier: MIT
#include "../src/modules/studio_lod_guard.hpp"
#include "../src/modules/studio_lod_policy.hpp"
#include <windows.h>
#include <cassert>
#include <cstdint>
#include <cstdio>

using namespace caf_studio_lod;

struct Fixture {
    unsigned calls = 0;
    int lastCount = 0;
    const void* lastInfo = nullptr;
    virtual void draw(const void* info, int count, const void*, void*) {
        ++calls;
        lastCount = count;
        lastInfo = info;
        SetLastError(0x1234);
    }
};

int main() {
    static_assert(sizeof(void*) == 4, "x86 fixture");
    Fixture fixture{};
    auto*** objectVptr = reinterpret_cast<void***>(&fixture);
    void** originalTable = *objectVptr;
    auto** privateTable = static_cast<void**>(
        VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    assert(privateTable);
    privateTable[0] = originalTable[0];
    DWORD previous = 0;
    assert(VirtualProtect(privateTable, 4096, PAGE_READONLY, &previous));
    *objectVptr = privateTable;

    const auto original = reinterpret_cast<studio_lod_guard::DrawModel>(originalTable[0]);
    assert(studio_lod_guard::testInstallSlot(privateTable, original));
    assert(!studio_lod_guard::testInstallSlot(privateTable, original));

    const auto call = [&](const void* info, int count) {
        const auto target = reinterpret_cast<studio_lod_guard::DrawModel>(privateTable[0]);
        target(&fixture, info, count, nullptr, nullptr);
    };

    HardwarePrefix hw{0, 1, 0x1234};
    DrawInfoPrefix info{};
    info.hardwareData = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&hw));
    info.lod = 0;
    call(&info, 12);
    assert(fixture.calls == 1 && fixture.lastCount == 12 && fixture.lastInfo == &info);
    assert(GetLastError() == 0x1234);

    hw.lods = 0;
    SetLastError(0x5678);
    call(&info, 12);
    assert(fixture.calls == 1 && GetLastError() == 0x5678);

    hw.lods = 0x1234;
    hw.numLods = 0;
    call(&info, 2);
    assert(fixture.calls == 1);

    hw.numLods = 2;
    hw.rootLod = 2;
    call(&info, 3);
    assert(fixture.calls == 1);

    hw.rootLod = 0;
    info.lod = 2;
    call(&info, 1);
    assert(fixture.calls == 1);

    info.lod = 0;
    info.hardwareData = 0;
    call(&info, 1);
    assert(fixture.calls == 1);

    info.hardwareData = 1;
    SetLastError(0x2468);
    call(&info, 1);
    assert(fixture.calls == 1 && GetLastError() == 0x2468);

    info.hardwareData = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&hw));
    call(reinterpret_cast<const void*>(1), 1);
    assert(fixture.calls == 1);

    hw.numLods = 1;
    for (unsigned i = 0; i < 1000; ++i) call(&info, 1);
    assert(fixture.calls == 1001);

    *objectVptr = originalTable;
    assert(VirtualFree(privateTable, 0, MEM_RELEASE));
    std::puts("StudioLODGuard x86 forwarding, invalid-state skip, and slot ownership passed");
}
