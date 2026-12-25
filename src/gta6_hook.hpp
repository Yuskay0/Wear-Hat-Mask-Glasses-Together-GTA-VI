#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#include <cstdint>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <string>
#include <vector>
#include <mutex>
#include <fstream>
#include <algorithm>
#include <cctype>

#pragma comment(lib, "psapi.lib")

namespace gta6 {

// Build 1.0.2.1 (Xbox Series X / VODKA / VISE / larp)
static constexpr uint32_t kExpectedImageSize = 0x0B06D000u;
static constexpr uint32_t kExpectedTimestamp = 0x6AF783D4u;

// Verified RVAs for build 1.0.2.1
namespace rva {
    static constexpr uintptr_t kPedPoolPtr             = 0x0ABB6918;
    static constexpr uintptr_t kIsPlayerById           = 0x04E52850;
    static constexpr uintptr_t kIsCutscenePlaying      = 0x01D7B350;

    // Keep Hat & Glasses (all 5 engine prop knock-off functions + indoor strip)
    static constexpr uintptr_t kKnockPropD520          = 0x027AD520;
    static constexpr uintptr_t kKnockProp1             = 0x027ADA50;
    static constexpr uintptr_t kKnockProp2             = 0x027ADD20;
    static constexpr uintptr_t kKnockProp3             = 0x027ADFF0;
    static constexpr uintptr_t kKnockProp4             = 0x027AE2C0;
    static constexpr uintptr_t kRemoveRestrictedOutfit = 0x027C62F0;
    static constexpr uintptr_t kRemoveOutfitTagged     = 0x05B76850;

    // Hat + Mask + Glasses Combo (Category Exclusion / Compatibility Engine)
    static constexpr uintptr_t kGetItemMeta            = 0x00065FB0; // void*(uint32_t zero, uint32_t itemHash) -> +0x18 = categoryHash
    static constexpr uintptr_t kGetVarCategory         = 0x03E49490; // void(uint32_t* outCat, uint32_t zero, uint32_t itemHash, uint32_t varHash)
    static constexpr uintptr_t kCatConflictTablePtr    = 0x0AB567F8; // CategoryConflictEntry*
    static constexpr uintptr_t kCatConflictTableCount  = 0x0AB56800; // uint16_t
    static constexpr uintptr_t kAddConflictingCats     = 0x02778000; // void(uint32_t catHash, HashSetU32* outSet)
    static constexpr uintptr_t kIsItemCompatible       = 0x02776EA0; // uint8_t(u32 item, u32 var, HashSetU32* blocked, u32 newCat, u8 flag)

    // Outfit collection helpers
    static constexpr uintptr_t kRemoveItemFromColl     = 0x02777040;
    static constexpr uintptr_t kRemoveItemsByTag       = 0x01AD8AB0;
    static constexpr uintptr_t kCoreInsertOutfit       = 0x01D8E120;
    static constexpr uintptr_t kInvEquipCore           = 0x02ED7000;
    static constexpr uintptr_t kInvUnequipInner        = 0x03EA4C40;
}

class Logger {
public:
    void Open(const std::wstring& path, bool enabled = true) {
        std::lock_guard<std::mutex> lock(mtx_);
        enabled_ = enabled;
        path_ = path;
        if (file_) {
            fclose(file_);
            file_ = nullptr;
        }
        if (enabled_) {
            _wfopen_s(&file_, path.c_str(), L"w");
        }
    }

    void SetEnabled(bool enabled) {
        std::lock_guard<std::mutex> lock(mtx_);
        enabled_ = enabled;
        if (enabled_ && !file_ && !path_.empty()) {
            _wfopen_s(&file_, path_.c_str(), L"a");
        }
    }

    void Close() {
        std::lock_guard<std::mutex> lock(mtx_);
        if (file_) {
            fclose(file_);
            file_ = nullptr;
        }
    }

    void Printf(const char* fmt, ...) {
        std::lock_guard<std::mutex> lock(mtx_);
        if (!enabled_ || !file_) return;
        DWORD tick = GetTickCount();
        fprintf(file_, "[%u] ", static_cast<unsigned>(tick));
        va_list ap;
        va_start(ap, fmt);
        vfprintf(file_, fmt, ap);
        va_end(ap);
        fputc('\n', file_);
        fflush(file_);
    }

private:
    std::mutex mtx_;
    FILE* file_ = nullptr;
    std::wstring path_;
    bool enabled_ = false;
};

inline std::wstring GetModuleDirectory(HMODULE mod) {
    wchar_t buf[MAX_PATH] = {};
    DWORD len = GetModuleFileNameW(mod, buf, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return L".";
    std::wstring s(buf, len);
    size_t pos = s.find_last_of(L"\\/");
    return (pos == std::wstring::npos) ? L"." : s.substr(0, pos);
}

inline std::string Trim(std::string s) {
    auto is_ws = [](unsigned char c) { return std::isspace(c) != 0; };
    while (!s.empty() && is_ws(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && is_ws(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

inline std::string ToLower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// Simple flat TOML key=value parser (strips comments, quotes)
class SimpleToml {
public:
    bool Load(const std::wstring& path) {
        entries_.clear();
        std::ifstream f(path);
        if (!f.is_open()) return false;
        std::string line;
        while (std::getline(f, line)) {
            // Strip # comment outside quotes
            bool in_q = false;
            for (size_t i = 0; i < line.size(); ++i) {
                if (line[i] == '"') in_q = !in_q;
                else if (line[i] == '#' && !in_q) {
                    line.resize(i);
                    break;
                }
            }
            line = Trim(line);
            if (line.empty() || line[0] == '[') continue;
            size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string key = ToLower(Trim(line.substr(0, eq)));
            std::string val = Trim(line.substr(eq + 1));
            if (val.size() >= 2 && val.front() == '"' && val.back() == '"') {
                val = val.substr(1, val.size() - 2);
            }
            entries_.push_back({key, val});
        }
        return true;
    }

    bool GetBool(const char* key, bool def) const {
        std::string k = ToLower(key);
        for (const auto& kv : entries_) {
            if (kv.first == k) {
                std::string v = ToLower(kv.second);
                if (v == "true" || v == "1" || v == "yes" || v == "on") return true;
                if (v == "false" || v == "0" || v == "no" || v == "off") return false;
            }
        }
        return def;
    }

    std::string GetString(const char* key, const char* def) const {
        std::string k = ToLower(key);
        for (const auto& kv : entries_) {
            if (kv.first == k) return kv.second;
        }
        return def;
    }

private:
    std::vector<std::pair<std::string, std::string>> entries_;
};

inline int ParseVirtualKey(const std::string& name, int fallback) {
    std::string s = ToLower(Trim(name));
    if (s.empty() || s == "none" || s == "off") return 0;
    if (s.size() >= 2 && s[0] == 'f') {
        int n = atoi(s.c_str() + 1);
        if (n >= 1 && n <= 24) return VK_F1 + (n - 1);
    }
    if (s.size() == 1 && s[0] >= 'a' && s[0] <= 'z') return 'A' + (s[0] - 'a');
    if (s.size() == 1 && s[0] >= '0' && s[0] <= '9') return '0' + (s[0] - '0');
    if (s == "insert" || s == "ins") return VK_INSERT;
    if (s == "delete" || s == "del") return VK_DELETE;
    if (s == "home") return VK_HOME;
    if (s == "end") return VK_END;
    if (s == "pageup" || s == "pgup") return VK_PRIOR;
    if (s == "pagedown" || s == "pgdn") return VK_NEXT;
    if (s.rfind("0x", 0) == 0) {
        return static_cast<int>(strtol(s.c_str() + 2, nullptr, 16));
    }
    int num = atoi(s.c_str());
    return num > 0 ? num : fallback;
}

struct GameImage {
    uintptr_t base = 0;
    uint32_t size = 0;
    uint32_t timestamp = 0;
    char name[MAX_PATH] = {};
};

inline bool CheckPeHeader(HMODULE mod, uint32_t& outSize, uint32_t& outTimestamp) {
    __try {
        auto* base = reinterpret_cast<const uint8_t*>(mod);
        auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
        if (dos->e_lfanew <= 0 || dos->e_lfanew > 0x1000) return false;
        auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
        if (nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return false;
        outSize = nt->OptionalHeader.SizeOfImage;
        outTimestamp = nt->FileHeader.TimeDateStamp;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

inline bool FindGameImage(GameImage& out) {
    HMODULE mods[1024];
    DWORD needed = 0;
    if (!EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &needed)) {
        return false;
    }
    DWORD count = std::min<DWORD>(needed / sizeof(HMODULE), 1024);
    for (DWORD i = 0; i < count; ++i) {
        uint32_t imgSize = 0, ts = 0;
        if (!CheckPeHeader(mods[i], imgSize, ts)) continue;
        if (imgSize == kExpectedImageSize && ts == kExpectedTimestamp) {
            out.base = reinterpret_cast<uintptr_t>(mods[i]);
            out.size = imgSize;
            out.timestamp = ts;
            GetModuleBaseNameA(GetCurrentProcess(), mods[i], out.name, MAX_PATH);
            return true;
        }
    }
    return false;
}

// Near-memory 5-byte E9 hook manager (zero external dependencies)
class HookManager {
public:
    bool Init(uintptr_t imageBase, uint32_t imageSize) {
        if (slab_) return true;
        // Allocate a 4KB RWX slab within +-1.5GB of imageBase so E9 rel32 always reaches
        const uintptr_t step = 0x10000;
        const uintptr_t maxDist = 0x60000000; // 1.5 GB
        uintptr_t startUp = (imageBase + imageSize + step - 1) & ~(step - 1);
        for (uintptr_t addr = startUp; addr < startUp + maxDist; addr += step) {
            void* p = VirtualAlloc(reinterpret_cast<void*>(addr), 0x1000,
                                   MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
            if (p) {
                slab_ = reinterpret_cast<uint8_t*>(p);
                slabSize_ = 0x1000;
                slabUsed_ = 0;
                return true;
            }
        }
        uintptr_t startDown = (imageBase > step) ? ((imageBase - step) & ~(step - 1)) : 0;
        uintptr_t minAddr = (imageBase > maxDist) ? (imageBase - maxDist) : 0x10000;
        for (uintptr_t addr = startDown; addr >= minAddr; addr -= step) {
            void* p = VirtualAlloc(reinterpret_cast<void*>(addr), 0x1000,
                                   MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
            if (p) {
                slab_ = reinterpret_cast<uint8_t*>(p);
                slabSize_ = 0x1000;
                slabUsed_ = 0;
                return true;
            }
            if (addr < step) break;
        }
        return false;
    }

    template <typename Fn>
    bool Install(
        uintptr_t targetAddr,
        const uint8_t* expectedBytes,
        size_t verifyLen,
        size_t copyLen,
        void* detourAddr,
        Fn* outOriginal,
        Logger* log = nullptr,
        const char* label = "hook"
    ) {
        if (!slab_ || copyLen < 5 || copyLen > 32) return false;
        auto* target = reinterpret_cast<uint8_t*>(targetAddr);

        // Verify expected prologue bytes before touching anything
        if (verifyLen > 0 && std::memcmp(target, expectedBytes, verifyLen) != 0) {
            if (log) {
                log->Printf("hook[%s]: prologue mismatch at 0x%llX (expected %02X %02X %02X %02X, got %02X %02X %02X %02X)",
                    label, static_cast<unsigned long long>(targetAddr),
                    expectedBytes[0], expectedBytes[1], expectedBytes[2], expectedBytes[3],
                    target[0], target[1], target[2], target[3]);
            }
            return false;
        }

        // Align slab cursor to 16 bytes
        slabUsed_ = (slabUsed_ + 15) & ~size_t(15);
        const size_t relaySize = 14;
        const size_t trampSize = copyLen + 14;
        if (slabUsed_ + relaySize + trampSize + 16 > slabSize_) {
            if (log) log->Printf("hook[%s]: trampoline slab full", label);
            return false;
        }

        // 1. Write 14-byte absolute jump relay -> detourAddr
        uint8_t* relay = slab_ + slabUsed_;
        slabUsed_ += 16;
        WriteAbsJump(relay, reinterpret_cast<uintptr_t>(detourAddr));

        // Check rel32 reachability from target+5 to relay
        intptr_t delta = reinterpret_cast<intptr_t>(relay) - static_cast<intptr_t>(targetAddr + 5);
        if (delta < INT32_MIN || delta > INT32_MAX) {
            if (log) log->Printf("hook[%s]: relay out of rel32 range (delta=%lld)", label, static_cast<long long>(delta));
            return false;
        }

        // 2. Write trampoline: original copied bytes + abs jump to target+copyLen
        uint8_t* tramp = slab_ + slabUsed_;
        slabUsed_ += (trampSize + 15) & ~size_t(15);
        std::memcpy(tramp, target, copyLen);
        WriteAbsJump(tramp + copyLen, targetAddr + copyLen);

        if (outOriginal) {
            *outOriginal = reinterpret_cast<Fn>(tramp);
        }

        // 3. Patch target prologue with 5-byte E9 rel32 + NOP padding
        HookRecord rec{};
        rec.target = target;
        rec.copyLen = copyLen;
        std::memcpy(rec.origBytes, target, copyLen);

        DWORD oldProt = 0;
        if (!VirtualProtect(target, copyLen, PAGE_EXECUTE_READWRITE, &oldProt)) {
            if (log) log->Printf("hook[%s]: VirtualProtect failed (%u)", label, static_cast<unsigned>(GetLastError()));
            return false;
        }

        target[0] = 0xE9;
        int32_t rel32 = static_cast<int32_t>(delta);
        std::memcpy(target + 1, &rel32, 4);
        for (size_t i = 5; i < copyLen; ++i) {
            target[i] = 0x90;
        }

        DWORD tmp = 0;
        VirtualProtect(target, copyLen, oldProt, &tmp);
        FlushInstructionCache(GetCurrentProcess(), target, copyLen);
        FlushInstructionCache(GetCurrentProcess(), slab_, slabUsed_);

        hooks_.push_back(rec);
        if (log) {
            log->Printf("hook[%s]: installed at 0x%llX (copy=%zu, relay=0x%llX, tramp=0x%llX)",
                label, static_cast<unsigned long long>(targetAddr), copyLen,
                static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(relay)),
                static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(tramp)));
        }
        return true;
    }

    void UninstallAll() {
        for (auto it = hooks_.rbegin(); it != hooks_.rend(); ++it) {
            DWORD oldProt = 0;
            if (VirtualProtect(it->target, it->copyLen, PAGE_EXECUTE_READWRITE, &oldProt)) {
                std::memcpy(it->target, it->origBytes, it->copyLen);
                DWORD tmp = 0;
                VirtualProtect(it->target, it->copyLen, oldProt, &tmp);
                FlushInstructionCache(GetCurrentProcess(), it->target, it->copyLen);
            }
        }
        hooks_.clear();
    }

private:
    struct HookRecord {
        uint8_t* target;
        size_t copyLen;
        uint8_t origBytes[32];
    };

    static void WriteAbsJump(uint8_t* dst, uintptr_t target) {
        // FF 25 00 00 00 00 <8-byte addr>  (jmp qword ptr [rip+0])
        dst[0] = 0xFF;
        dst[1] = 0x25;
        dst[2] = 0x00;
        dst[3] = 0x00;
        dst[4] = 0x00;
        dst[5] = 0x00;
        std::memcpy(dst + 6, &target, 8);
    }

    uint8_t* slab_ = nullptr;
    size_t slabSize_ = 0;
    size_t slabUsed_ = 0;
    std::vector<HookRecord> hooks_;
};

// Engine helpers for build 1.0.2.1
inline bool IsPlayerById(uintptr_t imageBase, uint32_t pedId) {
    if (!imageBase || pedId == 0) return false;
    using Fn = uint8_t(*)(uint32_t);
    auto fn = reinterpret_cast<Fn>(imageBase + rva::kIsPlayerById);
    return fn(pedId) != 0;
}

inline bool IsPlayerPedPtr(uintptr_t imageBase, const void* pedPtr) {
    if (!imageBase || !pedPtr) return false;
    __try {
        uint32_t pedId = *reinterpret_cast<const uint32_t*>(
            reinterpret_cast<const uint8_t*>(pedPtr) + 0x9C);
        return IsPlayerById(imageBase, pedId);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

inline const void* ResolvePedFromPoolHandle(uintptr_t imageBase, uint32_t poolHandle) {
    if (!imageBase || poolHandle == 0x1FFFFu) return nullptr;
    __try {
        const uint8_t* pool = *reinterpret_cast<const uint8_t* const*>(imageBase + rva::kPedPoolPtr);
        if (!pool) return nullptr;
        uint32_t idx = poolHandle & 0x1FFFFu;
        const uint32_t* flags = *reinterpret_cast<const uint32_t* const*>(pool + 0x28);
        if (!flags) return nullptr;
        uint32_t entryFlag = flags[idx];
        uint32_t reqMask = *reinterpret_cast<const uint32_t*>(pool + 0x30);
        if (((~entryFlag) & reqMask) != 0) return nullptr;
        if ((entryFlag & 0x07FE0000u) != (poolHandle & 0xFFFE0000u)) return nullptr;
        const uint8_t* items = *reinterpret_cast<const uint8_t* const*>(pool + 0x00);
        if (!items) return nullptr;
        uint32_t stride = *reinterpret_cast<const uint32_t*>(pool + 0x08);
        return items + static_cast<size_t>(idx) * static_cast<size_t>(stride);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

inline bool IsCutscenePlaying(uintptr_t imageBase) {
    if (!imageBase) return false;
    __try {
        using Fn = uint8_t(*)();
        auto fn = reinterpret_cast<Fn>(imageBase + rva::kIsCutscenePlaying);
        return fn() != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

} // namespace gta6
