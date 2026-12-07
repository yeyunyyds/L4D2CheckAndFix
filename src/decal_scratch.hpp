#pragma once
// Research-only: no hook installation or game memory writes.
#include <windows.h>
#include <cstdint>
#include <cstddef>
namespace caf_decal {
static_assert(sizeof(void*) == 4, "x86 only");
constexpr std::uint32_t max_bytes = 32u * 1024u * 1024u;
constexpr std::uint32_t small_bytes = 128u * 1024u;
constexpr std::uint32_t margin = 128u * 1024u;
enum class Route { skip, native, heap };
struct Decision { Route route; std::uint32_t bytes; };
constexpr Decision decide(std::int32_t count, std::uintptr_t headroom, bool known) noexcept {
    if (count < 0 || static_cast<std::uint32_t>(count) > max_bytes / 12u)
        return {Route::skip, 0};
    const auto bytes = (static_cast<std::uint32_t>(count) * 12u + 15u) & ~15u;
    if (bytes > max_bytes) return {Route::skip, 0};
    return {known && bytes <= small_bytes && headroom >= bytes + margin + 15u
            ? Route::native : Route::heap, bytes};
}
using Allocate = void* (*)(std::size_t) noexcept;
using Release = void (*)(void*) noexcept;
void* process_allocate(std::size_t bytes) noexcept;
void process_release(void* p) noexcept;
struct Scratch {
    Allocate allocate = &process_allocate;
    Release release = &process_release;
    void* raw = nullptr;
    Route route = Route::skip;
    std::uint32_t bytes = 0;
    std::int32_t count = 0;
    bool used = false;
    bool cleanup_ok = true;
    Scratch() = default;
    Scratch(const Scratch&) = delete;
    Scratch& operator=(const Scratch&) = delete;
};
// Return contract: 0=skip via engine cleanup, 1=native, otherwise aligned address.
// Caller owns the context and must call cleanup on all exit paths.
std::uintptr_t prepare(Scratch& ctx, std::int32_t count,
                       std::uintptr_t headroom, bool known) noexcept;
std::uintptr_t __cdecl prepare_from_stack(Scratch* ctx, std::int32_t count,
                                         std::uintptr_t original_esp) noexcept;
void cleanup(Scratch& ctx) noexcept;
// Private clone ABI only. Original public ABI stays unchanged.
using Clone = void (__thiscall*)(void*, std::uint32_t, std::uint32_t, std::uint32_t,
    std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t,
    std::uint32_t, std::uint32_t, std::uint32_t, Scratch*);
struct Args { std::uint32_t word[11]; };
void invoke(Clone clone, void* self, const Args& args, Scratch& scratch);
}
