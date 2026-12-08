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

    // Actual EKU survivor topology (31 bodyparts, 48 meshes), read from
    // user-supplied MDL49/VVD4. Synthetic *all-mesh-reached* ordering only:
    // the model totals do not prove the runtime visited every mesh cache.
    constexpr std::uint32_t eku_mesh_verts[] = {
        4424,12013,3416,6516,5163,824,528,256,345,372,75,40,125,56,
        6452,1129,672,8072,3416,18418,821,396,12628,676,1521,2731,
        510,46,780,424,1710,5014,6116,960,960,11930,100,3713,354,
        11969,8479,19495,2803,56,6169,654,753,513
    };
    std::uint64_t raw_total=0, reserved=0, before_first_rejection=0;
    int first_rejection=-1;
    for(std::size_t i=0;i<sizeof(eku_mesh_verts)/sizeof(eku_mesh_verts[0]);++i){
        const std::uint64_t count=eku_mesh_verts[i];
        raw_total+=count;
        const auto before=reserved;
        const auto outcome=reserve_cache_range(reserved,count,{65536,65535,65535});
        if(outcome!=R::accepted && first_rejection<0){
            first_rejection=static_cast<int>(i);
            before_first_rejection=before;
            assert(outcome==R::insufficient_slots);
            assert(reserved==before); // reject without invalid cache cursor
        }
        assert(reserved<=65536);
    }
    assert(raw_total==174593 && first_rejection==19 && before_first_rejection==53894);
    std::puts("Offline cache budget policy: range, representation, atomic rejection and arithmetic passed");
}
