#include "gta6_hook.hpp"
#include <intrin.h>
#include <atomic>
#include <unordered_map>
#include <utility>

namespace {

struct Config {
    bool enabled = true;
    bool allow_hat_with_mask = true;
    bool allow_glasses_with_mask = true;
    bool allow_hat_with_glasses = true;
    bool allow_headphones_combo = true;
    bool debug_log = false;
};

enum class HeadSlot : uint8_t {
    None       = 0,
    Hat        = 1, // Hats, caps, beanies, helmets, visors
    Mask       = 2, // Masks, balaclavas, ski masks, half-masks, bandanas
    Glasses    = 3, // Shades, glasses, goggles
    Headphones = 4, // Headphones, headsets, over-ear earwear
};

struct CategoryConflictEntry {
    uint32_t categoryHash;    // +0x00
    uint32_t pad0;            // +0x04
    uint64_t unk8;            // +0x08
    uint32_t conflictsCap;    // +0x10
    uint32_t conflictsCount;  // +0x14
    uint32_t* conflictsData;  // +0x18
    uint64_t unk20;           // +0x20
};
static_assert(sizeof(CategoryConflictEntry) == 40, "CategoryConflictEntry must be 40 bytes");

struct HashSetU32 {
    uint32_t capacity;
    uint32_t count;
    uint32_t* buckets;
};

struct PatchedSlot {
    uint32_t* ptr;
    uint32_t origValue;
};

HMODULE g_self = nullptr;
std::wstring g_dir;
Config g_cfg;
gta6::Logger g_log;
gta6::GameImage g_img;
gta6::HookManager g_hooks;
std::atomic<bool> g_stopping{false};
std::atomic<int> g_logCount{0};
HANDLE g_thread = nullptr;

std::mutex g_patchMtx;
std::vector<PatchedSlot> g_patches;
CategoryConflictEntry* g_patchedTable = nullptr;
uint16_t g_patchedCount = 0;

using GetItemMetaFn  = const uint8_t*(*)(uint32_t zero, uint32_t itemHash);
using GetVarCatFn    = void(*)(uint32_t* outCat, uint32_t zero, uint32_t itemHash, uint32_t varHash);
using IsCompatibleFn = uint8_t(*)(uint32_t itemHash, uint32_t varHash, const HashSetU32* blocked, uint32_t newCatHash, uint8_t flag);

IsCompatibleFn g_origIsCompatible = nullptr;

const char* SlotName(HeadSlot s) {
    switch (s) {
        case HeadSlot::Hat:        return "Hat";
        case HeadSlot::Mask:       return "Mask";
        case HeadSlot::Glasses:    return "Glasses";
        case HeadSlot::Headphones: return "Headphones";
        default:                   return "Other";
    }
}

// Complete, verified 4-slot partition of all 45 GTA VI (build 1.0.2.1) head accessory categories
// extracted from the live 2,069-entry Category Conflict Table at RVA 0x0AB567F8.
// Same-slot conflicts are preserved so Hat replaces Hat, Mask replaces Mask, Glasses replace Glasses,
// Headphones replace Headphones; hair, facial hair, clothes, and full-body suits remain 100% untouched.
HeadSlot ClassifyCategory(uint32_t catHash) {
    switch (catHash) {
        // Slot 1: Hats / Caps / Beanies / Helmets / Visors (22 categories)
        case 0x9925C067u: // hats
        case 0x61D8263Eu: // caps (variation)
        case 0x119F1244u: // helmets
        case 0x00B19AC8u:
        case 0x23AC2E68u:
        case 0x28E4D6B1u:
        case 0x413206B0u:
        case 0x4BAA2031u: // visor / full helmet
        case 0x53CB1C5Bu:
        case 0x5438003Cu: // minimal headwear / visor
        case 0x8F3C8C41u:
        case 0x92DEC5FBu:
        case 0x94963F77u:
        case 0x96F19E96u: // low-brim hat / cap
        case 0xB0BE5649u:
        case 0xB6BA6E2Du:
        case 0xBB08BA88u: // helmet (goggles/ear-covering)
        case 0xC2CC64DAu: // helmet (moto/flight)
        case 0xE3390305u:
        case 0xE531555Au:
        case 0xE6B2C0ACu:
        case 0xF60651B8u:
            return HeadSlot::Hat;

        // Slot 2: Masks / Balaclavas / Ski Masks / Half-Masks / Bandanas (15 categories)
        case 0x7505EF42u: // masks
        case 0x32A8F717u: // ski mask / balaclava (variation)
        case 0xBF718B3Au: // ski mask / balaclava (base)
        case 0xB8F8D0AEu: // bandanas
        case 0x64BB5389u: // lower / minimal mask
        case 0x3C7B74FDu: // half-mask / face bandana
        case 0xE8557FB3u:
        case 0x9224B029u:
        case 0x9F21BEE6u:
        case 0x6A1BFB9Cu:
        case 0x835F2DA3u:
        case 0x1BB140AEu:
        case 0x4CFE5A18u:
        case 0x131AFE49u:
        case 0x27EF0B02u:
            return HeadSlot::Mask;

        // Slot 3: Glasses / Shades / Goggles (5 categories)
        case 0xD49A5421u: // shades
        case 0x7A4CDFC3u: // goggles
        case 0xD8AED89Du:
        case 0xAA762282u:
        case 0x3A58AEB3u:
            return HeadSlot::Glasses;

        // Slot 4: Headphones / Headsets / Over-Ear Earwear (3 categories)
        case 0xBCC9A791u: // headphones
        case 0x27E2D10Cu: // headphones (variation)
        case 0x62D32E3Du: // over-ear headphones
            return HeadSlot::Headphones;

        default:
            return HeadSlot::None;
    }
}

bool ShouldClearConflict(HeadSlot a, HeadSlot b) {
    if (a == HeadSlot::None || b == HeadSlot::None || a == b) return false;
    if (static_cast<uint8_t>(a) > static_cast<uint8_t>(b)) std::swap(a, b);
    if (a == HeadSlot::Hat  && b == HeadSlot::Mask)    return g_cfg.allow_hat_with_mask;
    if (a == HeadSlot::Mask && b == HeadSlot::Glasses) return g_cfg.allow_glasses_with_mask;
    if (a == HeadSlot::Hat  && b == HeadSlot::Glasses) return g_cfg.allow_hat_with_glasses;
    if (b == HeadSlot::Headphones)                     return g_cfg.allow_headphones_combo;
    return false;
}

uint32_t QueryItemCategory(uint32_t itemHash, uint32_t varHash = 0) {
    if (!g_img.base || itemHash == 0) return 0;
    __try {
        if (varHash != 0) {
            uint32_t outCat = 0;
            auto getVarCat = reinterpret_cast<GetVarCatFn>(g_img.base + gta6::rva::kGetVarCategory);
            getVarCat(&outCat, 0, itemHash, varHash);
            if (outCat != 0) return outCat;
        }
        auto getMeta = reinterpret_cast<GetItemMetaFn>(g_img.base + gta6::rva::kGetItemMeta);
        const uint8_t* meta = getMeta(0, itemHash);
        if (!meta) return 0;
        return *reinterpret_cast<const uint32_t*>(meta + 0x18);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool ReadTableHeader(CategoryConflictEntry*& outTable, uint16_t& outCount) {
    __try {
        outCount = *reinterpret_cast<const uint16_t*>(g_img.base + gta6::rva::kCatConflictTableCount);
        outTable = *reinterpret_cast<CategoryConflictEntry* const*>(g_img.base + gta6::rva::kCatConflictTablePtr);
        return outTable != nullptr && outCount >= 1000;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        outTable = nullptr;
        outCount = 0;
        return false;
    }
}

void RestoreSlotPtr(uint32_t* ptr, uint32_t origValue) {
    __try {
        if (ptr) *ptr = origValue;
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

int PatchTableUnderSeh(CategoryConflictEntry* table, uint16_t count,
                       std::vector<PatchedSlot>& outPatches,
                       int& patchedEntries, int& countHatMask,
                       int& countMaskGlasses, int& countHatGlasses, int& countHeadphones) {
    int patchedTotal = 0;
    __try {
        for (uint16_t i = 0; i < count; ++i) {
            auto& e = table[i];
            HeadSlot srcSlot = ClassifyCategory(e.categoryHash);
            if (srcSlot == HeadSlot::None || !e.conflictsData || e.conflictsCount > 4096) continue;

            int entryCleared = 0;
            for (uint32_t j = 0; j < e.conflictsCount; ++j) {
                uint32_t targetCat = e.conflictsData[j];
                if (targetCat == 0) continue;
                HeadSlot dstSlot = ClassifyCategory(targetCat);
                if (!ShouldClearConflict(srcSlot, dstSlot)) continue;

                outPatches.push_back({&e.conflictsData[j], targetCat});
                e.conflictsData[j] = 0; // AddConflictingCategories (0x142778000) skips 0 cleanly
                ++patchedTotal;
                ++entryCleared;

                HeadSlot lo = srcSlot, hi = dstSlot;
                if (static_cast<uint8_t>(lo) > static_cast<uint8_t>(hi)) std::swap(lo, hi);
                if (lo == HeadSlot::Hat && hi == HeadSlot::Mask)         ++countHatMask;
                else if (lo == HeadSlot::Mask && hi == HeadSlot::Glasses) ++countMaskGlasses;
                else if (lo == HeadSlot::Hat && hi == HeadSlot::Glasses)  ++countHatGlasses;
                else if (hi == HeadSlot::Headphones)                      ++countHeadphones;
            }

            if (entryCleared > 0) {
                ++patchedEntries;
                if (g_cfg.debug_log) {
                    g_log.Printf("  cat 0x%08X (%s): cleared %d / %u conflicts",
                        e.categoryHash, SlotName(srcSlot), entryCleared, e.conflictsCount);
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return patchedTotal;
}

bool PatchCategoryConflictTable() {
    std::lock_guard<std::mutex> lock(g_patchMtx);
    CategoryConflictEntry* table = nullptr;
    uint16_t count = 0;
    if (!ReadTableHeader(table, count)) return false;

    // Already patched this exact table instance
    if (g_patchedTable == table && g_patchedCount == count && !g_patches.empty()) {
        return true;
    }

    // If the game rebuilt/reloaded the table at a new address, drop stale patch pointers
    if (g_patchedTable != nullptr && (g_patchedTable != table || g_patchedCount != count)) {
        g_log.Printf("category conflict table reloaded (old=0x%llX/%u -> new=0x%llX/%u), re-patching...",
            static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(g_patchedTable)),
            static_cast<unsigned>(g_patchedCount),
            static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(table)),
            static_cast<unsigned>(count));
        g_patches.clear();
        g_patchedTable = nullptr;
        g_patchedCount = 0;
    }

    int patchedEntries = 0;
    int countHatMask = 0, countMaskGlasses = 0, countHatGlasses = 0, countHeadphones = 0;
    int patchedTotal = PatchTableUnderSeh(table, count, g_patches,
        patchedEntries, countHatMask, countMaskGlasses, countHatGlasses, countHeadphones);
    if (patchedTotal <= 0) {
        if (patchedTotal < 0) g_patches.clear();
        return false;
    }

    g_patchedTable = table;
    g_patchedCount = count;
    g_log.Printf("category conflict table patched: ptr=0x%llX count=%u -> cleared %d conflicts across %d head categories (Hat<->Mask=%d, Mask<->Glasses=%d, Hat<->Glasses=%d, Headphones=%d)",
        static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(table)),
        static_cast<unsigned>(count),
        patchedTotal, patchedEntries, countHatMask, countMaskGlasses, countHatGlasses, countHeadphones);
    return true;
}

void RestoreCategoryConflictTable() {
    std::lock_guard<std::mutex> lock(g_patchMtx);
    for (const auto& p : g_patches) {
        RestoreSlotPtr(p.ptr, p.origValue);
    }
    g_patches.clear();
    g_patchedTable = nullptr;
    g_patchedCount = 0;
}

// Optional diagnostic logger / secondary tag-rule safeguard on IsItemCompatible (RVA 0x02776EA0)
uint8_t DetourIsCompatible(uint32_t existingItemHash, uint32_t existingVarHash,
                           const HashSetU32* blocked, uint32_t newCatHash, uint8_t flag) {
    if (g_cfg.enabled && g_patchedTable == nullptr) {
        PatchCategoryConflictTable();
    }
    uint8_t orig = g_origIsCompatible(existingItemHash, existingVarHash, blocked, newCatHash, flag);
    if (!g_cfg.enabled || orig != 0) return orig;

    uint32_t existingCat = QueryItemCategory(existingItemHash, existingVarHash);
    HeadSlot sExisting = ClassifyCategory(existingCat);
    HeadSlot sNew      = ClassifyCategory(newCatHash);
    bool forceCompat   = ShouldClearConflict(sExisting, sNew);

    if (g_cfg.debug_log && g_logCount.load() < 120) {
        g_logCount.fetch_add(1);
        g_log.Printf("IsItemCompatible item=0x%08X var=0x%08X existingCat=0x%08X(%s) newCat=0x%08X(%s) flag=%u -> %s",
            existingItemHash, existingVarHash,
            existingCat, SlotName(sExisting),
            newCatHash, SlotName(sNew),
            static_cast<unsigned>(flag),
            forceCompat ? "FORCE_COMPAT(1)" : "KEEP_INCOMPAT(0)");
    }

    return forceCompat ? 1 : orig;
}

void LoadConfig() {
    gta6::SimpleToml toml;
    std::wstring cfgPath = g_dir + L"\\hat_mask_combo.toml";
    if (toml.Load(cfgPath)) {
        g_cfg.enabled                 = toml.GetBool("enabled", true);
        g_cfg.allow_hat_with_mask     = toml.GetBool("allow_hat_with_mask", true);
        g_cfg.allow_glasses_with_mask = toml.GetBool("allow_glasses_with_mask", true);
        g_cfg.allow_hat_with_glasses  = toml.GetBool("allow_hat_with_glasses", true);
        g_cfg.allow_headphones_combo  = toml.GetBool("allow_headphones_combo", true);
        g_cfg.debug_log               = toml.GetBool("debug_log", false);
    }
}

DWORD WINAPI InitThread(LPVOID) {
    LoadConfig();
    g_log.Open(g_dir + L"\\hat_mask_combo.log", true);
    g_log.Printf("Hat + Mask + Glasses Combo v1.3.1 loaded (enabled=%d, hat+mask=%d, glasses+mask=%d, hat+glasses=%d, headphones=%d, debug=%d)",
        g_cfg.enabled, g_cfg.allow_hat_with_mask, g_cfg.allow_glasses_with_mask,
        g_cfg.allow_hat_with_glasses, g_cfg.allow_headphones_combo, g_cfg.debug_log);

    if (!g_cfg.enabled) return 0;

    bool found = false;
    for (int i = 0; i < 360 && !g_stopping.load(); ++i) {
        if (gta6::FindGameImage(g_img)) { found = true; break; }
        Sleep(250);
    }
    if (!found) {
        g_log.Printf("ERROR: GTA 6 build 1.0.2.1 image not found");
        return 0;
    }

    g_log.Printf("found game image %s at 0x%llX", g_img.name, static_cast<unsigned long long>(g_img.base));
    if (g_hooks.Init(g_img.base, g_img.size)) {
        static const uint8_t kPrologueIsCompat[16] = {
            0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x83,0xEC,0x28
        };
        g_hooks.Install(g_img.base + gta6::rva::kIsItemCompatible, kPrologueIsCompat, sizeof(kPrologueIsCompat), 12,
                        reinterpret_cast<void*>(&DetourIsCompatible), &g_origIsCompatible, &g_log, "IsItemCompatible");
    }

    // Keep watching until the category conflict table loads (no premature timeout if the user
    // stays in the main menu or save load takes longer than 2.5 minutes) and re-patch if reloaded.
    bool loggedReady = false;
    while (!g_stopping.load()) {
        if (PatchCategoryConflictTable()) {
            if (!loggedReady) {
                loggedReady = true;
                g_log.Printf("ready! Hat + Mask + Glasses Combo is active automatically (no hotkeys, no beeps).");
                if (!g_cfg.debug_log) g_log.SetEnabled(false);
            }
            Sleep(2000);
        } else {
            Sleep(500);
        }
    }
    return 0;
}

} // namespace

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = hModule;
        g_dir = gta6::GetModuleDirectory(hModule);
        DisableThreadLibraryCalls(hModule);
        g_thread = CreateThread(nullptr, 0, InitThread, nullptr, 0, nullptr);
    } else if (reason == DLL_PROCESS_DETACH) {
        g_stopping.store(true);
        if (g_thread) {
            WaitForSingleObject(g_thread, 1500);
            CloseHandle(g_thread);
            g_thread = nullptr;
        }
        RestoreCategoryConflictTable();
        g_hooks.UninstallAll();
        g_log.Close();
    }
    return TRUE;
}
