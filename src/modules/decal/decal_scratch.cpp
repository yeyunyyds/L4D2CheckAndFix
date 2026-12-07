#include "decal_scratch.hpp"
namespace caf_decal {
void* process_allocate(std::size_t bytes) noexcept {
    return HeapAlloc(GetProcessHeap(), 0, bytes);
}
void process_release(void* p) noexcept {
    HeapFree(GetProcessHeap(), 0, p);
}
std::uintptr_t prepare(Scratch& ctx, std::int32_t count,
                       std::uintptr_t headroom, bool known) noexcept {
    if (ctx.used) return 0;
    ctx.used = true;
    ctx.count = count;
    const auto d = decide(count, headroom, known);
    ctx.bytes = d.bytes;
    if (d.route == Route::skip) return 0;
    if (d.route == Route::native) { ctx.route = d.route; return 1; }
    if (!ctx.allocate || !ctx.release) return 0;
    const auto bytes = d.bytes ? d.bytes : 16u;
    void* p = ctx.allocate(static_cast<std::size_t>(bytes) + 15u);
    if (!p) return 0;
    const auto addr = reinterpret_cast<std::uintptr_t>(p);
    if (addr > UINTPTR_MAX - 15u) { ctx.release(p); return 0; }
    ctx.raw = p;
    ctx.route = Route::heap;
    return (addr + 15u) & ~std::uintptr_t(15u);
}
std::uintptr_t __cdecl prepare_from_stack(Scratch* ctx, std::int32_t count,
                                         std::uintptr_t original_esp) noexcept {
    const DWORD error = GetLastError();
    const auto* tib = reinterpret_cast<const NT_TIB*>(NtCurrentTeb());
    const auto low = reinterpret_cast<std::uintptr_t>(tib->StackLimit);
    const auto high = reinterpret_cast<std::uintptr_t>(tib->StackBase);
    // Current committed lower bound is deliberately conservative.
    const bool known = low != 0 && original_esp >= low && original_esp < high;
    const auto answer = ctx ? prepare(*ctx, count, known ? original_esp - low : 0, known) : 0;
    SetLastError(error);
    return answer;
}
void cleanup(Scratch& ctx) noexcept {
    const DWORD error = GetLastError();
    void* p = ctx.raw;
    ctx.raw = nullptr; // exactly one owner, repeated cleanup harmless
    if (p && ctx.release) {
        if (ctx.release == &process_release) ctx.cleanup_ok = HeapFree(GetProcessHeap(), 0, p) != FALSE;
        else ctx.release(p);
    }
    SetLastError(error);
}
// No C++ objects with destructors in this SEH frame (MSVC C2712).
// Do not catch or swallow game exceptions; finally only releases our buffer.
__declspec(noinline) void invoke(Clone clone, void* self, const Args& args, Scratch& scratch) {
    __try {
        clone(self, args.word[0], args.word[1], args.word[2], args.word[3],
              args.word[4], args.word[5], args.word[6], args.word[7],
              args.word[8], args.word[9], args.word[10], &scratch);
    } __finally {
        cleanup(scratch);
    }
}
}
