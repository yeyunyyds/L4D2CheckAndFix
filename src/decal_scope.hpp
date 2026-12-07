#pragma once
// Exact known engine build only. Scope verification does NOT prove all transitive dependencies.
#include "decal_clone.hpp"
#include <cstdint>
#include <cstddef>
namespace caf_decal {
constexpr unsigned max_external_detours=8, direct_target_prologue_bytes=32;
struct ScopeAudit { bool ok=false; const char* reason="unverified"; std::uint32_t failure_rva=0; unsigned detours=0,changed=0; };
using ExecutableTarget=bool(*)(std::uint32_t,void*) noexcept;
constexpr bool in_scope(std::uint32_t rva,std::uint32_t start,std::uint32_t size) noexcept {
    return static_cast<std::uint64_t>(rva)>=start && static_cast<std::uint64_t>(rva)<static_cast<std::uint64_t>(start)+size;
}
inline bool protected_rva(std::uint32_t rva) noexcept {
    if(in_scope(rva,begin_rva,static_cast<std::uint32_t>(original_size))) return true;
    for(auto c:calls) if(in_scope(rva,c.target,direct_target_prologue_bytes)) return true;
    return false;
}
inline ScopeAudit audit_scope(const std::uint8_t* disk,const std::uint8_t* live,
                             std::uint32_t text_rva,std::uint32_t size,std::uint32_t module,
                             ExecutableTarget check,void* userdata=nullptr) noexcept {
    if(!disk || !live || !size || !module || !check) return {false,"invalid_input",text_rva,0,0};
    ScopeAudit result{true,"verified",0,0,0};
    for(std::uint32_t i=0;i<size;){
        if(disk[i]==live[i]){++i;continue;}
        const auto rva=text_rva+i;
        if(protected_rva(rva)) return {false,"protected_code_changed",rva,result.detours,result.changed};
        if(size-i<5 || disk[i]!=0x55 || disk[i+1]!=0x8b || disk[i+2]!=0xec || live[i]!=0xe9)
            return {false,"unexpected_code_change",rva,result.detours,result.changed};
        if(result.detours>=max_external_detours)
            return {false,"too_many_external_detours",rva,result.detours,result.changed};
        unsigned changes=0;
        for(unsigned j=0;j<5;++j) {
            if(protected_rva(rva+j))
                return {false,"detour_overlaps_protected_code",rva+j,result.detours,result.changed};
            changes+=disk[i+j]!=live[i+j];
        }
        const auto destination=module+rva+5u+read32(live+i+1);
        if(!check(destination,userdata))
            return {false,"external_detour_target_not_executable",rva,result.detours,result.changed};
        result.changed+=changes;++result.detours;i+=5;
    }
    return result;
}
}
