// SPDX-License-Identifier: MIT
#pragma once
#include <windows.h>

namespace studio_lod_guard {
// One opt-in switch: enabled means invalid draw batches are skipped.
void configure(bool enabled) noexcept;
bool tryInstall(HMODULE module) noexcept;
#ifdef CAF_STUDIO_LOD_TEST
using DrawModel = void (__thiscall*)(void*, const void*, int, const void*, void*);
bool testInstallSlot(void** slot, DrawModel original) noexcept;
#endif
}
