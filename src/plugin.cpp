#include <windows.h>
#include <bcrypt.h>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <cstring>
#include <vector>
#include "l4n/l4n_plugin.h"
#include "guard.hpp"
#include "studio_model_diagnostics.h"
#include "studio_log.hpp"
#include "weapon_hull_guard.hpp"

static_assert(sizeof(void*) == 4, "L4D2 requires x86");
namespace {
HANDLE log_file = INVALID_HANDLE_VALUE;
volatile LONG reported = 0;
bool installed = false;
bool attempted = false;
void Log(const char* line) {
    OutputDebugStringA(line);
    if (log_file != INVALID_HANDLE_VALUE) {
        DWORD wrote=0;
        WriteFile(log_file,line,static_cast<DWORD>(std::strlen(line)),&wrote,nullptr);
    }
}
// Resolve actual plugin directory (not the executable or current directory).
bool PluginPath(wchar_t* path,DWORD capacity,const wchar_t* name) noexcept {
    HMODULE self=nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&PluginPath),&self)) return false;
    DWORD n=GetModuleFileNameW(self,path,capacity);
    if(!n || n>=capacity) return false;
    auto* slash=std::wcsrchr(path,L'\\');
    if(!slash || capacity-static_cast<size_t>(slash+1-path)<=std::wcslen(name)) return false;
    std::wcscpy(slash+1,name);
    return true;
}
void OpenLog() {
    if(log_file!=INVALID_HANDLE_VALUE) return;
    wchar_t path[32768]{};
    if(!PluginPath(path,static_cast<DWORD>(std::size(path)),L"L4D2CheckAndFix.log")) return;
    log_file=CreateFileW(path,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,
                         nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    caf_studio::setLogFile(log_file);
}
INIT_ONCE config_once=INIT_ONCE_STATIC_INIT;
BOOL CALLBACK ReadSettings(PINIT_ONCE,PVOID,PVOID*) {
    OpenLog();
    wchar_t path[32768]{};
    const bool enabled=PluginPath(path,static_cast<DWORD>(std::size(path)),L"L4D2CheckAndFix.ini") &&
        GetPrivateProfileIntW(L"StudioModel",L"Enabled",0,path)==1;
    studio_model::configure(enabled);
    const bool haveIni=PluginPath(path,static_cast<DWORD>(std::size(path)),L"L4D2CheckAndFix.ini");
    weapon_hull::configure(haveIni && GetPrivateProfileIntW(L"WeaponHull",L"TransformGuard",0,path)==1,
        haveIni && GetPrivateProfileIntW(L"WeaponHull",L"HullGuard",0,path)==1,Log);
    caf_studio::logDiagnostic(enabled?"studio_model config=enabled":"studio_model config=disabled");
    return TRUE;
}
void ConfigureOnce() {
    InitOnceExecuteOnce(&config_once,ReadSettings,nullptr,nullptr);
}
struct File {
    HANDLE h=INVALID_HANDLE_VALUE;
    ~File(){if(h!=INVALID_HANDLE_VALUE) CloseHandle(h);}
};
struct Hash {
    BCRYPT_ALG_HANDLE alg=nullptr;
    BCRYPT_HASH_HANDLE hash=nullptr;
    std::vector<UCHAR> object;
    ~Hash(){if(hash) BCryptDestroyHash(hash); if(alg) BCryptCloseAlgorithmProvider(alg,0);}
};
bool VerifyDisk(HMODULE mod,const char* expected) {
    wchar_t path[32768]{};
    DWORD n=GetModuleFileNameW(mod,path,static_cast<DWORD>(std::size(path)));
    if (!n || n>=std::size(path)) return false;
    File file;
    file.h=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,
                       nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
    if(file.h==INVALID_HANDLE_VALUE) return false;
    Hash h;
    if(BCryptOpenAlgorithmProvider(&h.alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0) return false;
    DWORD bytes=0,out=0;
    if(BCryptGetProperty(h.alg,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&bytes),
                         sizeof(bytes),&out,0)<0 || !bytes || bytes>1024*1024) return false;
    h.object.resize(bytes);
    if(BCryptCreateHash(h.alg,&h.hash,h.object.data(),bytes,nullptr,0,0)<0) return false;
    std::array<UCHAR,32768> buf{};
    for(;;) {
        DWORD got=0;
        if(!ReadFile(file.h,buf.data(),static_cast<DWORD>(buf.size()),&got,nullptr)) return false;
        if(!got) break;
        if(BCryptHashData(h.hash,buf.data(),got,0)<0) return false;
    }
    std::array<UCHAR,32> digest{};
    if(BCryptFinishHash(h.hash,digest.data(),static_cast<ULONG>(digest.size()),0)<0) return false;
    char hex[65]{};
    constexpr char digits[]="0123456789abcdef";
    for(size_t i=0;i<digest.size();++i) {hex[i*2]=digits[digest[i]>>4];hex[i*2+1]=digits[digest[i]&15];}
    if(std::strcmp(hex,expected)!=0) {Log("[CAF] unsupported module SHA256\n");return false;}
    return true;
}
bool VerifyImage(HMODULE mod) {
    const auto* base=reinterpret_cast<const std::uint8_t*>(mod);
    const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<64 || dos->e_lfanew>4096) return false;
    const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(base+dos->e_lfanew);
    return nt->Signature==IMAGE_NT_SIGNATURE &&
        nt->FileHeader.Machine==IMAGE_FILE_MACHINE_I386 &&
        nt->FileHeader.TimeDateStamp==caf::timestamp &&
        nt->OptionalHeader.Magic==IMAGE_NT_OPTIONAL_HDR32_MAGIC &&
        nt->OptionalHeader.SizeOfImage==caf::image_size &&
        std::memcmp(base+caf::destroy_rva,caf::original.data(),caf::original.size())==0;
}
template<class T> T Read(const std::uint8_t* p) {
    T result{};
    std::memcpy(&result,p,sizeof(T));
    return result;
}
// Called only on the invalid path, with the native cache lock still held.
// Fixed maximum output, no allocation and no game calls.
void __cdecl Report(const std::uint8_t* manager,const std::uint8_t* slot,
                    std::uint32_t handle,std::uint32_t index) {
    LONG hit=InterlockedIncrement(&reported);
    if(hit>64) return;
    char line[320]{};
    const int n=std::snprintf(line,sizeof(line),
        "[CAF] skipped null bone store hit=%ld tid=%lu handle=%08X index=%u serial=%u lock=%u prev=%u next=%u used=%u\n",
        hit,GetCurrentThreadId(),handle,index,
        static_cast<unsigned>(Read<std::uint16_t>(slot+2)),
        static_cast<unsigned>(Read<std::uint16_t>(slot)),
        static_cast<unsigned>(Read<std::uint16_t>(slot+8)),
        static_cast<unsigned>(Read<std::uint16_t>(slot+10)),
        Read<std::uint32_t>(manager+8));
    if(n>0) Log(line);
}
void Install(HMODULE mod) {
    if(attempted) return;
    attempted=true;
    OpenLog();
    if(!mod || mod!=GetModuleHandleW(L"server.dll")) {Log("[CAF] unexpected server module\n");return;}
    if(!VerifyDisk(mod,caf::sha256) || !VerifyImage(mod)) {Log("[CAF] rejected: disk/image identity or original code mismatch\n");return;}
    auto* base=reinterpret_cast<std::uint8_t*>(mod);
    auto* mem=static_cast<std::uint8_t*>(VirtualAlloc(nullptr,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    if(!mem){Log("[CAF] allocation failed\n");return;}
    const auto base32=static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(base));
    const auto stub32=static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(mem));
    const auto report32=static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&Report));
    auto code=caf::stub(base32,stub32,report32);
    std::memcpy(mem,code.data(),code.size());
    DWORD old=0;
    if(!VirtualProtect(mem,4096,PAGE_EXECUTE_READ,&old) ||
       !FlushInstructionCache(GetCurrentProcess(),mem,code.size())) {
        VirtualFree(mem,0,MEM_RELEASE);Log("[CAF] stub protection/cache failed\n");return;
    }
    // The L4N v2 ABI has no unload callback. Pin our code for process lifetime
    // so the rare-path reporter cannot dangle. Never install a late fallback.
    HMODULE self=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
           reinterpret_cast<LPCWSTR>(&Report),&self)) {
        VirtualFree(mem,0,MEM_RELEASE);Log("[CAF] module pin failed\n");return;
    }
    auto* site=base+caf::atomic_rva;
    auto replacement=caf::patch(base32,stub32);
    LONG64 wanted=0,expected=0;
    std::memcpy(&wanted,replacement.data(),8);
    std::memcpy(&expected,caf::original.data()+caf::atomic_rva-caf::destroy_rva,8);
    if(!VirtualProtect(site,8,PAGE_EXECUTE_READWRITE,&old)) {
        VirtualFree(mem,0,MEM_RELEASE);Log("[CAF] site protection failed\n");return;
    }
    // Preserve the preceding ret immediate and atomically compare/exchange the
    // aligned 8-byte window. This is not a general hot-patching mechanism.
    const LONG64 found=InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(site),wanted,expected);
    const bool applied=found==expected;
    const bool flushed=FlushInstructionCache(GetCurrentProcess(),site,8)!=FALSE;
    DWORD unused=0;
    const bool restored=VirtualProtect(site,8,old,&unused)!=FALSE;
    if(!applied) {
        VirtualFree(mem,0,MEM_RELEASE);
        Log("[CAF] rejected: concurrent site change\n");
    } else {
        installed=true;
        Log("[CAF] installed bone-cache guard v0.2.0-experimental at RVA 0x504E32\n");
    }
    if(!flushed || !restored) Log("[CAF] WARNING: instruction cache/protection operation failed; restart\n");
}
class Plugin final : public IL4NPlugin {
public:
    const char* GetName() override {return "L4D2CheckAndFix";}
    const char* GetVersion() override {return "0.3.0-weapon-hull-experimental";}
    void OnModuleLoaded(const char* name,std::uintptr_t handle) override {
        if(!name) return;
        const bool server=!_stricmp(name,"server") || !_stricmp(name,"server.dll");
        const bool studio=!_stricmp(name,"studiorender") || !_stricmp(name,"studiorender.dll");
        const bool physics=!_stricmp(name,"vphysics") || !_stricmp(name,"vphysics.dll");
        if(!server && !studio && !physics) return;
        ConfigureOnce();
        if(server || physics) {
            try {weapon_hull::install(reinterpret_cast<HMODULE>(handle),server,VerifyDisk);}
            catch(...) {Log("[CAF weapon_hull] installation exception; no late retry\n");}
            if(physics) return;
        }
        if(studio) {
            if(reinterpret_cast<HMODULE>(handle)==GetModuleHandleW(L"studiorender.dll"))
                studio_model::tryInstall();
            return;
        }
        try {Install(reinterpret_cast<HMODULE>(handle));}
        catch(...) {Log("[CAF] installation exception; no late retry\n");}
    }
    void OnGameLaunch() override {
        ConfigureOnce();
        studio_model::tryInstall();
        weapon_hull::reportLaunch();
        if(!installed) {
            OpenLog();
            Log("[CAF] not installed at OnGameLaunch (server may load later); no hot fallback\n");
        }
    }
};
}
extern "C" __declspec(dllexport) IL4NPlugin* GetL4NPluginInstance() {
    static Plugin plugin;
    return &plugin;
}
