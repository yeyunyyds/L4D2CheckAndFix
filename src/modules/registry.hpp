#pragma once
#include <windows.h>
namespace caf_modules {
void onModuleLoaded(const char* name,HMODULE handle) noexcept;
void onGameLaunch() noexcept;
}
