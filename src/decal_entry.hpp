#pragma once
#include <windows.h>
#include "decal_clone.hpp"
#include "decal_scratch.hpp"
namespace caf_decal {
// Experimental startup-only patch. Caller must already verify all live text,
// retain module references and prepare the executable private clone.
enum class InstallResult { rejected, installed, installed_warning };
struct InstallReport { InstallResult result; const char* reason; unsigned threads; };
InstallReport install_entry(unsigned char* entry,const Original& expected,Clone clone) noexcept;
#ifdef CAF_DECAL_ENTRY_TEST
void* test_wrapper() noexcept;
#endif
}
