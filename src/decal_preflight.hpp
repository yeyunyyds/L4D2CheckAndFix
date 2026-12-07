#pragma once
#include <windows.h>
namespace caf_decal {
void observe_module(HMODULE module) noexcept;
void preflight() noexcept;
}
