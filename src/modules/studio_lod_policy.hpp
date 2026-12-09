// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <cstddef>

namespace caf_studio_lod {
// Audited x86 DrawModelInfo_t and studiohwdata_t prefixes.
// These layouts are checked against two user-supplied Valve StudioRender binaries.
struct DrawInfoPrefix {
    std::uint32_t studioHdr;
    std::uint32_t hardwareData;
    std::uint32_t decals;
    std::int32_t skin, body, hitbox;
    std::uint32_t entity;
    std::int32_t lod;
};
struct HardwarePrefix {
    std::int32_t rootLod;
    std::int32_t numLods;
    std::uint32_t lods;
};
static_assert(offsetof(DrawInfoPrefix, hardwareData) == 4, "hardwareData offset");
static_assert(offsetof(DrawInfoPrefix, lod) == 0x1c, "lod offset");
static_assert(offsetof(HardwarePrefix, lods) == 8, "lod array offset");

enum class Reason : unsigned {
    Ok, UnreadableInfo, MissingHardware, UnreadableHardware,
    MissingLods, BadLodCount, BadRootLod, BadRequestedLod
};
inline Reason classify(bool infoRead, bool hardwareRead,
                       const DrawInfoPrefix& info, const HardwarePrefix& hw) noexcept {
    if (!infoRead) return Reason::UnreadableInfo;
    if (!info.hardwareData) return Reason::MissingHardware;
    if (!hardwareRead) return Reason::UnreadableHardware;
    if (!hw.lods) return Reason::MissingLods;
    // A high bound prevents overflow when calculating the 28-byte LOD stride.
    if (hw.numLods <= 0 || hw.numLods > 32) return Reason::BadLodCount;
    if (hw.rootLod < 0 || hw.rootLod >= hw.numLods) return Reason::BadRootLod;
    // StudioRender clamps lower LOD values up to m_RootLOD before the crashing read.
    const auto effective = info.lod < hw.rootLod ? hw.rootLod : info.lod;
    if (effective >= hw.numLods) return Reason::BadRequestedLod;
    return Reason::Ok;
}
inline const char* label(Reason reason) noexcept {
    switch (reason) {
        case Reason::Ok: return "ok";
        case Reason::UnreadableInfo: return "draw_info_unreadable";
        case Reason::MissingHardware: return "hardware_null";
        case Reason::UnreadableHardware: return "hardware_unreadable";
        case Reason::MissingLods: return "lod_array_null";
        case Reason::BadLodCount: return "lod_count_invalid";
        case Reason::BadRootLod: return "root_lod_invalid";
        case Reason::BadRequestedLod: return "requested_lod_invalid";
    }
    return "unknown";
}
}
