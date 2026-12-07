#include "studio_log.hpp"
#include "studio_model_context.h"
#include <cstdio>
#include <cstring>

namespace caf_studio {
namespace {
HANDLE s_file = INVALID_HANDLE_VALUE;
PVOID s_observer = nullptr;
thread_local bool s_reporting = false;
void writeLine(const char* message) noexcept {
    SYSTEMTIME now{};
    GetSystemTime(&now);
    char line[1600]{};
    int n = _snprintf_s(line, (sizeof(line)/sizeof((line)[0])), _TRUNCATE,
        "[CAF] utc=%04u-%02u-%02uT%02u:%02u:%02u.%03uZ pid=%lu tid=%lu %s\n",
        now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute,
        now.wSecond, now.wMilliseconds, GetCurrentProcessId(), GetCurrentThreadId(), message);
    if (s_file != INVALID_HANDLE_VALUE) {
        DWORD written=0;
        WriteFile(s_file,line,n>0?static_cast<DWORD>(n):static_cast<DWORD>(strlen(line)),&written,nullptr);
    }
}
// No exception recovery, stack walk, memory reads from game objects, or flush here.
// TLS was copied before the original LoadModel call. First-chance AVs can be handled.
LONG CALLBACK observe(EXCEPTION_POINTERS* p) noexcept {
    if (s_reporting || !p || !p->ExceptionRecord ||
        p->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH;
    const auto* snap = studio_model::active();
    if (!snap) return EXCEPTION_CONTINUE_SEARCH;
    const DWORD error=GetLastError();
    s_reporting=true;
    const auto* rec=p->ExceptionRecord;
    const auto addr = rec->NumberParameters>=2?rec->ExceptionInformation[1]:0;
    const auto access = rec->NumberParameters>=2?rec->ExceptionInformation[0]:~ULONG_PTR(0);
    char msg[1100]{};
    _snprintf_s(msg,(sizeof(msg)/sizeof((msg)[0])),_TRUNCATE,
       "studio_model event=first_chance_av scope=faulting_thread code=0x%08lx ip=0x%llx access=%llu address=0x%llx sequence=%llu depth=%u model=\"%.256s\" name_status=%s lod=unknown context=0x%llx studiohdr=0x%llx vtx=0x%llx hardware=0x%llx",
       rec->ExceptionCode,static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(rec->ExceptionAddress)),
       static_cast<unsigned long long>(access),static_cast<unsigned long long>(addr),
       static_cast<unsigned long long>(snap->sequence),snap->depth,snap->name,studio_model::nameStatus(snap->nameStatus),
       static_cast<unsigned long long>(snap->renderContext),static_cast<unsigned long long>(snap->studioHeader),
       static_cast<unsigned long long>(snap->vtxData),static_cast<unsigned long long>(snap->hardwareData));
    writeLine(msg);
    s_reporting=false;
    SetLastError(error);
    return EXCEPTION_CONTINUE_SEARCH;
}
}
void setLogFile(HANDLE file) noexcept {s_file=file;}
void logDiagnostic(const char* message,bool flush) noexcept {
    const DWORD error=GetLastError();
    writeLine(message);
    if(flush && s_file!=INVALID_HANDLE_VALUE) FlushFileBuffers(s_file);
    SetLastError(error);
}
bool installFaultObserver() noexcept {
    if(s_observer) return true;
    s_observer=AddVectoredExceptionHandler(1,observe);
    return s_observer!=nullptr;
}
}
