#pragma once
// Bounded, allocation-free, relaxed atomic runtime measurements.
// The original decal projection and memory policy are unchanged.
#include "decal_scratch.hpp"
#include <atomic>
#include <cstdint>

namespace caf_decal {
enum TelemetryEvent : unsigned {
    event_first_nonzero=1u, event_first_heap=2u, event_first_large=4u,
    event_first_skip=8u, event_cleanup_failure=16u, event_periodic=32u,
    event_peak_tier=64u, event_first_bypass=128u
};
constexpr std::uint32_t summary_interval=1024;
constexpr std::uint32_t peak_tier(std::uint32_t bytes) noexcept {
    return bytes>=16u*1024u*1024u?7u:
           bytes>=8u*1024u*1024u?6u:
           bytes>=4u*1024u*1024u?5u:
           bytes>=2u*1024u*1024u?4u:
           bytes>=1024u*1024u?3u:
           bytes>=512u*1024u?2u:
           bytes>small_bytes?1u:0u;
}
struct TelemetrySnapshot {
    std::uint32_t calls=0, completed=0, bypass=0;
    std::uint32_t zero_vertices=0, nonzero=0;
    std::uint32_t native=0, heap=0, skip=0, large=0, large_heap=0;
    std::uint32_t cleanup_failures=0, peak_vertices=0, peak_bytes=0;
};
struct TelemetryRecord {
    unsigned events=0;
    std::uint32_t calls=0, route_hits=0, large_hits=0;
};
class Telemetry final {
    std::atomic<std::uint32_t> calls_{0},completed_{0},bypass_{0};
    std::atomic<std::uint32_t> zeros_{0},nonzero_{0};
    std::atomic<std::uint32_t> native_{0},heap_{0},skip_{0},large_{0},large_heap_{0};
    std::atomic<std::uint32_t> cleanup_failures_{0},peak_vertices_{0},peak_bytes_{0},tier_{0};
    static void max_update(std::atomic<std::uint32_t>& field,std::uint32_t value) noexcept {
        auto old=field.load(std::memory_order_relaxed);
        while(value>old && !field.compare_exchange_weak(old,value,
              std::memory_order_relaxed,std::memory_order_relaxed)) {}
    }
public:
    Telemetry() noexcept=default;
    Telemetry(const Telemetry&)=delete;
    Telemetry& operator=(const Telemetry&)=delete;
    TelemetryRecord observe(const Scratch& ctx) noexcept {
        TelemetryRecord out{};
        out.calls=calls_.fetch_add(1,std::memory_order_relaxed)+1;
        if(out.calls%summary_interval==0) out.events|=event_periodic;
        if(!ctx.used){
            if(bypass_.fetch_add(1,std::memory_order_relaxed)==0) out.events|=event_first_bypass;
            return out;
        }
        completed_.fetch_add(1,std::memory_order_relaxed);
        if(ctx.count>0) {
            if(nonzero_.fetch_add(1,std::memory_order_relaxed)==0) out.events|=event_first_nonzero;
            max_update(peak_vertices_,static_cast<std::uint32_t>(ctx.count));
        } else if(ctx.count==0) {
            zeros_.fetch_add(1,std::memory_order_relaxed);
        }
        max_update(peak_bytes_,ctx.bytes);
        switch(ctx.route) {
        case Route::native:
            out.route_hits=native_.fetch_add(1,std::memory_order_relaxed)+1;
            break;
        case Route::heap:
            out.route_hits=heap_.fetch_add(1,std::memory_order_relaxed)+1;
            if(out.route_hits==1) out.events|=event_first_heap;
            break;
        default:
            out.route_hits=skip_.fetch_add(1,std::memory_order_relaxed)+1;
            if(out.route_hits==1) out.events|=event_first_skip;
            break;
        }
        if(ctx.bytes>small_bytes){
            out.large_hits=large_.fetch_add(1,std::memory_order_relaxed)+1;
            if(out.large_hits==1) out.events|=event_first_large;
            if(ctx.route==Route::heap) large_heap_.fetch_add(1,std::memory_order_relaxed);
        }
        const auto tier=peak_tier(ctx.bytes);
        auto old=tier_.load(std::memory_order_relaxed);
        while(tier>old){
            if(tier_.compare_exchange_weak(old,tier,std::memory_order_relaxed,
                                            std::memory_order_relaxed)){
                out.events|=event_peak_tier;break;
            }
        }
        if(!ctx.cleanup_ok){
            const auto failures=cleanup_failures_.fetch_add(1,std::memory_order_relaxed)+1;
            // First failure and powers of two, never a log per frame.
            if((failures&(failures-1u))==0) out.events|=event_cleanup_failure;
        }
        return out;
    }
    TelemetrySnapshot snapshot() const noexcept {
        constexpr auto order=std::memory_order_relaxed;
        return {
            calls_.load(order), completed_.load(order), bypass_.load(order),
            zeros_.load(order), nonzero_.load(order),
            native_.load(order), heap_.load(order), skip_.load(order),
            large_.load(order), large_heap_.load(order),
            cleanup_failures_.load(order), peak_vertices_.load(order), peak_bytes_.load(order)
        };
    }
};
}
