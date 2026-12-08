#include "core/runtime.hpp"
#include <cassert>
#include <cstdint>
int main() {
    using namespace caf_core;
    // Logging and flushing must preserve the caller's Win32 error state.
    SetLastError(ERROR_ACCESS_DENIED);
    flush();
    assert(GetLastError()==ERROR_ACCESS_DENIED);
    SetLastError(ERROR_INVALID_DATA);
    log("[CAF] synthetic core logger test\n");
    assert(GetLastError()==ERROR_INVALID_DATA);
    // The test executable uses a distinct section unlikely to exist in a user INI.
    assert(setting(L"CAF_Framework_Test_Missing_Section",L"Missing",true));
    assert(!setting(L"CAF_Framework_Test_Missing_Section",L"Missing",false));
    alignas(16) unsigned char storage[64]{};
    assert(reserve("bone",storage+8,8));
    assert(!reserve("weapon",storage+12,8));
    assert(reserve("weapon",storage+16,8));
    cancel("bone",storage+8);
    assert(reserve("studio",storage+8,8));
    commit("studio",storage+8);
    cancel("studio",storage+8);
    assert(!reserve("other",storage+8,8));
    cancel("weapon",storage+16);
    assert(reserve("ivp",storage+16,8));
    Module ready{"test_active",static_cast<LONG>(State::waiting)};
    assert(begin(ready));
    assert(!begin(ready));
    finish(ready,true,"synthetic");
    assert(state(ready)==State::active);
    Module rejected{"test_reject",static_cast<LONG>(State::waiting)};
    assert(begin(rejected));
    finish(rejected,false,"synthetic");
    assert(state(rejected)==State::rejected);
    Module disabled{"test_off",static_cast<LONG>(State::waiting)};
    disable(disabled);
    assert(!begin(disabled));
    Module failed{"test_failed",static_cast<LONG>(State::waiting)};
    assert(begin(failed));
    fail(failed,"synthetic");
    assert(state(failed)==State::failed);
    return 0;
}
