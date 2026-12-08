#pragma once
// Standalone research model; no game ABI, memory access or runtime integration.
#include <cstdint>
#include <cstddef>
#include <map>
#include <new>
#include <utility>
namespace caf_decal {
struct CacheKey {
    std::uint32_t body, model, mesh;
    bool operator<(const CacheKey& b) const noexcept {
        if (body != b.body) return body < b.body;
        if (model != b.model) return model < b.model;
        return mesh < b.mesh;
    }
};
enum class CacheStatus { ok, inactive, missing, mismatch, out_of_range, budget, allocation_failed };
template<class Value> class SparseCacheModel {
    struct Mesh { std::uint32_t extent; std::map<std::uint32_t, Value> values; };
    std::map<CacheKey, Mesh> meshes_;
    std::size_t mesh_limit_, value_limit_, used_ = 0;
    bool active_ = false;
public:
    SparseCacheModel(std::size_t mesh_limit, std::size_t value_limit) noexcept
        : mesh_limit_(mesh_limit), value_limit_(value_limit) {}
    void reset() noexcept { meshes_.clear(); used_ = 0; active_ = false; }
    void begin() noexcept { reset(); active_ = true; }
    std::size_t used() const noexcept { return used_; }
    std::size_t mesh_count() const noexcept { return meshes_.size(); }
    CacheStatus declare_mesh(CacheKey key, std::uint32_t extent) {
        if (!active_) return CacheStatus::inactive;
        const auto it = meshes_.find(key);
        if (it != meshes_.end()) return it->second.extent == extent ? CacheStatus::ok : CacheStatus::mismatch;
        if (meshes_.size() >= mesh_limit_) return CacheStatus::budget;
        try { meshes_.emplace(key, Mesh{extent, {}}); }
        catch (const std::bad_alloc&) { return CacheStatus::allocation_failed; }
        return CacheStatus::ok;
    }
    CacheStatus put(CacheKey key, std::uint32_t index, const Value& value) {
        if (!active_) return CacheStatus::inactive;
        const auto it = meshes_.find(key);
        if (it == meshes_.end()) return CacheStatus::missing;
        auto& mesh = it->second;
        if (index >= mesh.extent) return CacheStatus::out_of_range;
        if (mesh.values.find(index) != mesh.values.end()) return CacheStatus::ok;
        if (used_ >= value_limit_) return CacheStatus::budget;
        try { mesh.values.emplace(index, value); }
        catch (const std::bad_alloc&) { return CacheStatus::allocation_failed; }
        ++used_;
        return CacheStatus::ok;
    }
    CacheStatus get(CacheKey key, std::uint32_t index, Value& value) const {
        if (!active_) return CacheStatus::inactive;
        const auto it = meshes_.find(key);
        if (it == meshes_.end()) return CacheStatus::missing;
        if (index >= it->second.extent) return CacheStatus::out_of_range;
        const auto hit = it->second.values.find(index);
        if (hit == it->second.values.end()) return CacheStatus::missing;
        value = hit->second;
        return CacheStatus::ok;
    }
};
}
