#pragma once
#include <windows.h>
namespace caf_core {struct Module;}
namespace caf_decal {
void configure(caf_core::Module* module,bool addfix,bool renderfix,bool audit) noexcept;
void observe_module(HMODULE module) noexcept;
void preflight() noexcept;
}
