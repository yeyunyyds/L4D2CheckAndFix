#pragma once
#include <windows.h>

namespace caf_studio {
void setLogFile(HANDLE file) noexcept;
void logDiagnostic(const char* message, bool flush=false) noexcept;
// First-chance observation only; never changes exception handling or engine state.
bool installFaultObserver() noexcept;
}
