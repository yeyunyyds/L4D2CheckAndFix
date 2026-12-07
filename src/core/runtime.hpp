#pragma once
#include <windows.h>
#include <cstddef>
namespace caf_core {
enum class State : LONG { disabled=0, waiting=1, installing=2, active=3, rejected=4, failed=5 };
struct Module { const char* name; volatile LONG state; };
void initialize() noexcept;
bool setting(const wchar_t* section,const wchar_t* key,bool fallback) noexcept;
void log(const char* text) noexcept;
void flush() noexcept;
bool verifyDisk(HMODULE module,const char* sha256) noexcept;
bool reserve(const char* owner,const void* address,std::size_t size) noexcept;
void commit(const char* owner,const void* address) noexcept;
void cancel(const char* owner,const void* address) noexcept;
bool begin(Module& module) noexcept;
void finish(Module& module,bool installed,const char* reason) noexcept;
void disable(Module& module) noexcept;
void fail(Module& module,const char* reason) noexcept;
State state(const Module& module) noexcept;
void report(const Module& module) noexcept;
}
