#pragma once
#include <windows.h>
#include "decal_clone.hpp"
#include "decal_render_clone.hpp"
#include "decal_render_wrapper.hpp"
#include "decal_scratch.hpp"
namespace caf_decal {
// Experimental startup-only patch. Caller must verify the exact engine binary, target function and direct-call entries,
// retain module references and prepare the executable private clone.
enum class InstallResult { rejected, installed, installed_warning };
struct InstallReport { InstallResult result; const char* reason; unsigned threads; bool retain_clone=false; };
struct StabilityReport {
    bool stable;
    const char* reason;
    unsigned samples, changes, threads;
    ULONGLONG elapsed_ms;
};
// Read-only finite startup sampling; no thread suspension or writes.
StabilityReport observe_startup_threads() noexcept;
InstallReport install_entry(unsigned char* entry,const Original& expected,Clone clone) noexcept;
// Independent startup-only render entry transaction, disabled by default.
// Caller must first pass exact render and direct callee live-code preflight.
InstallReport install_render_entry(unsigned char* entry,
    const RenderOriginal& expected,DrawMultiBoneClone clone) noexcept;
#ifdef CAF_DECAL_ENTRY_TEST
void* test_wrapper() noexcept;
void test_force_flush_failure_once() noexcept;
bool test_clone_is_retained() noexcept;
#endif
}
