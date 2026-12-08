#pragma once
#include <windows.h>
namespace caf_decal {
void set_active(bool active) noexcept;
void set_render_audit(bool active) noexcept;
void set_render_fix(bool active) noexcept; // exact-build opt-in // read-only, no render detour
void observe_module(HMODULE module) noexcept;
void preflight() noexcept;
}
