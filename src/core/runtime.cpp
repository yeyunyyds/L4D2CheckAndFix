#include "runtime.hpp"
#include <bcrypt.h>
#include <array>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <vector>
#include <iterator>
#include <cstdint>

namespace caf_core {
namespace {
HANDLE s_log=INVALID_HANDLE_VALUE;
INIT_ONCE s_once=INIT_ONCE_STATIC_INIT;
SRWLOCK s_logLock=SRWLOCK_INIT;
SRWLOCK s_hashLock=SRWLOCK_INIT;
SRWLOCK s_claimLock=SRWLOCK_INIT;
wchar_t s_ini[32768]{};
struct KnownImage { HMODULE base; char digest[65]; };
KnownImage s_images[8]{};
unsigned s_imageCount=0;
struct Claim { std::uintptr_t first,last; const char* owner; bool committed; bool used; };
Claim s_claims[24]{};
thread_local bool s_logging=false;
bool path(wchar_t* output,DWORD cap,const wchar_t* filename) noexcept {
    HMODULE self=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|
      GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&path),&self)) return false;
    DWORD n=GetModuleFileNameW(self,output,cap);
    if(!n||n>=cap)return false;
    auto* slash=std::wcsrchr(output,L'\\');
    if(!slash||static_cast<std::size_t>(output+cap-slash-1)<=std::wcslen(filename))return false;
    std::wcscpy(slash+1,filename);
    return true;
}
BOOL CALLBACK start(PINIT_ONCE,PVOID,PVOID*) {
    if(!path(s_ini,static_cast<DWORD>(std::size(s_ini)),L"L4D2CheckAndFix.ini")) {
        s_ini[0]=L'\0';
        OutputDebugStringA("[CAF] config path unavailable; using built-in defaults\n");
    }
    wchar_t logPath[32768]{};
    if(path(logPath,static_cast<DWORD>(std::size(logPath)),L"L4D2CheckAndFix.log"))
        s_log=CreateFileW(logPath,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,
                           nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(s_log==INVALID_HANDLE_VALUE)
        OutputDebugStringA("[CAF] log file unavailable; debugger output only\n");
    return TRUE;
}
struct File {
    HANDLE h=INVALID_HANDLE_VALUE;
    ~File(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
};
struct Hash {
    BCRYPT_ALG_HANDLE algorithm=nullptr;
    BCRYPT_HASH_HANDLE handle=nullptr;
    std::vector<UCHAR> scratch;
    ~Hash(){if(handle)BCryptDestroyHash(handle);if(algorithm)BCryptCloseAlgorithmProvider(algorithm,0);}
};
bool digest(HMODULE mod,char (&hex)[65]) {
    wchar_t p[32768]{};
    const DWORD n=GetModuleFileNameW(mod,p,static_cast<DWORD>(std::size(p)));
    if(!n||n>=std::size(p))return false;
    File f;
    f.h=CreateFileW(p,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,
                    nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
    if(f.h==INVALID_HANDLE_VALUE)return false;
    Hash h;
    if(BCryptOpenAlgorithmProvider(&h.algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return false;
    DWORD bytes=0,out=0;
    if(BCryptGetProperty(h.algorithm,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&bytes),
         sizeof(bytes),&out,0)<0||!bytes||bytes>1024*1024)return false;
    h.scratch.resize(bytes);
    if(BCryptCreateHash(h.algorithm,&h.handle,h.scratch.data(),bytes,nullptr,0,0)<0)return false;
    std::array<UCHAR,32768> buf{};
    for(;;){
        DWORD got=0;
        if(!ReadFile(f.h,buf.data(),static_cast<DWORD>(buf.size()),&got,nullptr))return false;
        if(!got)break;
        if(BCryptHashData(h.handle,buf.data(),got,0)<0)return false;
    }
    std::array<UCHAR,32> result{};
    if(BCryptFinishHash(h.handle,result.data(),static_cast<ULONG>(result.size()),0)<0)return false;
    constexpr char digits[]="0123456789abcdef";
    for(std::size_t i=0;i<result.size();++i) {
        hex[i*2]=digits[result[i]>>4];hex[i*2+1]=digits[result[i]&15];
    }
    hex[64]=0;
    return true;
}
}
void initialize() noexcept {InitOnceExecuteOnce(&s_once,start,nullptr,nullptr);}
bool setting(const wchar_t* section,const wchar_t* key,bool fallback) noexcept {
    initialize();
    if(!s_ini[0])return fallback;
    return GetPrivateProfileIntW(section,key,fallback?1:0,s_ini)==1;
}
void log(const char* text) noexcept {
    if(!text||s_logging)return;
    const DWORD err=GetLastError();
    s_logging=true;
    initialize();
    OutputDebugStringA(text);
    AcquireSRWLockExclusive(&s_logLock);
    if(s_log!=INVALID_HANDLE_VALUE) {
        DWORD written=0;
        WriteFile(s_log,text,static_cast<DWORD>(std::strlen(text)),&written,nullptr);
    }
    ReleaseSRWLockExclusive(&s_logLock);
    s_logging=false;
    SetLastError(err);
}
void flush() noexcept {
    const DWORD err=GetLastError();
    initialize();
    AcquireSRWLockExclusive(&s_logLock);
    if(s_log!=INVALID_HANDLE_VALUE)FlushFileBuffers(s_log);
    ReleaseSRWLockExclusive(&s_logLock);
    SetLastError(err);
}
bool verifyDisk(HMODULE module,const char* expected) noexcept {
    if(!module||!expected)return false;
    const DWORD err=GetLastError();
    AcquireSRWLockExclusive(&s_hashLock);
    for(unsigned i=0;i<s_imageCount;++i)if(s_images[i].base==module) {
        const bool ok=std::strcmp(s_images[i].digest,expected)==0;
        ReleaseSRWLockExclusive(&s_hashLock);
        SetLastError(err);
        return ok;
    }
    char sha[65]{};
    bool ok=false;
    try {ok=digest(module,sha);} catch(...) {ok=false;}
    if(ok && s_imageCount<std::size(s_images)) {
        s_images[s_imageCount].base=module;
        std::memcpy(s_images[s_imageCount].digest,sha,sizeof(sha));
        ++s_imageCount;
    }
    ReleaseSRWLockExclusive(&s_hashLock);
    SetLastError(err);
    return ok&&std::strcmp(sha,expected)==0;
}
bool reserve(const char* owner,const void* ptr,std::size_t length) noexcept {
    if(!owner||!ptr||!length)return false;
    const auto first=reinterpret_cast<std::uintptr_t>(ptr);
    if(length>~std::uintptr_t(0)-first)return false;
    const auto last=first+length;
    AcquireSRWLockExclusive(&s_claimLock);
    for(const auto& c:s_claims)if(c.used && first<c.last && c.first<last){
        ReleaseSRWLockExclusive(&s_claimLock);
        return false;
    }
    for(auto& c:s_claims)if(!c.used) {
        c={first,last,owner,false,true};
        ReleaseSRWLockExclusive(&s_claimLock);
        return true;
    }
    ReleaseSRWLockExclusive(&s_claimLock);
    return false;
}
void commit(const char* owner,const void* ptr) noexcept {
    AcquireSRWLockExclusive(&s_claimLock);
    for(auto& c:s_claims)if(c.used && c.first==reinterpret_cast<std::uintptr_t>(ptr) &&
        std::strcmp(c.owner,owner)==0){c.committed=true;break;}
    ReleaseSRWLockExclusive(&s_claimLock);
}
void cancel(const char* owner,const void* ptr) noexcept {
    AcquireSRWLockExclusive(&s_claimLock);
    for(auto& c:s_claims)if(c.used&&!c.committed &&
         c.first==reinterpret_cast<std::uintptr_t>(ptr)&&std::strcmp(c.owner,owner)==0){
         c.used=false;break;
    }
    ReleaseSRWLockExclusive(&s_claimLock);
}
bool begin(Module& m) noexcept {
    return InterlockedCompareExchange(&m.state,static_cast<LONG>(State::installing),
                static_cast<LONG>(State::waiting))==static_cast<LONG>(State::waiting);
}
void finish(Module& m,bool ok,const char* reason) noexcept {
    InterlockedExchange(&m.state,static_cast<LONG>(ok?State::active:State::rejected));
    char line[256]{};
    std::snprintf(line,sizeof(line),"[CAF] module=%s status=%s reason=%s\n",
       m.name,ok?"active":"rejected",reason?reason:"none");
    log(line);
}
void fail(Module& m,const char* reason) noexcept {
    InterlockedExchange(&m.state,static_cast<LONG>(State::failed));
    char line[256]{};
    std::snprintf(line,sizeof(line),"[CAF] module=%s status=failed reason=%s\n",
       m.name,reason?reason:"exception");
    log(line);
}
void disable(Module& m) noexcept {
    InterlockedExchange(&m.state,static_cast<LONG>(State::disabled));
}
State state(const Module& m) noexcept {
    return static_cast<State>(InterlockedCompareExchange(const_cast<volatile LONG*>(&m.state),0,0));
}
void report(const Module& m) noexcept {
    const auto s=state(m);
    const char* name=s==State::active?"active":s==State::rejected?"rejected":
       s==State::disabled?"disabled":s==State::installing?"installing":
       s==State::failed?"failed":"waiting_module";
    char line[180]{};
    std::snprintf(line,sizeof(line),"[CAF] module=%s status=%s\n",m.name,name);
    log(line);
}
}
