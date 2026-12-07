#include "decal_preflight.hpp"
#include "decal_clone.hpp"
#include "decal_diff.hpp"
#include "decal_detour.hpp"
#include "decal_entry.hpp"
#include "decal_scratch.hpp"
#include "studio_log.hpp"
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
volatile LONG observed=0, launched=0, active_mode=0;
void log_l4n() noexcept {
    Module mod(L"left4neko.dll");
    if(!mod.h){log("decal_preflight l4n=missing");return;}
    wchar_t path[4096]{};
    const DWORD n=GetModuleFileNameW(mod.h,path,_countof(path));
    if(!n || n>=_countof(path)){log("decal_preflight l4n=path_failed");return;}
    File file(path); LARGE_INTEGER length{};
    if(file.h==INVALID_HANDLE_VALUE || !GetFileSizeEx(file.h,&length) || length.QuadPart<=0 ||
        length.QuadPart>64ll*1024*1024){log("decal_preflight l4n=read_failed");return;}
    const DWORD size=static_cast<DWORD>(length.QuadPart);
    Buffer raw(size); DWORD got=0; char hash[65]{};
    if(!raw.p || !ReadFile(file.h,raw.p,size,&got,nullptr) || got!=size || !digest(raw.p,size,hash)){
        log("decal_preflight l4n=hash_failed");return;
    }
    char line[160]{};
    sprintf_s(line,"decal_preflight l4n_sha256=%s size=%lu",hash,size);
    log(line);
}
bool relocated_text(HMODULE mod,const unsigned char* raw,Original& original) noexcept {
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
    // Compare the complete relocated .text with a bounded, read-only
    // difference report. Every unknown change still fails closed.
    unsigned char actual[4096]{};
    DiffReport report;
    for(DWORD pos=0;pos<text->SizeOfRawData;){
        const DWORD n=(text->SizeOfRawData-pos<sizeof(actual))?text->SizeOfRawData-pos:sizeof(actual);
        if(!read(base+text->VirtualAddress+pos,actual,n)) return false;
        report.feed(text->VirtualAddress+pos,expected.p+pos,actual,n);
        pos+=n;
    }
    const auto* verified=expected.p+begin_rva-text->VirtualAddress;
    if(report.total_bytes){
        char line[512]{};
        sprintf_s(line,
            "decal_diff summary bytes=%lu ranges=%lu recorded=%lu truncated=%u clone_bytes=%lu entry_bytes=%lu allocation_bytes=%lu rel32_site_bytes=%lu near_target_bytes=%lu decision=reject",
            report.total_bytes,report.total_ranges,report.stored_ranges,
            report.truncated()?1u:0u,report.clone_bytes,report.entry_bytes,
            report.allocation_bytes,report.callsite_bytes,report.near_target_bytes);
        log(line);
        constexpr char hex[]="0123456789ABCDEF";
        for(unsigned i=0;i<report.stored_ranges;++i){
            const auto& range=report.ranges[i];
            char before[sample_diff_bytes*2+1]{},after[sample_diff_bytes*2+1]{};
            for(unsigned j=0;j<range.sample_size;++j){
                before[2*j]=hex[range.expected[j]>>4];
                before[2*j+1]=hex[range.expected[j]&15];
                after[2*j]=hex[range.actual[j]>>4];
                after[2*j+1]=hex[range.actual[j]&15];
            }
            sprintf_s(line,
                "decal_diff range=%u rva=0x%lx length=%lu flags=0x%X sample_bytes=%u original=%s live=%s",
                i+1,range.first_rva,range.length,range.kind,
                static_cast<unsigned>(range.sample_size),before,after);
            log(line);
        }
        log("decal_diff flags=1:cloned_body 2:entry 4:allocation 8:direct_call_site 16:near_direct_target; proximity_is_not_dependency_proof");
        unsigned decoded_hooks=0,decoded_bytes=0;
        for(unsigned i=0;i<report.stored_ranges;++i){
            const auto rva=report.ranges[i].first_rva;
            if(rva<text->VirtualAddress || rva-text->VirtualAddress>text->SizeOfRawData-5)
                continue;
            const auto offset=rva-text->VirtualAddress;
            std::uint8_t actual5[5]{},before5[5]{};
            memcpy(before5,expected.p+offset,5);
            if(!read(base+rva,actual5,5)) continue;
            ObservedDetour detour{};
            if(!decode_observed_detour(static_cast<std::uint32_t>(reinterpret_cast<uintptr_t>(mod)),
                rva,before5,actual5,detour)) continue;
            ++decoded_hooks;decoded_bytes+=detour.changed_bytes;
            MEMORY_BASIC_INFORMATION mem{};
            const auto* target=reinterpret_cast<const void*>(static_cast<uintptr_t>(detour.destination));
            const auto queried=VirtualQuery(target,&mem,sizeof(mem))==sizeof(mem);
            const char* memory_type=!queried?"query_failed":
                mem.Type==MEM_IMAGE?"image":mem.Type==MEM_PRIVATE?"private":
                mem.Type==MEM_MAPPED?"mapped":"other";
            HMODULE owner=nullptr;
            bool has_owner=GetModuleHandleExW(
                GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(target),&owner)!=FALSE;
            char owner_name[144]="unknown";
            std::uint32_t owner_rva=0;
            if(has_owner){
                wchar_t wide_path[4096]{};
                const DWORD length=GetModuleFileNameW(owner,wide_path,_countof(wide_path));
                if(length && length<_countof(wide_path)){
                    const wchar_t* slash=wcsrchr(wide_path,L'\\');
                    const wchar_t* slash2=wcsrchr(wide_path,L'/');
                    const wchar_t* name=slash&&(!slash2||slash>slash2)?slash+1:slash2?slash2+1:wide_path;
                    if(!WideCharToMultiByte(CP_UTF8,0,name,-1,owner_name,sizeof(owner_name),nullptr,nullptr))
                        strcpy_s(owner_name,"encoding_failed");
                }
                owner_rva=detour.destination-static_cast<std::uint32_t>(reinterpret_cast<uintptr_t>(owner));
            }
            unsigned char destbytes[8]{};
            const bool dest_read=queried && mem.State==MEM_COMMIT && read(target,destbytes,sizeof(destbytes));
            constexpr char hex[]="0123456789ABCDEF";
            char target_prefix[17]="unreadable";
            if(dest_read){
                for(unsigned j=0;j<8;++j){
                    target_prefix[j*2]=hex[destbytes[j]>>4];
                    target_prefix[j*2+1]=hex[destbytes[j]&15];
                }
                target_prefix[16]=0;
            }
            sprintf_s(line,
                "decal_detour source_rva=0x%lx target=0x%08lx owner=%s owner_rva=0x%lx mem=%s changed=%u first8=%s",
                rva,detour.destination,owner_name,owner_rva,memory_type,
                detour.changed_bytes,target_prefix);
            log(line);
        }
        sprintf_s(line,
            "decal_detour summary hooks=%u reconstructed_changed_bytes=%u total_changed_bytes=%lu owner_does_not_prove_compatibility=1",
            decoded_hooks,decoded_bytes,report.total_bytes);
        log(line);

        log("decal_preflight status=live_code_rejected unknown_changes=1");
        return false;
    }
    // A second targeted live read prevents copying from an unchecked live range.
    if(!read(base+begin_rva,original.data(),original.size()) ||
        memcmp(original.data(),verified,original.size())) return false;
    log("decal_preflight live_text=match adddecal_fixups=9");
    return true;
}
}
namespace {
volatile LONG queued=0;
void run_checks() noexcept {
    char line[250]{};
    log_l4n();
    Module module(L"studiorender.dll");
    if(!module.h){log("decal_preflight status=module_disappeared no_retry=1");return;}
    // Only active experiments need a bounded stabilization window. No polling
    // after this worker completes; final identity checks follow this observation.
    if(InterlockedCompareExchange(&active_mode,0,0)){
        const auto stability=observe_startup_threads();
        sprintf_s(line,"decal_fix event=startup_thread_stability result=%s samples=%u changes=%u threads=%u elapsed_ms=%llu",
            stability.reason,stability.samples,stability.changes,stability.threads,
            static_cast<unsigned long long>(stability.elapsed_ms));
        log(line);
        if(!stability.stable){
            log("decal_fix status=rejected reason=startup_threads_unstable no_retry=1");
            return;
        }
    }
    Buffer raw(file_size); char hash[65]{};
    if(!load_file(module.h,raw,file_size) || !digest(raw.p,file_size,hash)){
        log("decal_preflight status=disk_read_or_size_rejected");return;
    }
    sprintf_s(line,"decal_preflight studio_sha256=%s",hash);log(line);
    if(strcmp(hash,expected_hash)){log("decal_preflight status=unknown_identity");return;}
    Original original{};
    if(!relocated_text(module.h,raw.p,original)){log("decal_preflight status=live_code_rejected");return;}
    Buffer candidate(4096); Code code{};
    if(!candidate.p || !build_clone(original,static_cast<DWORD>(reinterpret_cast<uintptr_t>(module.h)),
        static_cast<DWORD>(reinterpret_cast<uintptr_t>(candidate.p)),
        static_cast<DWORD>(reinterpret_cast<uintptr_t>(&prepare_from_stack)),code)){
        log("decal_preflight status=clone_rejected");return;
    }
    memcpy(candidate.p,code.data(),code.size());
    DWORD old=0;
    if(!VirtualProtect(candidate.p,4096,PAGE_EXECUTE_READ,&old) ||
       !FlushInstructionCache(GetCurrentProcess(),candidate.p,code.size())){
        log("decal_preflight status=rx_rejected");return;
    }
    // v0.4.3 is exclusively a read-only attribution probe even when a
    // legacy ActiveFix=1 configuration is still present. The full patch
    // transaction remains in source for subsequent independently gated work.
    log("decal_preflight status=ready clone_bytes=1411 mode=diff_attribution_read_only no_entry_patch=1");
    return;
#if defined(CAF_DECAL_ENABLE_LIVE_INSTALL) && CAF_DECAL_ENABLE_LIVE_INSTALL

    // Pin the verified engine module before publishing any executable pointer.
    HMODULE pinned=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
         reinterpret_cast<LPCWSTR>(module.h),&pinned) || pinned!=module.h){
        log("decal_fix status=rejected reason=module_pin_failed");return;
    }
    const auto result=install_entry(reinterpret_cast<unsigned char*>(module.h)+begin_rva,
         original,reinterpret_cast<Clone>(candidate.p));
    if(result.result!=InstallResult::rejected) candidate.p=nullptr; // process lifetime
    sprintf_s(line,"decal_fix status=%s reason=%s threads=%u entry=0x83e0",
        result.result==InstallResult::installed?"installed":
        result.result==InstallResult::installed_warning?"installed_warning":"rejected",
        result.reason,result.threads);
    log(line);
#endif
}
DWORD WINAPI worker(void*) noexcept {
    log("decal_preflight event=worker_begin version=0.4.4");
    run_checks();
    return 0;
}
void schedule_if_ready() noexcept {
    if(!InterlockedCompareExchange(&launched,0,0) ||
        !GetModuleHandleW(L"studiorender.dll")) return;
    if(InterlockedCompareExchange(&queued,1,0)!=0) return;
    // The loader callback need not be outside loader lock. Do not perform
    // hashing, file I/O or RX allocation synchronously on that callback.
    // Pin our own module for the single queued work item's lifetime.
    HMODULE self=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(&worker),&self)){
        log("decal_preflight status=worker_pin_failed");return;
    }
    if(!QueueUserWorkItem(&worker,nullptr,WT_EXECUTEDEFAULT)){
        log("decal_preflight status=worker_queue_failed");return;
    }
    caf_studio::logDiagnostic("decal_preflight event=worker_queued");
}
}
void set_active(bool active) noexcept {InterlockedExchange(&active_mode,active?1:0);}
void observe_module(HMODULE module) noexcept {
    if(!module || module!=GetModuleHandleW(L"studiorender.dll")) return;
    if(!InterlockedExchange(&observed,1)){
        char line[180]{};
        sprintf_s(line,"decal_preflight event=studio_module_loaded after_launch=%ld module=%p tick=%llu",
            InterlockedCompareExchange(&launched,0,0),module,static_cast<unsigned long long>(GetTickCount64()));
        caf_studio::logDiagnostic(line);
    }
    schedule_if_ready();
}
void preflight() noexcept {
    if(InterlockedExchange(&launched,1)) return;
    char line[250]{};
    sprintf_s(line,"decal_preflight event=game_launch version=0.4.4 module_callback_seen=%ld tick=%llu",
        InterlockedCompareExchange(&observed,0,0),static_cast<unsigned long long>(GetTickCount64()));
    log(line);
    if(!GetModuleHandleW(L"studiorender.dll")){
        log("decal_preflight status=waiting_for_module");
        // Check again in case the callback arrived between the first check and logging.
    }
    schedule_if_ready();
}
}
