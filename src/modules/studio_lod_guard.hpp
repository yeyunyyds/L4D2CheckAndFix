// SPDX-License-Identifier: MIT
#pragma once
#include <windows.h>
namespace studio_lod_guard {
// Disabled by default. Audit and ActiveFix are independent opt-in settings.
void configure(bool enabled, bool activeFix) noexcept;
bool tryInstall(HMODULE module) noexcept;
}
