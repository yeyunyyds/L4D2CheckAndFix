// SPDX-License-Identifier: MIT
#include "studio_lod_guard.hpp"
#include "studio_lod_policy.hpp"
#include "../core/runtime.hpp"
#include "../studio_log.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

static_assert(sizeof(void*) == 4, "x86 only");

namespace studio_lod_guard {
namespace {
using namespace caf_studio_lod;
using DrawFunction = void (__thiscall*)(void*, const void*, int, const void*, void*);

constexpr DWORD kDrawEntryRva = 0x6AA20;
constexpr DWORD kDrawSlotRva = 0x7F0E4;
constexpr DWORD kMaterialReadRva = 0x66913;
constexpr DWORD kDrawReturnRva = 0x6AB62;

// Relocation-free instruction signatures checked in two standard x86 DLL builds.
// This module does not support altered instruction layouts or occupied vtable slots.
constexpr unsigned char kEntrySignature[] = {
    0x55,0x8b,0xec,0x83,0xec,0x18,0x53,0x56,0x8b,0x75,0x08,
    0x8b,0x46,0x04,0x8b,0x00,0x57,0x8b,0xd9,0x39,0x46,0x1c,
    0x7d,0x03,0x89,0x46,0x1c
};
constexpr unsigned char kMaterialSignature[] = {
    0x8b,0x47,0x1c,0x8b,0x57,0x04,0x8d,0x0c,0xc5,0x00,0x00,
    0x00,0x00,0x2b,0xc8,0x8b,0x42,0x08,0x8b,0x4c,0x88,0x0c
};
constexpr unsigned char kReturnSignature[] = {0xc2,0x10,0x00};
std::atomic<void*> s_original{nullptr};
bool s_enabled = false;
volatile LONG s_skipped = 0;

bool copyReadable(const void* source, void* destination, SIZE_T size) noexcept {
    // No C++ unwind objects inside an SEH frame.
    __try {
        if (!source) return false;
        std::memcpy(destination, source, size);
        return true;
    } __except(GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION
               ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        return false;
    }
}

Reason inspect(const void* drawInfo, DrawInfoPrefix& info, HardwarePrefix& hardware) noexcept {
    if (!copyReadable(drawInfo, &info, sizeof(info))) return Reason::UnreadableInfo;
    if (!info.hardwareData) return Reason::MissingHardware;
    if (!copyReadable(reinterpret_cast<const void*>(static_cast<std::uintptr_t>(info.hardwareData)),
                      &hardware, sizeof(hardware))) return Reason::UnreadableHardware;
    return classify(true, true, info, hardware);
}

void modelName(std::uint32_t studioHdr, char (&output)[65]) noexcept {
    output[0] = '-';
    output[1] = 0;
    if (!studioHdr) return;
    struct Header {
        std::uint32_t magic;
        std::int32_t version;
        std::uint32_t checksum;
        unsigned char name[64];
        std::int32_t length;
    } header{};
    static_assert(sizeof(Header) == 80, "model header prefix");
    SIZE_T copied = 0;
    if (!ReadProcessMemory(GetCurrentProcess(),
                           reinterpret_cast<const void*>(static_cast<std::uintptr_t>(studioHdr)),
                           &header, sizeof(header), &copied) ||
        copied != sizeof(header) || header.magic != 0x54534449u ||
        header.length < static_cast<std::int32_t>(sizeof(header))) return;
    unsigned length = 0;
    for (unsigned char ch : header.name) {
        if (!ch) break;
        output[length++] = (ch >= 32 && ch < 127 && ch != '"' && ch != '\\')
            ? static_cast<char>(ch) : '?';
    }
    output[length] = 0;
}

void report(Reason reason, const DrawInfoPrefix& info,
            const HardwarePrefix& hw, int count) noexcept {
    const LONG hit = InterlockedIncrement(&s_skipped);
    if (hit > 16 && (hit & (hit - 1)) != 0) return;
    char name[65] {};
    modelName(info.studioHdr, name);
    char line[350] {};
    std::snprintf(line, sizeof(line),
        "studio_lod_guard event=skip_draw hit=%ld reason=%s model=\"%s\" "
        "instances=%d lod=%ld root_lod=%ld num_lods=%ld hardware=0x%08lX lods=0x%08lX",
        hit, label(reason), name, count, static_cast<long>(info.lod),
        static_cast<long>(hw.rootLod), static_cast<long>(hw.numLods),
        static_cast<unsigned long>(info.hardwareData),
        static_cast<unsigned long>(hw.lods));
    caf_studio::logDiagnostic(line, false);
}

void __fastcall hookedDraw(void* self, void*, const void* drawInfo, int count,
                           const void* instances, void* colorMeshes) {
    const DWORD savedError = GetLastError();
    DrawInfoPrefix info{};
    HardwarePrefix hw{};
    const Reason reason = inspect(drawInfo, info, hw);
    if (reason != Reason::Ok) {
        report(reason, info, hw, count);
        SetLastError(savedError);
        return; // Skip only the invalid static-prop draw batch.
    }
    SetLastError(savedError);
    const auto original = reinterpret_cast<DrawFunction>(
        s_original.load(std::memory_order_acquire));
    original(self, drawInfo, count, instances, colorMeshes);
}

bool verifyTarget(HMODULE module) noexcept {
    if (!module) return false;
    const auto* base = reinterpret_cast<const unsigned char*>(module);
    IMAGE_DOS_HEADER dos{};
    if (!copyReadable(base, &dos, sizeof(dos)) ||
        dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 64 ||
        dos.e_lfanew > 4096) return false;
    IMAGE_NT_HEADERS32 nt{};
    if (!copyReadable(base + dos.e_lfanew, &nt, sizeof(nt)) ||
        nt.Signature != IMAGE_NT_SIGNATURE ||
        nt.FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
        nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC ||
        nt.OptionalHeader.SizeOfImage < kDrawSlotRva + sizeof(void*) ||
        nt.OptionalHeader.SizeOfImage < kDrawReturnRva + sizeof(kReturnSignature)) return false;
    unsigned char entry[sizeof(kEntrySignature)]{};
    unsigned char material[sizeof(kMaterialSignature)]{};
    unsigned char result[sizeof(kReturnSignature)]{};
    void* slot = nullptr;
    return copyReadable(base + kDrawEntryRva, entry, sizeof(entry)) &&
        copyReadable(base + kMaterialReadRva, material, sizeof(material)) &&
        copyReadable(base + kDrawReturnRva, result, sizeof(result)) &&
        copyReadable(base + kDrawSlotRva, &slot, sizeof(slot)) &&
        std::memcmp(entry, kEntrySignature, sizeof(entry)) == 0 &&
        std::memcmp(material, kMaterialSignature, sizeof(material)) == 0 &&
        std::memcmp(result, kReturnSignature, sizeof(result)) == 0 &&
        slot == base + kDrawEntryRva;
}

bool replaceSlot(void** slot, DrawFunction original) noexcept {
    if (!slot || (reinterpret_cast<std::uintptr_t>(slot) & 3u) != 0 ||
        !original || !caf_core::reserve("StudioLODGuard", slot, sizeof(void*))) return false;
    DWORD oldProtect = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &oldProtect)) {
        caf_core::cancel("StudioLODGuard", slot);
        return false;
    }
    s_original.store(reinterpret_cast<void*>(original), std::memory_order_release);
    const auto prior = InterlockedCompareExchangePointer(
        slot, reinterpret_cast<void*>(&hookedDraw), reinterpret_cast<void*>(original));
    DWORD ignored = 0;
    const bool restored = VirtualProtect(slot, sizeof(void*), oldProtect, &ignored) != FALSE;
    if (!restored) caf_studio::logDiagnostic(
        "studio_lod_guard status=warning reason=protection_restore_failed");
    if (prior == reinterpret_cast<void*>(original)) {
        caf_core::commit("StudioLODGuard", slot);
        return true;
    }
    caf_core::cancel("StudioLODGuard", slot);
    return false;
}
} // namespace

void configure(bool enabled) noexcept { s_enabled = enabled; }

bool tryInstall(HMODULE module) noexcept {
    if (!s_enabled || !module || module != GetModuleHandleW(L"studiorender.dll")) return false;
    const DWORD savedError = GetLastError();
    if (!verifyTarget(module)) {
        caf_studio::logDiagnostic(
            "studio_lod_guard status=rejected reason=unexpected_machine_code_or_slot");
        SetLastError(savedError);
        return false;
    }
    // Keep both the target DLL and the callback DLL resident while the vtable is patched.
    HMODULE held = nullptr;
    HMODULE own = nullptr;
    if (!GetModuleHandleExW(0, L"studiorender.dll", &held) || held != module) {
        if (held) FreeLibrary(held);
        SetLastError(savedError);
        return false;
    }
    if (!GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(&hookedDraw), &own)) {
        FreeLibrary(held);
        SetLastError(savedError);
        return false;
    }
    auto* base = reinterpret_cast<unsigned char*>(module);
    const bool ok = replaceSlot(
        reinterpret_cast<void**>(base + kDrawSlotRva),
        reinterpret_cast<DrawFunction>(base + kDrawEntryRva));
    if (!ok) FreeLibrary(held);
    caf_studio::logDiagnostic(ok
        ? "studio_lod_guard status=installed slot_rva=0x7F0E4 entry_rva=0x6AA20 action=skip_invalid_draw"
        : "studio_lod_guard status=rejected reason=slot_race_or_ownership_conflict");
    SetLastError(savedError);
    return ok;
}

#ifdef CAF_STUDIO_LOD_TEST
bool testInstallSlot(void** slot, DrawModel original) noexcept {
    return replaceSlot(slot, original);
}
#endif
} // namespace studio_lod_guard
