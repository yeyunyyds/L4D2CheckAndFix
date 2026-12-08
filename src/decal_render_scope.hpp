#pragma once
// Exact x86 DrawMultiBoneDecals and five direct callee entry scope checks.
// This is a read-only extension to the existing full-image relocated-text
// audit, not a new hook. The caller supplies a verified SHA-pinned PE image.
#include "decal_render_clone.hpp"
#include <cstddef>
#include <cstdint>
#include <cstring>
namespace caf_decal {
struct RenderScopeAudit {
    bool verified=false;
    const char* reason="unverified";
    std::uint32_t failure_rva=0;
};
inline RenderScopeAudit audit_render_scope(const std::uint8_t* disk,
                                           const std::uint8_t* live,
                                           std::uint32_t text_rva,
                                           std::uint32_t text_size,
                                           std::uint32_t module) noexcept {
    if(!disk || !live || !module || !text_size)
        return {false,"invalid_input",0};
    const auto valid=[&](std::uint32_t rva,std::uint32_t length) noexcept {
        return rva>=text_rva &&
            static_cast<std::uint64_t>(rva)-text_rva+length<=text_size;
    };
    if(!valid(render_begin_rva,static_cast<std::uint32_t>(render_original_size)))
        return {false,"body_not_in_text",render_begin_rva};
    constexpr std::uint32_t call_bytes=32;
    for(const auto& c:render_calls)
        if(!valid(c.target,call_bytes))
            return {false,"callee_not_in_text",c.target};
    const auto offset=render_begin_rva-text_rva;
    if(std::memcmp(disk+offset,live+offset,render_original_size))
        return {false,"function_changed",render_begin_rva};
    for(const auto& c:render_calls)
        if(std::memcmp(disk+c.target-text_rva,live+c.target-text_rva,call_bytes))
            return {false,"callee_changed",c.target};
    RenderOriginal source{};
    std::memcpy(source.data(),live+offset,source.size());
    RenderCode candidate{};
    // Use the native builder as an independent x86 instruction-contract
    // check, with arbitrary nonzero clone/guard addresses and no execution.
    if(!build_render_clone(source,module,0x20000000u,0x30000000u,candidate))
        return {false,"clone_instruction_contract_failed",render_begin_rva};
    return {true,"verified",0};
}
}
