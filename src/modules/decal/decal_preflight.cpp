#include "decal_preflight.hpp"
#include "decal_clone.hpp"
#include "decal_scope.hpp"
#include "decal_diff.hpp"
#include "decal_render_scope.hpp"
#include "decal_cache_route_native.hpp"
#include "decal_entry.hpp"
#include "decal_scratch.hpp"
#include "studio_log.hpp"
#include "core/runtime.hpp"
#include <bcrypt.h>
#include <cstdio>
#include <cstring>
namespace caf_decal {
namespace {
constexpr DWORD file_size=634672, image_size=0x453000, timestamp=0x6af27334;
constexpr char expected_hash[]="a7efe8304d0e0bb5cfa87193d234670ea59ead1323d43a10da60b2fbd6f65d14";
struct Buffer {
    unsigned char* p;
    explicit Buffer(SIZE_T n) noexcept : p(static_cast<unsigned char*>(VirtualAlloc(nullptr,n,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE))) {}
    ~Buffer(){if(p) VirtualFree(p,0,MEM_RELEASE);}
};
struct File {
    HANDLE h;
    explicit File(const wchar_t* path) noexcept : h(CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr)){}
    ~File(){if(h!=INVALID_HANDLE_VALUE) CloseHandle(h);}
};
struct Module {
    HMODULE h=nullptr;
    explicit Module(const wchar_t* name) noexcept {GetModuleHandleExW(0,name,&h);}
    ~Module(){if(h) FreeLibrary(h);}
};
bool read(const void* p,void* out,SIZE_T size) noexcept {
    SIZE_T got=0;
    return ReadProcessMemory(GetCurrentProcess(),p,out,size,&got) && got==size;
}
bool digest(const unsigned char* p,DWORD n,char (&hex)[65]) noexcept {
    BCRYPT_ALG_HANDLE alg=nullptr; BCRYPT_HASH_HANDLE hash=nullptr;
    unsigned char bytes[32]{};
    bool ok=BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0;
    if(ok) ok=BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0)>=0;
    if(ok) ok=BCryptHashData(hash,const_cast<PUCHAR>(p),n,0)>=0;
    if(ok) ok=BCryptFinishHash(hash,bytes,sizeof(bytes),0)>=0;
    if(hash) BCryptDestroyHash(hash);
    if(alg) BCryptCloseAlgorithmProvider(alg,0);
    if(!ok) return false;
    constexpr char digits[]="0123456789abcdef";
    for(unsigned i=0;i<sizeof(bytes);++i){hex[2*i]=digits[bytes[i]>>4];hex[2*i+1]=digits[bytes[i]&15];}
    hex[64]=0; return true;
}
bool load_file(HMODULE module,Buffer& raw,DWORD size) noexcept {
    wchar_t path[4096]{};
    const DWORD n=GetModuleFileNameW(module,path,_countof(path));
    if(!n || n>=_countof(path) || !raw.p) return false;
    File file(path); LARGE_INTEGER length{}; DWORD got=0;
    return file.h!=INVALID_HANDLE_VALUE && GetFileSizeEx(file.h,&length) && length.QuadPart==size
        && ReadFile(file.h,raw.p,size,&got,nullptr) && got==size;
}
void log(const char* s) noexcept {caf_studio::logDiagnostic(s,true);}
volatile LONG observed=0, launched=0, active_mode=0, render_audit_mode=0, render_fix_mode=0;
caf_core::Module* owner=nullptr;
bool executable_address(std::uint32_t address,void*) noexcept {
    MEMORY_BASIC_INFORMATION mbi{};
    if(VirtualQuery(reinterpret_cast<LPCVOID>(static_cast<uintptr_t>(address)),&mbi,sizeof(mbi))!=sizeof(mbi) ||
       mbi.State!=MEM_COMMIT || (mbi.Protect&(PAGE_GUARD|PAGE_NOACCESS))) return false;
    const DWORD p=mbi.Protect&0xff;
    return p==PAGE_EXECUTE || p==PAGE_EXECUTE_READ ||
           p==PAGE_EXECUTE_READWRITE || p==PAGE_EXECUTE_WRITECOPY;
}
bool relocated_text(HMODULE mod,const unsigned char* raw,Original& original,
                    RenderOriginal* render_original) noexcept {
    // Only reached after exact disk hash; still bound all reads.
    const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(raw);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<64 ||
       static_cast<DWORD>(dos->e_lfanew)>file_size-sizeof(IMAGE_NT_HEADERS32)) return false;
    const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(raw+dos->e_lfanew);
    const auto* base=reinterpret_cast<const unsigned char*>(mod);
    IMAGE_NT_HEADERS32 live{};
    if(!read(base+dos->e_lfanew,&live,sizeof(live)) ||
       nt->Signature!=IMAGE_NT_SIGNATURE || nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386 ||
       nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC ||
       nt->OptionalHeader.SizeOfImage!=image_size || nt->FileHeader.TimeDateStamp!=timestamp ||
       live.Signature!=nt->Signature || live.FileHeader.Machine!=nt->FileHeader.Machine ||
       live.OptionalHeader.Magic!=nt->OptionalHeader.Magic ||
       live.OptionalHeader.SizeOfImage!=image_size || live.FileHeader.TimeDateStamp!=timestamp) return false;
    const auto* sections=IMAGE_FIRST_SECTION(nt);
    const auto section_offset=reinterpret_cast<const unsigned char*>(sections)-raw;
    if(section_offset<0 || static_cast<std::size_t>(section_offset)>file_size ||
        nt->FileHeader.NumberOfSections>(file_size-section_offset)/sizeof(IMAGE_SECTION_HEADER)) return false;
    const IMAGE_SECTION_HEADER *text=nullptr,*reloc=nullptr;
    for(unsigned i=0;i<nt->FileHeader.NumberOfSections;++i){
        if(!memcmp(sections[i].Name,".text\0\0\0",8)) text=&sections[i];
        if(!memcmp(sections[i].Name,".reloc\0\0",8)) reloc=&sections[i];
    }
    if(!text || !reloc || text->PointerToRawData>file_size ||
       text->SizeOfRawData>file_size-text->PointerToRawData ||
       text->VirtualAddress>image_size || text->SizeOfRawData>image_size-text->VirtualAddress ||
       begin_rva<text->VirtualAddress || end_rva-text->VirtualAddress>text->SizeOfRawData) return false;
    Buffer expected(text->SizeOfRawData);
    if(!expected.p) return false;
    memcpy(expected.p,raw+text->PointerToRawData,text->SizeOfRawData);
    const auto& dir=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
    if(dir.VirtualAddress<reloc->VirtualAddress) return false;
    const auto offset=static_cast<std::uint64_t>(reloc->PointerToRawData)+dir.VirtualAddress-reloc->VirtualAddress;
    if(offset>file_size || dir.Size>file_size-offset) return false;
    const DWORD delta=static_cast<DWORD>(reinterpret_cast<uintptr_t>(mod))-nt->OptionalHeader.ImageBase;
    unsigned fixups=0;
    for(DWORD pos=0;pos<dir.Size;){
        if(dir.Size-pos<sizeof(IMAGE_BASE_RELOCATION)) return false;
        const auto* block=reinterpret_cast<const IMAGE_BASE_RELOCATION*>(raw+offset+pos);
        if(block->SizeOfBlock<sizeof(*block) || block->SizeOfBlock>dir.Size-pos || block->SizeOfBlock&1) return false;
        const auto* entries=reinterpret_cast<const WORD*>(block+1);
        for(unsigned i=0;i<(block->SizeOfBlock-sizeof(*block))/sizeof(WORD);++i){
            const unsigned type=entries[i]>>12;
            if(!type) continue;
            const std::uint64_t rva=static_cast<std::uint64_t>(block->VirtualAddress)+(entries[i]&0xfff);
            if(rva<text->VirtualAddress || rva-text->VirtualAddress>=text->SizeOfRawData) continue;
            const auto index=static_cast<DWORD>(rva-text->VirtualAddress);
            if(type!=IMAGE_REL_BASED_HIGHLOW || text->SizeOfRawData-index<4) return false;
            put32(expected.p+index,read32(expected.p+index)+delta);
            if(rva>=begin_rva && rva<end_rva){if(rva+4>end_rva) return false;++fixups;}
        }
        pos+=block->SizeOfBlock;
    }
    if(fixups!=9) return false;
    // Full relocated text snapshot, but authorize only known-safe exact scope:
    // our whole function and 32 bytes at each direct-call entry remain exact.
    // Outside that scope only validated five-byte function-entry detours count.
    Buffer liveText(text->SizeOfRawData);
    if(!liveText.p) return false;
    DiffReport report;
    for(DWORD pos=0;pos<text->SizeOfRawData;){
        const DWORD n=(text->SizeOfRawData-pos<4096)?text->SizeOfRawData-pos:4096;
        if(!read(base+text->VirtualAddress+pos,liveText.p+pos,n)) return false;
        report.feed(text->VirtualAddress+pos,expected.p+pos,liveText.p+pos,n);
        pos+=n;
    }
    const auto scope=audit_scope(expected.p,liveText.p,text->VirtualAddress,text->SizeOfRawData,
        static_cast<std::uint32_t>(reinterpret_cast<uintptr_t>(mod)),&executable_address);
    {
        char line[256]{};
        sprintf_s(line,
            "decal_scope status=%s reason=%s failure_rva=0x%lx external_detours=%u changed=%u",
            scope.ok?"verified":"rejected",scope.reason,scope.failure_rva,scope.detours,scope.changed);
        log(line);
    }
    if(report.total_bytes){
        char line[256]{};
        sprintf_s(line,
            "decal_diff summary bytes=%lu ranges=%lu clone_bytes=%lu near_target_bytes=%lu external_detours=%u decision=%s",
            report.total_bytes,report.total_ranges,report.clone_bytes,
            report.near_target_bytes,scope.detours,scope.ok?"scoped_accept":"reject");
        log(line);
    }
    if(render_original || InterlockedCompareExchange(&render_audit_mode,0,0)) {
        const auto render=audit_render_scope(expected.p,liveText.p,
            text->VirtualAddress,text->SizeOfRawData,
            static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(mod)));
        char line[224]{};
        sprintf_s(line,
            "decal_render_scope status=%s reason=%s failure_rva=0x%lx read_only=1",
            render.verified?"verified":"rejected",render.reason,render.failure_rva);
        log(line);
        if(render_original && !render.verified) return false;
        if(render_original) {
            const auto* verified=expected.p+render_begin_rva-text->VirtualAddress;
            if(!read(base+render_begin_rva,render_original->data(),render_original->size()) ||
                std::memcmp(render_original->data(),verified,render_original->size()))
                return false;
        }
    }
    if(!scope.ok){
        log("decal_preflight status=live_code_rejected scoped_audit=failed");
        return false;
    }
    const auto* verified=expected.p+begin_rva-text->VirtualAddress;
    // A second targeted live read prevents copying from an unchecked live range.
    if(!read(base+begin_rva,original.data(),original.size()) ||
        memcmp(original.data(),verified,original.size())) return false;
    log("decal_preflight live_text=scoped_match adddecal_fixups=9");
    return true;
}
}
namespace {
volatile LONG queued=0;
bool run_checks() noexcept {
    char line[256]{};
    const bool addfix=InterlockedCompareExchange(&active_mode,0,0)!=0;
    const bool renderfix=InterlockedCompareExchange(&render_fix_mode,0,0)!=0;
    if(!addfix && !renderfix) {
        log("decal_preflight status=rejected reason=no_fix_enabled");
        return false;
    }
    Module module(L"studiorender.dll");
    if(!module.h) {
        log("decal_preflight status=module_disappeared no_retry=1");
        return false;
    }
    const auto stability=observe_startup_threads();
    sprintf_s(line,"decal_fix event=startup_thread_stability result=%s samples=%u changes=%u threads=%u elapsed_ms=%llu",
        stability.reason,stability.samples,stability.changes,stability.threads,
        static_cast<unsigned long long>(stability.elapsed_ms));
    log(line);
    if(!stability.stable) {
        log("decal_fix status=rejected reason=startup_threads_unstable no_retry=1");
        return false;
    }
    Buffer raw(file_size); char hash[65]{};
    if(!caf_core::verifyDisk(module.h,expected_hash) ||
       !load_file(module.h,raw,file_size) || !digest(raw.p,file_size,hash)) {
        log("decal_preflight status=disk_read_or_size_rejected");
        return false;
    }
    sprintf_s(line,"decal_preflight studio_sha256=%s",hash);
    log(line);
    if(std::strcmp(hash,expected_hash)) {
        log("decal_preflight status=unknown_identity");
        return false;
    }
    Original original{};
    RenderOriginal render_original{};
    if(!relocated_text(module.h,raw.p,original,renderfix?&render_original:nullptr)) {
        log("decal_preflight status=live_code_rejected");
        return false;
    }

    // Verify an AddDecal clone before publication; it remains optional
    // independently of the render fix, but both must pass the framework gate.
    Buffer candidate(4096);
    if(addfix) {
        Code code{};
        if(!candidate.p || !build_clone(original,
            static_cast<DWORD>(reinterpret_cast<std::uintptr_t>(module.h)),
            static_cast<DWORD>(reinterpret_cast<std::uintptr_t>(candidate.p)),
            static_cast<DWORD>(reinterpret_cast<std::uintptr_t>(&prepare_from_stack)),code)) {
            log("decal_fix status=rejected reason=clone_failed");
            return false;
        }
        std::memcpy(candidate.p,code.data(),code.size());
        DWORD old_protection=0;
        if(!VirtualProtect(candidate.p,4096,PAGE_EXECUTE_READ,&old_protection) ||
           !FlushInstructionCache(GetCurrentProcess(),candidate.p,code.size())) {
            log("decal_fix status=rejected reason=clone_rx_failed");
            return false;
        }
    }
    // Pin the verified engine module before either executable pointer
    // is published. The plugin worker pins the CAF DLL separately.
    HMODULE pinned=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(module.h),&pinned) || pinned!=module.h) {
        log("decal_preflight status=rejected reason=module_pin_failed");
        return false;
    }
    bool add_ok=!addfix;
    if(addfix) {
        auto* entry=reinterpret_cast<unsigned char*>(module.h)+begin_rva;
        if(!caf_core::reserve("Decal",entry,8)) {
            log("decal_fix status=rejected reason=framework_ownership_conflict");
            return false;
        }
        const auto result=install_entry(entry,original,reinterpret_cast<Clone>(candidate.p));
        if(result.retain_clone) candidate.p=nullptr;
        add_ok=result.result!=InstallResult::rejected;
        if(add_ok) caf_core::commit("Decal",entry);
        else caf_core::cancel("Decal",entry);
        sprintf_s(line,"decal_fix status=%s reason=%s threads=%u retain_clone=%u entry=0x83e0",
            result.result==InstallResult::installed?"installed":
            result.result==InstallResult::installed_warning?"installed_warning":"rejected",
            result.reason,result.threads,result.retain_clone?1u:0u);
        log(line);
        if(!add_ok) return false;
    }

    bool render_ok=!renderfix;
#ifdef CAF_DECAL_RENDER_FIX
    if(renderfix) {
        Buffer render_candidate(4096);
        RenderCode render_code{};
        const auto module_base=static_cast<std::uint32_t>(
            reinterpret_cast<std::uintptr_t>(module.h));
        const auto clone_va=static_cast<std::uint32_t>(
            reinterpret_cast<std::uintptr_t>(render_candidate.p));
        const auto guard_va=static_cast<std::uint32_t>(
            reinterpret_cast<std::uintptr_t>(&native_cache_route_guard));
        if(!render_candidate.p || !build_render_clone(
            render_original,module_base,clone_va,guard_va,render_code)) {
            log("decal_render status=rejected reason=clone_failed");
            return false;
        }
        std::memcpy(render_candidate.p,render_code.data(),render_code.size());
        DWORD previous=0;
        if(!VirtualProtect(render_candidate.p,4096,PAGE_EXECUTE_READ,&previous) ||
           !FlushInstructionCache(GetCurrentProcess(),render_candidate.p,render_code.size())) {
            log("decal_render status=rejected reason=clone_rx_failed");
            return false;
        }
        auto* entry=reinterpret_cast<unsigned char*>(module.h)+render_begin_rva;
        if(!caf_core::reserve("Decal",entry,8)) {
            log("decal_render status=rejected reason=framework_ownership_conflict");
            return false;
        }
        const auto result=install_render_entry(
            entry,render_original,reinterpret_cast<DrawMultiBoneClone>(render_candidate.p));
        if(result.retain_clone) render_candidate.p=nullptr;
        render_ok=result.result!=InstallResult::rejected;
        if(render_ok) caf_core::commit("Decal",entry);
        else caf_core::cancel("Decal",entry);
        sprintf_s(line,
            "decal_render status=%s reason=%s threads=%u retain_clone=%u entry=0x4fa0",
            result.result==InstallResult::installed?"installed":
            result.result==InstallResult::installed_warning?"installed_warning":"rejected",
            result.reason,result.threads,result.retain_clone?1u:0u);
        log(line);
    }
#else
    if(renderfix) {
        log("decal_render status=rejected reason=render_fix_not_compiled");
        return false;
    }
#endif
    if(add_ok && render_ok)
        log("decal_preflight status=ready version=0.6.1-framework-v2");
    else log("decal_preflight status=partial_install_check_individual_hooks");
    return add_ok && render_ok;
}

DWORD WINAPI worker(void*) noexcept {
    log("decal_preflight event=worker_begin version=0.6.1-framework-v2");
    const bool installed=run_checks();
    if(owner) caf_core::finish(*owner,installed,
        installed?"installed":"verification_or_install_rejected_partial_possible");
    return 0;
}
void schedule_if_ready() noexcept {
    if(!owner || !InterlockedCompareExchange(&launched,0,0) ||
        !GetModuleHandleW(L"studiorender.dll")) return;
    if(InterlockedCompareExchange(&queued,1,0)!=0) return;
    if(!caf_core::begin(*owner)) return;
    // The loader callback need not be outside loader lock. Do not perform
    // hashing, file I/O or RX allocation synchronously on that callback.
    // Pin our own module for the single queued work item's lifetime.
    HMODULE self=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(&worker),&self)){
        log("decal_preflight status=worker_pin_failed");
        caf_core::finish(*owner,false,"worker_pin_failed");return;
    }
    if(!QueueUserWorkItem(&worker,nullptr,WT_EXECUTEDEFAULT)){
        log("decal_preflight status=worker_queue_failed");
        caf_core::finish(*owner,false,"worker_queue_failed");return;
    }
    caf_studio::logDiagnostic("decal_preflight event=worker_queued");
}
}
void configure(caf_core::Module* module,bool addfix,bool renderfix,bool audit) noexcept {
    owner=module;
    InterlockedExchange(&active_mode,addfix?1:0);
    InterlockedExchange(&render_fix_mode,renderfix?1:0);
    InterlockedExchange(&render_audit_mode,audit?1:0);
}
void observe_module(HMODULE module) noexcept {
    if(!owner || !module || module!=GetModuleHandleW(L"studiorender.dll")) return;
    if(!InterlockedExchange(&observed,1)){
        char line[180]{};
        sprintf_s(line,"decal_preflight event=studio_module_loaded after_launch=%ld module=%p tick=%llu",
            InterlockedCompareExchange(&launched,0,0),module,static_cast<unsigned long long>(GetTickCount64()));
        caf_studio::logDiagnostic(line);
    }
    schedule_if_ready();
}
void preflight() noexcept {
    if(!owner) return;
    if(InterlockedExchange(&launched,1)) return;
    char line[250]{};
    sprintf_s(line,"decal_preflight event=game_launch version=0.6.1-framework-v2 module_callback_seen=%ld tick=%llu",
        InterlockedCompareExchange(&observed,0,0),static_cast<unsigned long long>(GetTickCount64()));
    log(line);
    if(!GetModuleHandleW(L"studiorender.dll")){
        log("decal_preflight status=waiting_for_module");
        // Check again in case the callback arrived between the first check and logging.
    }
    schedule_if_ready();
}
}
