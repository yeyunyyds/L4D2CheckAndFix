#pragma once
#include <cstdint>
namespace caf_render {
struct Options {
    bool flexVertex = false;
    bool decalVertex = false;
    bool displacementShadow = false;
};
enum class Decision { native, reuse, allocate, cancel };

// Caller supplies the capacity from a verified build. Existing vertices
// remain usable at saturation. Never publish a failed reservation.
constexpr Decision flex(const Options& o, std::uint32_t used,
                        std::uint32_t capacity, bool existing) noexcept {
    if (!o.flexVertex) return Decision::native;
    if (used > capacity || !capacity) return Decision::cancel;
    if (existing) return Decision::reuse;
    return used < capacity ? Decision::allocate : Decision::cancel;
}

// Validate each newly allocated node against the post-growth storage.
// Cancellation requires rollback of the whole pending decal, including tags.
constexpr Decision decal(const Options& o, std::uint32_t slot,
                         std::uint32_t capacity, bool storage) noexcept {
    if (!o.decalVertex) return Decision::native;
    return storage && slot < 0xffffu && slot < capacity
        ? Decision::reuse : Decision::cancel;
}

// Only synchronous displacement shadow batches can use this adapter.
template<class Native, class Item>
void shadow(const Options& o, std::uint32_t count, Native original, Item one) {
    if (!o.displacementShadow || count < 2) {
        original();
        return;
    }
    for (std::uint32_t i = 0; i < count; ++i) one(i);
}
}
