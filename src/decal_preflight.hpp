#pragma once
#include <windows.h>
namespace caf_decal {
void set_active(bool active) noexcept;
void observe_module(HMODULE module) noexcept;
void preflight() noexcept;
}
