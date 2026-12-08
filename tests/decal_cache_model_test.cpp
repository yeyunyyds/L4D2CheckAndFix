#include "decal_cache_model.hpp"
#include <cassert>
#include <cstdio>
using namespace caf_decal;
int main() {
    using S = CacheStatus;
    SparseCacheModel<int> cache(2, 3);
    const CacheKey a{0,0,1}, b{0,1,1}, c{1,0,1};
    int out = -1;
    assert(cache.declare_mesh(a, 200000) == S::inactive);
    cache.begin();
    assert(cache.get(a, 0, out) == S::missing && out == -1);
    assert(cache.declare_mesh(a, 200000) == S::ok);
    assert(cache.declare_mesh(a, 200000) == S::ok && cache.mesh_count() == 1);
    assert(cache.declare_mesh(a, 1) == S::mismatch);
    assert(cache.declare_mesh(b, 1) == S::ok);
    assert(cache.declare_mesh(c, 1) == S::budget && cache.mesh_count() == 2);
    assert(cache.used() == 0);
    assert(cache.put(a, 200000, 2) == S::out_of_range);
    assert(cache.put(a, 199999, 7) == S::ok);
    assert(cache.put(a, 199999, 9) == S::ok && cache.used() == 1);
    assert(cache.get(a, 199999, out) == S::ok && out == 7);
    assert(cache.put(a, 0, 11) == S::ok);
    assert(cache.put(b, 0, 13) == S::ok);
    assert(cache.put(a, 1, 15) == S::budget && cache.used() == 3);
    assert(cache.get(b, 0, out) == S::ok && out == 13);
    assert(cache.get(a, 1, out) == S::missing && out == 13);
    cache.begin();
    assert(cache.used() == 0 && cache.mesh_count() == 0);
    assert(cache.get(a, 199999, out) == S::missing);
    assert(cache.declare_mesh(a, 0) == S::ok);
    assert(cache.put(a, 0, 1) == S::out_of_range);
    cache.reset();
    assert(cache.get(a, 0, out) == S::inactive);
    std::puts("Offline sparse cache model: lifecycle, key isolation, limits and reuse passed");
}
