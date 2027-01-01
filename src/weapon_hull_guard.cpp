#include "weapon_hull_guard.hpp"
#include "core/runtime.hpp"
#include "weapon_hull_policy.hpp"
#include <cstdint>
#include <cstdio>
#include <cstring>

static_assert(sizeof(void*)==4,"x86 only");
namespace weapon_hull {
namespace {
Logger logger=nullptr;
bool enable_a=false,enable_b=false,attempt_a=false,attempt_b=false,installed_a=false,installed_b=false;
volatile LONG a_hits=0,b_hits=0,veh_hits=0;
std::uintptr_t a1_resume=0,a2_resume=0,a3_resume=0,a_velocity=0,a_cleanup=0,h_resume=0,h_exit=0,physics_base=0;
constexpr char server_hash[]="6c543884961f87b8a86cebfc980eabc8501b63387397f1ee583d9e32cecc9950";
constexpr char physics_hash[]="45aa54cd8907b62ba1e7798ed3b3a27575ba761b500968338dcdfbf3ee93327d";
constexpr char server_body[]=
"8b95e8feffff8d8d40ffffff51528bcfe823a1deff8bcee84cd9e1ff0f57c08d85b4feffff508bcef30f1185b4fefffff30f1185b8fefffff30f1185bcfeffffe803b7e1ff0f57c08d8db4feffff518bcef30f1185b4fefffff30f1185b8fefffff30f1185bcfeffffe8fab8e1ff8bcee83387deff8b8de4feffff8b168b92540300008d85f0feffff50518bceffd28d4594508d8df0feffff51e8f9692a008d55cc528d4594508d8d40ffffff51e8452a2a008d9560feffff528d45cc50e865232a00f30f1045d88b168b92d801000083c41c6a008d8560fefffff30f118584fefffff30f1045e8508d8d84fefffff30f118588fefffff30f1045f8518bcef30f11858cfeffffffd2";
constexpr char physics_body[]=
"558bec518b4508535657508bf1e8defffffff30f104628f30f5c46180f57c90f2fc88bf88bdff30f1145fc764c8d49008b4e30d945fc8b562403c98b4cca0c8b018b500451d91c2456ffd24f79148b450853508bcee876ffffff03f8781b8d5c3b01f30f104628f30f5c46180f57c90f2fc8f30f1145fc77b75f5e5b8be55dc20400";
void log(const char* s) noexcept {if(logger) logger(s);}
unsigned nibble(char c) noexcept {return c<='9'?c-'0':c-'a'+10;}
bool match(const unsigned char* p,const char* hex) noexcept {
    for(;*hex;hex+=2,++p) if(*p!=((nibble(hex[0])<<4)|nibble(hex[1]))) return false;
    return true;
}
bool image(HMODULE module,bool server) noexcept {
    auto b=reinterpret_cast<const unsigned char*>(module);
    auto d=reinterpret_cast<const IMAGE_DOS_HEADER*>(b);
    if(d->e_magic!=IMAGE_DOS_SIGNATURE || d->e_lfanew<64 || d->e_lfanew>4096) return false;
    auto n=reinterpret_cast<const IMAGE_NT_HEADERS32*>(b+d->e_lfanew);
    if(n->Signature!=IMAGE_NT_SIGNATURE || n->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386 ||
       n->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC) return false;
    if(server) return n->FileHeader.TimeDateStamp==0x6afccca0u && n->OptionalHeader.SizeOfImage==0x982000u &&
        match(b+0x247f08,server_body) && match(b+0x248011,"8bb62402000085f60f8413010000") &&
        match(b+0x248055,"0f57c08b8738010000") &&
        match(b+0x248132,"8b8dc0feffff8b018b506cffd2e98d050000");
    return n->FileHeader.TimeDateStamp==0x6a440dc8u && n->OptionalHeader.SizeOfImage==0x1b5000u &&
        match(b+0x10eea0,physics_body);
}
void __cdecl reportA(unsigned stage,const unsigned char* frame) noexcept {
    auto hit=InterlockedIncrement(&a_hits);
    if(hit>64) return;
    char s[420]{};
    // Stage-specific frame locals were already populated or poisoned by A1.
    // Record raw float bits rather than converting a potentially invalid float.
    const auto* m=stage==1?frame-0xc0:frame-0x34;
    const auto* n=stage==1?frame-0x110:frame-0x1a0;
    std::snprintf(s,sizeof(s),"[CAF weapon_hull] transform rejected stage=%u hit=%ld tid=%lu playerBone=%08X weaponBone=%08X matrix_ok=%u second_ok=%u matrix_pos_bits=%08X/%08X/%08X second_bits=%08X/%08X/%08X; fallback=skip_teleport_and_setposition\n",
        stage,hit,GetCurrentThreadId(),bits(frame-0x118),bits(frame-0x11c),
        matrix(m)?1u:0u,(stage==1?matrix(n):angles(n))?1u:0u,
        bits(m+12),bits(m+28),bits(m+44),
        bits(n+(stage==1?12:0)),bits(n+(stage==1?28:4)),bits(n+(stage==1?44:8)));
    log(s);
}
int __cdecl validateA(const unsigned char* frame,unsigned stage) noexcept {
    bool good=stage==1?(matrix(frame-0xc0)&&matrix(frame-0x110)):
        (matrix(frame-0x34)&&angles(frame-0x1a0));
    if(!good) reportA(stage,frame);
    return good?1:0;
}
// A2 skips MatrixAngles and A3 may reject its output. Never pass that
// local to SetPosition. Replay only the native object lookup and null
// branch. Both callers have already restored the native stack.
__declspec(naked) void rejectedPlacement() {
    __asm {
        mov esi,[esi+224h]
        test esi,esi
        jz noPhysics
        jmp dword ptr [a_velocity]
    noPhysics:
        jmp dword ptr [a_cleanup]
    }
}
// Only these two frame-local 48-byte output matrices are initialized.
// All registers and flags restored before replay of the displaced load.
__declspec(naked) void A1() {
    __asm {
        pushfd
        pushad
        cld
        mov eax,7fc00000h
        lea edi,[ebp-0c0h]
        mov ecx,12
        rep stosd
        lea edi,[ebp-110h]
        mov ecx,12
        rep stosd
        popad
        popfd
        mov edx,[ebp-118h]
        jmp dword ptr [a1_resume]
    }
}
// Original thiscall is replayed, then both outputs validated before MatrixInvert.
// Save complete legacy FP/SIMD state across the helper and logger.
__declspec(naked) void A2() {
    __asm {
        push eax
        push ecx
        mov ecx,esi
        call edx
        pushfd
        pushad
        mov ebx,esp
        sub esp,210h
        and esp,0fffffff0h
        fxsave [esp]
        push 1
        push ebp
        call validateA
        add esp,8
        fxrstor [esp]
        mov esp,ebx
        test eax,eax
        jz invalid
        popad
        popfd
        jmp dword ptr [a2_resume]
    invalid:
        popad
        popfd
        jmp rejectedPlacement
    }
}
// MatrixAngles has completed; the native 28 bytes of cdecl arguments
// must be discarded even when Teleport is skipped.
__declspec(naked) void A3() {
    __asm {
        pushfd
        pushad
        mov ebx,esp
        sub esp,210h
        and esp,0fffffff0h
        fxsave [esp]
        push 2
        push ebp
        call validateA
        add esp,8
        fxrstor [esp]
        mov esp,ebx
        test eax,eax
        jz invalid
        popad
        popfd
        add esp,1ch
        push 0
        jmp dword ptr [a3_resume]
    invalid:
        popad
        popfd
        add esp,1ch
        jmp rejectedPlacement
    }
}
// Read-only rare-path evidence. A readable slot is not proof of listener lifetime.
// Never dereference the candidate listener or modify the native event list.
void snapshot(const char* kind,const unsigned char* hull,std::uintptr_t fault_ip,
              std::uintptr_t fault_addr,std::uintptr_t fault_ecx,
              volatile LONG* hits) noexcept {
    auto hit=InterlockedIncrement(hits);
    if(hit>64) return;
    unsigned char copy[0x38]{};
    SIZE_T read=0;
    char s[768]{};
    if(ReadProcessMemory(GetCurrentProcess(),hull,copy,sizeof(copy),&read)&&read==sizeof(copy)) {
        unsigned short cap=0,free_idx=0;
        std::memcpy(&cap,copy+0x20,2);std::memcpy(&free_idx,copy+0x22,2);
        const auto count=bits(copy+0x34),first=bits(copy+0x30);
        const auto first_long=bits(copy+0x2c),table=bits(copy+0x24);
        const auto state=list(count,first,first_long,cap,table!=0);
        const char* state_name=state==ListState::empty?"canonical_empty":
            state==ListState::inconsistent?"inconsistent":"index_in_range";
        const char* slot_status="not_applicable";
        std::uint32_t slot_listener=0;
        std::uintptr_t slot_address=0;
        if(state==ListState::normal) {
            const auto offset=static_cast<std::uintptr_t>(first)*16u+12u;
            const auto max_addr=~static_cast<std::uintptr_t>(0);
            if(static_cast<std::uintptr_t>(table)>max_addr-offset-3u) {
                slot_status="address_overflow";
            } else {
                slot_address=static_cast<std::uintptr_t>(table)+offset;
                SIZE_T slot_read=0;
                if(ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(slot_address),
                    &slot_listener,sizeof(slot_listener),&slot_read)&&slot_read==sizeof(slot_listener)) {
                    slot_status=slot_listener?"readable_nonnull":"readable_null";
                } else {
                    slot_listener=0;
                    slot_status="unreadable";
                }
            }
        }
        std::snprintf(s,sizeof(s),"[CAF weapon_hull] %s hit=%ld tid=%lu hull=%p state=%s count=%u capacity=%u free=%u first=%08X first_long=%08X table=%08X min_bits=%08X hull_bits=%08X slot=%s slot_addr=%08X slot_listener=%08X fault_rva=%08X fault_addr=%08X fault_ecx=%08X\n",
            kind,hit,GetCurrentThreadId(),static_cast<const void*>(hull),state_name,count,
            static_cast<unsigned>(cap),static_cast<unsigned>(free_idx),first,first_long,
            table,bits(copy+0x28),bits(copy+0x18),slot_status,
            static_cast<unsigned>(slot_address),slot_listener,
            static_cast<unsigned>(fault_ip?fault_ip-physics_base:0),
            static_cast<unsigned>(fault_addr),static_cast<unsigned>(fault_ecx));
    } else std::snprintf(s,sizeof(s),"[CAF weapon_hull] %s hit=%ld tid=%lu hull=%p snapshot=unreadable fault_rva=%08X fault_addr=%08X fault_ecx=%08X\n",
        kind,hit,GetCurrentThreadId(),static_cast<const void*>(hull),
        static_cast<unsigned>(fault_ip?fault_ip-physics_base:0),
        static_cast<unsigned>(fault_addr),static_cast<unsigned>(fault_ecx));
    log(s);
}
int __cdecl rareHull(const unsigned char* hull) noexcept {
    unsigned short cap=0;std::memcpy(&cap,hull+0x20,2);
    auto state=list(bits(hull+0x34),bits(hull+0x30),bits(hull+0x2c),cap,bits(hull+0x24)!=0);
    const bool empty=state==ListState::empty;
    snapshot(empty?"empty_list_guard":"inconsistent_list_native_path",hull,0,0,0,&b_hits);
    return empty?1:0;
}
// Check at EACH iteration, before the original fld; the x87 stack is never
// left with an extra value on early exit. Only canonical empty lists return.
__declspec(naked) void Hull() {
    __asm {
        pushfd
        push eax
        cmp dword ptr [esi+34h],0
        je rare
        movzx eax,word ptr [esi+20h]
        cmp dword ptr [esi+34h],eax
        ja rare
        cmp dword ptr [esi+30h],eax
        jae rare
        cmp dword ptr [esi+24h],0
        je rare
        pop eax
        popfd
        jmp normal
    rare:
        pop eax
        popfd
        pushfd
        pushad
        mov ebx,esp
        sub esp,210h
        and esp,0fffffff0h
        fxsave [esp]
        push esi
        call rareHull
        add esp,4
        fxrstor [esp]
        mov esp,ebx
        test eax,eax
        jnz empty
        popad
        popfd
        jmp normal
    empty:
        popad
        popfd
        jmp dword ptr [h_exit]
    normal:
        mov ecx,[esi+30h]
        fld dword ptr [ebp-4]
        jmp dword ptr [h_resume]
    }
}
LONG CALLBACK observe(EXCEPTION_POINTERS* ep) noexcept {
    if(ep && ep->ExceptionRecord && ep->ContextRecord &&
       ep->ExceptionRecord->ExceptionCode==EXCEPTION_ACCESS_VIOLATION) {
        auto ip=reinterpret_cast<std::uintptr_t>(ep->ExceptionRecord->ExceptionAddress);
        if(ip==physics_base+0x10eedfu || ip==physics_base+0x10eee1u ||
           ip==physics_base+0x10eedbu) {
            auto c=ep->ContextRecord;
            const char* stage=ip==physics_base+0x10eedbu?"first_chance_av_slot_read":
                ip==physics_base+0x10eedfu?"first_chance_av_listener_vtable":"first_chance_av_vtable_method";
            const auto fault_addr=ep->ExceptionRecord->NumberParameters>=2?
                ep->ExceptionRecord->ExceptionInformation[1]:0;
            snapshot(stage,reinterpret_cast<const unsigned char*>(c->Esi),ip,fault_addr,c->Ecx,&veh_hits);
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
struct Patch {
    unsigned rva,offset,length;
    unsigned char original[8];
    void (*stub)();
    LONG64 before=0,after=0;
};
bool apply(unsigned char* base,Patch* p,unsigned count) noexcept {
    for(unsigned i=0;i<count;++i) {
        auto& x=p[i];
        if(std::memcmp(base+x.rva,x.original,8)!=0) return false;
        unsigned char bytes[8];std::memcpy(bytes,x.original,8);
        bytes[x.offset]=0xe9;
        auto displacement=static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(x.stub)-
            reinterpret_cast<std::uintptr_t>(base+x.rva+x.offset+5));
        std::memcpy(bytes+x.offset+1,&displacement,4);
        for(unsigned j=5;j<x.length;++j) bytes[x.offset+j]=0x90;
        std::memcpy(&x.before,x.original,8);std::memcpy(&x.after,bytes,8);
    }
    // Reserve exact compare-exchange windows before mutating any site.
    constexpr const char* owner="WeaponHull";
    unsigned reserved=0;
    for(;reserved<count;++reserved) {
        if(!caf_core::reserve(owner,base+p[reserved].rva,8))break;
    }
    if(reserved!=count) {
        while(reserved)caf_core::cancel(owner,base+p[--reserved].rva);
        return false;
    }
    HMODULE self=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(&apply),&self)) {
        for(unsigned i=0;i<count;++i)caf_core::cancel(owner,base+p[i].rva);
        return false;
    }
    auto start=base+p[0].rva;
    SIZE_T length=p[count-1].rva-p[0].rva+8;
    DWORD old=0;
    if(!VirtualProtect(start,length,PAGE_EXECUTE_READWRITE,&old)) {
        for(unsigned i=0;i<count;++i)caf_core::cancel(owner,base+p[i].rva);
        return false;
    }
    unsigned done=0;
    for(;done<count;++done) {
        auto& x=p[done];
        if(InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(base+x.rva),x.after,x.before)!=x.before) break;
    }
    bool success=done==count;
    bool rollbackClean=true;
    if(!success) {
        while(done) {
            auto& x=p[--done];
            if(InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(base+x.rva),x.before,x.after)!=x.after) {
                rollbackClean=false;
                log("[CAF weapon_hull] CRITICAL rollback conflict; exit process\n");
            }
        }
    }
    if(!FlushInstructionCache(GetCurrentProcess(),start,length)) log("[CAF weapon_hull] WARNING instruction cache flush failed; exit process\n");
    DWORD unused=0;
    if(!VirtualProtect(start,length,old,&unused)) log("[CAF weapon_hull] WARNING protection restore failed; exit process\n");
    for(unsigned i=0;i<count;++i) {
        const auto site=base+p[i].rva;
        if(success||!rollbackClean)caf_core::commit(owner,site);
        else caf_core::cancel(owner,site);
    }
    return success;
}
}
void configure(bool transform,bool hull,Logger output) noexcept {
    enable_a=transform;enable_b=hull;logger=output;
    log(transform?"[CAF weapon_hull] A enabled\n":"[CAF weapon_hull] A disabled\n");
    log(hull?"[CAF weapon_hull] B+C enabled\n":"[CAF weapon_hull] B+C disabled\n");
}
void install(HMODULE mod,bool server,DiskVerifier verify) {
    bool& attempted=server?attempt_a:attempt_b;
    if(attempted || !(server?enable_a:enable_b)) return;
    attempted=true;
    if(!mod || mod!=GetModuleHandleW(server?L"server.dll":L"vphysics.dll") ||
       !verify(mod,server?server_hash:physics_hash) || !image(mod,server)) {
        log(server?"[CAF weapon_hull] A rejected identity/live code\n":"[CAF weapon_hull] B+C rejected identity/live code\n");return;
    }
    auto base=reinterpret_cast<unsigned char*>(mod);
    auto address=reinterpret_cast<std::uintptr_t>(mod);
    if(server) {
        a1_resume=address+0x247f0e;a2_resume=address+0x247f97;
        a3_resume=address+0x247fdd;a_velocity=address+0x248055;a_cleanup=address+0x248132;
        Patch patches[]={
            {0x247f08,0,6,{0x8b,0x95,0xe8,0xfe,0xff,0xff,0x8d,0x8d},A1},
            {0x247f90,1,6,{0xff,0x50,0x51,0x8b,0xce,0xff,0xd2,0x8d},A2},
            {0x247fd8,0,5,{0x83,0xc4,0x1c,0x6a,0x00,0x8d,0x85,0x60},A3}
        };
        installed_a=apply(base,patches,3);
        log(installed_a?"[CAF weapon_hull] A installed at 247F08/247F91/247FD8 fallback=phase1\n":"[CAF weapon_hull] A patch rejected\n");
    } else {
        physics_base=address;h_resume=address+0x10eed6;h_exit=address+0x10ef19;
        Patch patch{0x10eed0,0,6,{0x8b,0x4e,0x30,0xd9,0x45,0xfc,0x8b,0x56},Hull};
        installed_b=apply(base,&patch,1);
        log(installed_b?"[CAF weapon_hull] B+C installed at 10EED0\n":"[CAF weapon_hull] B+C patch rejected\n");
        if(installed_b && !AddVectoredExceptionHandler(1,observe)) log("[CAF weapon_hull] first-chance observer unavailable\n");
    }
}
bool active(bool server) noexcept {return server?installed_a:installed_b;}
void reportLaunch() noexcept {
    if(enable_a && !installed_a) log("[CAF weapon_hull] A not installed at launch; module callback only\n");
    if(enable_b && !installed_b) log("[CAF weapon_hull] B+C not installed at launch; module callback only\n");
}
}
