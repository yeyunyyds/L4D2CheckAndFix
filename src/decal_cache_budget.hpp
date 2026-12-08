#pragma once
// Offline research policy. No engine integration or memory access.
#include <cstdint>
namespace caf_decal {
struct CacheBudgetLimits {
    std::uint64_t slots;
    std::uint64_t max_entry_count;
    std::uint64_t max_index;
};
enum class CacheBudgetResult {
    accepted, invalid_cursor, insufficient_slots, count_unrepresentable,
    index_unrepresentable
};
// Reserve a contiguous, nonempty range, or leave the cursor unchanged.
// The index bound describes the last usable index, not the array length.
constexpr CacheBudgetResult reserve_cache_range(
    std::uint64_t& used, std::uint64_t count, CacheBudgetLimits limits) noexcept {
    if (used > limits.slots) return CacheBudgetResult::invalid_cursor;
    if (count == 0) return CacheBudgetResult::accepted;
    if (count > limits.max_entry_count) return CacheBudgetResult::count_unrepresentable;
    if (count > limits.slots - used) return CacheBudgetResult::insufficient_slots;
    if (used > limits.max_index || count - 1 > limits.max_index - used)
        return CacheBudgetResult::index_unrepresentable;
    used += count;
    return CacheBudgetResult::accepted;
}
}
