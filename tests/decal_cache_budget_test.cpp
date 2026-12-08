#include "decal_cache_budget.hpp"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <limits>
using namespace caf_decal;
int main() {
    using R = CacheBudgetResult;
    constexpr CacheBudgetLimits limits{100, 40, 79};
    std::uint64_t used = 0;
    assert(reserve_cache_range(used, 0, limits) == R::accepted && used == 0);
    assert(reserve_cache_range(used, 40, limits) == R::accepted && used == 40);
    assert(reserve_cache_range(used, 40, limits) == R::accepted && used == 80);
    assert(reserve_cache_range(used, 1, limits) == R::index_unrepresentable && used == 80);
    assert(reserve_cache_range(used, 0, limits) == R::accepted && used == 80);
    used = 0;
    assert(reserve_cache_range(used, 41, limits) == R::count_unrepresentable && used == 0);
    used = 99;
    assert(reserve_cache_range(used, 2, {100, 100, 100}) == R::insufficient_slots && used == 99);
    assert(reserve_cache_range(used, 1, {100, 100, 100}) == R::accepted && used == 100);
    assert(reserve_cache_range(used, 1, {100, 100, 100}) == R::insufficient_slots && used == 100);
    used = 101;
    assert(reserve_cache_range(used, 0, limits) == R::invalid_cursor && used == 101);
    constexpr auto max = (std::numeric_limits<std::uint64_t>::max)();
    used = max - 1;
    assert(reserve_cache_range(used, 2, {max, max, max}) == R::insufficient_slots && used == max - 1);
    assert(reserve_cache_range(used, 1, {max, max, max}) == R::accepted && used == max);
    assert(reserve_cache_range(used, 1, {max, max, max}) == R::insufficient_slots && used == max);
    std::puts("Offline cache budget policy: range, representation, atomic rejection and arithmetic passed");
}
