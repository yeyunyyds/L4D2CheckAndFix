#pragma once
#include <windows.h>
namespace caf_core {struct Module;}
namespace caf_decal {
void configure(caf_core::Module* module) noexcept;
void observe_module(HMODULE module) noexcept;
void preflight() noexcept;
}
