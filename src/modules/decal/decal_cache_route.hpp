#pragma once
// Offline deterministic policy only: snapshot input, no engine memory reads.
// Not installed into the game. A live caller must separately validate all
// dictionary pointers, studiohdr, mesh, bones and pose *before* creating facts.
#include "decal_cache_budget.hpp"
#include <cstdint>
namespace caf_decal {
enum class DecalVertexRoute : unsigned char { cached, uncached, reject };
enum class DecalRouteReason : unsigned char {
    cache_safe, dictionary_missing, index_capacity,
    world_vertex_capacity, invalid_geometry, invalid_transform,
    invalid_cache_snapshot
};
struct DecalCacheFacts {
    bool valid_geometry = false; // mdl/header/tuple/mesh vertex pointer checked
    bool valid_transform = false; // bone indices, count, pose data checked
    bool dictionary_slot_exists = false;
    bool mesh_tag_current = false;
    std::uint32_t vertex_index = 0;
    std::uint32_t mesh_vertices = 0;
    std::uint32_t aggregate_reserved = 0;
    std::uint32_t world_vertices_used = 0;
    std::uint32_t cached_first_index = 0;
    std::uint32_t cached_extent = 0;
};
struct DecalRouteDecision {
    DecalVertexRoute route;
    DecalRouteReason reason;
};
constexpr DecalRouteDecision choose_decal_vertex_route(DecalCacheFacts f) noexcept {
    constexpr std::uint32_t slots = 65536;
    if (!f.valid_geometry || f.mesh_vertices == 0 ||
        f.vertex_index >= f.mesh_vertices)
        return {DecalVertexRoute::reject, DecalRouteReason::invalid_geometry};
    if (!f.valid_transform)
        return {DecalVertexRoute::reject, DecalRouteReason::invalid_transform};
    if (f.aggregate_reserved > slots)
        return {DecalVertexRoute::uncached, DecalRouteReason::invalid_cache_snapshot};
    if (f.world_vertices_used >= slots)
        return {DecalVertexRoute::uncached, DecalRouteReason::world_vertex_capacity};
    if (!f.dictionary_slot_exists)
        return {DecalVertexRoute::uncached, DecalRouteReason::dictionary_missing};
    if (f.mesh_tag_current) {
        // The real engine stores these mesh-local fields as unsigned shorts.
        // A fresh range cannot start past 65535; its entire mesh must fit.
        if (f.cached_extent != f.mesh_vertices ||
            f.cached_first_index >= slots ||
            f.cached_first_index > f.aggregate_reserved ||
            f.mesh_vertices > slots-f.cached_first_index ||
            f.cached_first_index+f.mesh_vertices > f.aggregate_reserved)
            return {DecalVertexRoute::uncached, DecalRouteReason::invalid_cache_snapshot};
        return {DecalVertexRoute::cached, DecalRouteReason::cache_safe};
    }
    std::uint64_t hypothetical = f.aggregate_reserved;
    const auto result = reserve_cache_range(hypothetical, f.mesh_vertices,
        CacheBudgetLimits{slots, slots-1, slots-1});
    if (result != CacheBudgetResult::accepted)
        return {DecalVertexRoute::uncached, DecalRouteReason::index_capacity};
    return {DecalVertexRoute::cached, DecalRouteReason::cache_safe};
}
}
