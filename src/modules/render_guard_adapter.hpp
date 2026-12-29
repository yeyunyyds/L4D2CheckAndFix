#pragma once
#include "render_guard_policy.hpp"
namespace caf_render {
// Batch owns an undo journal for ALL mutations since entry. It must
// remain valid through rollback, including after storage relocation.
template<class Batch> struct Pending {
    Batch& batch;
    bool committed=false;
    ~Pending() noexcept { if (!committed) batch.rollback(); }
    Pending(Batch& b) noexcept : batch(b) {}
    Pending(const Pending&)=delete;
    Pending& operator=(const Pending&)=delete;
    bool finish() {
        committed=batch.commit();
        return committed;
    }
};

// Failed reservations below capacity are possible. Never publish a null vertex.
template<class Batch>
bool flexBatch(const Options& o, Batch& b) {
    if (!o.flexVertex) return b.original();
    Pending<Batch> pending(b);
    for (auto key : b.keys()) {
        auto* vertex=b.lookup(key);
        auto route=flex(o,b.used(),b.capacity(),vertex!=nullptr);
        if (route==Decision::cancel) return false;
        if (route==Decision::allocate) vertex=b.reserve(key);
        if (!vertex || !b.write(key,*vertex)) return false;
    }
    return pending.finish();
}

// reserve() journals even partial mutations. Never cache storage across growth.
template<class Batch>
bool decalBatch(const Options& o, Batch& b) {
    if (!o.decalVertex) return b.original();
    Pending<Batch> pending(b);
    for (auto key : b.keys()) {
        auto slot=b.reserve(key);
        if (decal(o,slot,b.capacity(),b.hasStorage())==Decision::cancel ||
            !b.live(slot) || !b.write(key,slot)) return false;
    }
    return pending.finish();
}

// Caller must guarantee a synchronous batch and compatible worker context.
template<class Batch>
void shadowBatch(const Options& o, Batch& b) {
    if (!o.displacementShadow || !b.canRunInline()) { b.original(); return; }
    shadow(o,b.count(),[&]{b.original();},[&](std::uint32_t i){b.run(i);});
}
}
