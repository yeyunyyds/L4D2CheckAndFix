#pragma once
#include <windows.h>
namespace weapon_hull {
using Logger=void (*)(const char*);
using DiskVerifier=bool (*)(HMODULE,const char*);
void configure(bool transform,bool hull,Logger logger) noexcept;
void install(HMODULE module,bool server,DiskVerifier verify);
bool active(bool server) noexcept;
void reportLaunch() noexcept;
}
