#include "decal_cache_route.hpp"
#include <cassert>
#include <cstdio>
using namespace caf_decal;

static DecalCacheFacts facts(std::uint32_t used, std::uint32_t count,
                             std::uint32_t index = 0) {
    DecalCacheFacts f{};
    f.valid_geometry = f.valid_transform = f.dictionary_slot_exists = true;
    f.mesh_tag_current = false;
    f.aggregate_reserved = used;
    f.mesh_vertices = count;
    f.vertex_index = index;
    f.world_vertices_used = 0;
    return f;
}
int main() {
    using V = DecalVertexRoute;
    using R = DecalRouteReason;
    auto check = [](DecalCacheFacts f, V route, R reason) {
        const auto d=choose_decal_vertex_route(f);
        assert(d.route==route && d.reason==reason);
    };
    // Four largest distinct bodypart mesh groups from original EKU Zoey:
    // 19495+18418+15743+13700=67356. If all four cache in one draw,
    // the fourth would exceed 65536 even though each mesh individually fits.
    check(facts(0,19495,19494),V::cached,R::cache_safe);
    check(facts(19495,18418,18417),V::cached,R::cache_safe);
    check(facts(37913,15743,15742),V::cached,R::cache_safe);
    check(facts(53656,13700,11881),V::uncached,R::index_capacity);
    check(facts(53894,18418),V::uncached,R::index_capacity);
    check(facts(0,65535,0),V::cached,R::cache_safe);
    check(facts(0,65536,0),V::uncached,R::index_capacity);
    check(facts(65535,1),V::cached,R::cache_safe);
    check(facts(65536,1),V::uncached,R::index_capacity);
    check(facts(65537,1),V::uncached,R::invalid_cache_snapshot);
    check(facts(10,0),V::reject,R::invalid_geometry);
    check(facts(10,10,10),V::reject,R::invalid_geometry);
    {
        auto f=facts(10,10);
        f.valid_geometry=false;
        check(f,V::reject,R::invalid_geometry);
        f.valid_geometry=true;
        f.valid_transform=false;
        check(f,V::reject,R::invalid_transform);
    }
    {
        auto f=facts(0,19495,300);
        f.dictionary_slot_exists=false;
        check(f,V::uncached,R::dictionary_missing);
    }
    {
        auto f=facts(60000,1000,999);
        f.mesh_tag_current=true;
        f.cached_first_index=59000;
        f.cached_extent=1000;
        check(f,V::cached,R::cache_safe);
        f.cached_first_index=65000;
        check(f,V::uncached,R::invalid_cache_snapshot);
        f.cached_first_index=59000;
        f.cached_extent=900;
        check(f,V::uncached,R::invalid_cache_snapshot);
        f.cached_extent=1000;
        f.world_vertices_used=65536;
        check(f,V::uncached,R::world_vertex_capacity);
    }
    std::puts("Offline Decal cached/direct/reject routing: boundary and validity passed");
}
