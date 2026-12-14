#include "patcher.h"

#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>

namespace som_mod {

namespace {

constexpr const char* kModVersion = "1.0.0";
constexpr int kMinPlayers = 8;
constexpr int kMaxPlayersHardCap = 32;
constexpr int kDefaultMaxPlayers = 16;

struct Config {
    bool enabled = true;
    int maxPlayers = kDefaultMaxPlayers;
    bool bypassEngineCap = true;
    float seatSpacingScale = 1.0f;
    bool enableLog = true;
};

HANDLE g_logFile = INVALID_HANDLE_VALUE;

void LogLine(const char* fmt, ...) {
    if (g_logFile == INVALID_HANDLE_VALUE) {
        return;
    }
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    int len = vsnprintf(buf, sizeof(buf) - 2, fmt, args);
    va_end(args);
    if (len < 0) return;
    if (len > static_cast<int>(sizeof(buf) - 3)) {
        len = static_cast<int>(sizeof(buf) - 3);
    }
    buf[len++] = '\r';
    buf[len++] = '\n';
    DWORD written = 0;
    WriteFile(g_logFile, buf, static_cast<DWORD>(len), &written, nullptr);
}

void OpenLog(const wchar_t* dirPath) {
    wchar_t logPath[MAX_PATH];
    swprintf(logPath, MAX_PATH, L"%ls\\StuckOnMeMorePlayers.log", dirPath);
    g_logFile = CreateFileW(
        logPath,
        GENERIC_WRITE,
        FILE_SHARE_READ,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
}

void CloseLog() {
    if (g_logFile != INVALID_HANDLE_VALUE) {
        CloseHandle(g_logFile);
        g_logFile = INVALID_HANDLE_VALUE;
    }
}

void WriteDefaultIniIfMissing(const wchar_t* iniPath) {
    DWORD attrs = GetFileAttributesW(iniPath);
    if (attrs != INVALID_FILE_ATTRIBUTES) {
        return;
    }
    HANDLE h = CreateFileW(
        iniPath,
        GENERIC_WRITE,
        FILE_SHARE_READ,
        nullptr,
        CREATE_NEW,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return;
    }
    const char* defaultContent =
        "; ============================================================\r\n"
        "; Stuck On Me - More Players Mod (多人人数上限突破 Mod)\r\n"
        "; ============================================================\r\n"
        "[MorePlayers]\r\n"
        "; 是否启用 Mod (1=启用, 0=禁用原版模式)\r\n"
        "Enabled=1\r\n"
        "\r\n"
        "; 最大玩家人数 (范围: 8 ~ 32，推荐 12 或 16)\r\n"
        "; 注意: 房主和所有加入的客户端都必须安装本 Mod 并设置相同的 MaxPlayers!\r\n"
        "; 提示: 卡牌面板一轮共 24 张卡，建议不超过 24 人以保证每人额头牌不重复。\r\n"
        "MaxPlayers=16\r\n"
        "\r\n"
        "; 当 MaxPlayers > 16 时，自动解除 UE5 引擎默认的 16 人连接上限 (1=启用)\r\n"
        "BypassEngineCap=1\r\n"
        "\r\n"
        "; 座位间距缩放 (默认 1.0，范围 0.60 ~ 1.40)\r\n"
        "; 人数 >= 16 时，如果觉得桌子太大靠近房间墙壁，可适当调小到 0.80 ~ 0.90\r\n"
        "SeatSpacingScale=1.00\r\n"
        "\r\n"
        "; 是否输出调试日志 StuckOnMeMorePlayers.log (1=开启, 0=关闭)\r\n"
        "EnableLog=1\r\n";
    DWORD written = 0;
    WriteFile(h, defaultContent, static_cast<DWORD>(strlen(defaultContent)), &written, nullptr);
    CloseHandle(h);
}

Config LoadConfig(const wchar_t* dirPath) {
    Config cfg;
    wchar_t iniPath[MAX_PATH];
    swprintf(iniPath, MAX_PATH, L"%ls\\StuckOnMeMorePlayers.ini", dirPath);
    WriteDefaultIniIfMissing(iniPath);

    cfg.enabled = GetPrivateProfileIntW(L"MorePlayers", L"Enabled", 1, iniPath) != 0;
    cfg.maxPlayers = static_cast<int>(GetPrivateProfileIntW(L"MorePlayers", L"MaxPlayers", kDefaultMaxPlayers, iniPath));
    if (cfg.maxPlayers < kMinPlayers) cfg.maxPlayers = kMinPlayers;
    if (cfg.maxPlayers > kMaxPlayersHardCap) cfg.maxPlayers = kMaxPlayersHardCap;

    cfg.bypassEngineCap = GetPrivateProfileIntW(L"MorePlayers", L"BypassEngineCap", 1, iniPath) != 0;
    cfg.enableLog = GetPrivateProfileIntW(L"MorePlayers", L"EnableLog", 1, iniPath) != 0;

    wchar_t scaleBuf[64] = {};
    GetPrivateProfileStringW(L"MorePlayers", L"SeatSpacingScale", L"1.00", scaleBuf, 64, iniPath);
    float scale = static_cast<float>(wcstod(scaleBuf, nullptr));
    if (scale >= 0.60f && scale <= 1.40f) {
        cfg.seatSpacingScale = scale;
    }
    return cfg;
}

bool IsTargetGameProcess() {
    wchar_t exePath[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, exePath, MAX_PATH) == 0) {
        return false;
    }
    const wchar_t* fileName = wcsrchr(exePath, L'\\');
    fileName = fileName ? (fileName + 1) : exePath;
    return _wcsicmp(fileName, L"StuckOnMe-Win64-Shipping.exe") == 0;
}

bool GetModuleDirectory(HMODULE mod, wchar_t* outDir, size_t maxChars) {
    if (GetModuleFileNameW(mod, outDir, static_cast<DWORD>(maxChars)) == 0) {
        return false;
    }
    wchar_t* slash = wcsrchr(outDir, L'\\');
    if (!slash) return false;
    *slash = L'\0';
    return true;
}

struct SectionRange {
    uint8_t* start = nullptr;
    size_t size = 0;
};

bool FindPeSection(HMODULE baseMod, const char* secName, SectionRange& out) {
    auto* base = reinterpret_cast<uint8_t*>(baseMod);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;

    IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        char nameBuf[9] = {};
        memcpy(nameBuf, sec[i].Name, 8);
        if (strcmp(nameBuf, secName) == 0) {
            out.start = base + sec[i].VirtualAddress;
            out.size = sec[i].Misc.VirtualSize;
            return true;
        }
    }
    return false;
}

// Pattern parser: "48 8B ?? 08" -> bytes + mask (1 = exact, 0 = wildcard)
struct CompiledPattern {
    uint8_t bytes[96];
    uint8_t mask[96];
    size_t len = 0;
};

bool ParsePattern(const char* pat, CompiledPattern& out) {
    out.len = 0;
    const char* p = pat;
    while (*p) {
        while (*p == ' ' || *p == '\t') ++p;
        if (!*p) break;
        if (out.len >= sizeof(out.bytes)) return false;
        if (p[0] == '?' && p[1] == '?') {
            out.bytes[out.len] = 0;
            out.mask[out.len] = 0;
            out.len++;
            p += 2;
        } else {
            char hex[3] = { p[0], p[1], 0 };
            char* end = nullptr;
            unsigned long v = strtoul(hex, &end, 16);
            if (end != hex + 2) return false;
            out.bytes[out.len] = static_cast<uint8_t>(v);
            out.mask[out.len] = 1;
            out.len++;
            p += 2;
        }
    }
    return out.len > 0;
}

uint8_t* FindUniquePattern(const SectionRange& range, const char* patStr, int* outCount) {
    CompiledPattern pat;
    if (!ParsePattern(patStr, pat) || range.size < pat.len) {
        if (outCount) *outCount = 0;
        return nullptr;
    }

    // Find first fixed byte for fast memchr skipping
    size_t anchorIdx = 0;
    while (anchorIdx < pat.len && pat.mask[anchorIdx] == 0) {
        ++anchorIdx;
    }
    if (anchorIdx == pat.len) {
        if (outCount) *outCount = 0;
        return nullptr;
    }
    const uint8_t anchorByte = pat.bytes[anchorIdx];

    uint8_t* found = nullptr;
    int count = 0;
    const size_t limit = range.size - pat.len;
    size_t pos = 0;

    while (pos <= limit) {
        const uint8_t* hit = static_cast<const uint8_t*>(
            memchr(range.start + pos + anchorIdx, anchorByte, (limit - pos) + 1));
        if (!hit) break;

        const size_t candidate = static_cast<size_t>(hit - range.start) - anchorIdx;
        bool match = true;
        for (size_t j = 0; j < pat.len; ++j) {
            if (pat.mask[j] && range.start[candidate + j] != pat.bytes[j]) {
                match = false;
                break;
            }
        }
        if (match) {
            found = range.start + candidate;
            ++count;
            if (count > 1) break; // Non-unique; abort for safety
        }
        pos = candidate + 1;
    }

    if (outCount) *outCount = count;
    return (count == 1) ? found : nullptr;
}

bool WriteProtectedBytes(void* addr, const void* src, size_t len) {
    DWORD oldProtect = 0;
    if (!VirtualProtect(addr, len, PAGE_EXECUTE_READWRITE, &oldProtect)) {
        return false;
    }
    memcpy(addr, src, len);
    DWORD dummy = 0;
    VirtualProtect(addr, len, oldProtect, &dummy);
    FlushInstructionCache(GetCurrentProcess(), addr, len);
    return true;
}

enum class PatchKind {
    Imm8,        // patch single signed int8 = MaxPlayers
    Imm8Minus1,  // patch single signed int8 = MaxPlayers - 1
    Imm32,       // patch 32-bit int32 = MaxPlayers
    JeToJmp,     // patch 0x74 (je) -> 0xEB (jmp) when MaxPlayers > 16
};

struct PatchSpec {
    const char* name;
    const char* pattern;
    size_t patchOffset;
    PatchKind kind;
    bool critical;
};

constexpr PatchSpec kPatches[] = {
    // 1. USOMGameInstance::CreateTableSession: FOnlineSessionSettings::NumPublicConnections = 8
    {
        "USOMGameInstance::CreateTableSession (NumPublicConnections)",
        "48 8B 15 ?? ?? ?? ?? 4C 8D 05 ?? ?? ?? ?? 34 01 C7 45 08 08 00 00 00 41 B1 03 88 45 12",
        19, PatchKind::Imm32, true
    },
    // 2. AGameSession::ApproveLogin: bypass UE default MaxPlayers=16 when MaxPlayers > 16
    {
        "AGameSession::ApproveLogin (UE5 16-player capacity bypass)",
        "FF 90 68 07 00 00 48 8B 6C 24 70 84 C0 74 0C 48 8D 15 ?? ?? ?? ?? E9",
        13, PatchKind::JeToJmp, false
    },
    // 3. ASOMGameMode::FindFreeSeat: preferred seat check (cmp esi, 7; ja ...)
    {
        "ASOMGameMode::FindFreeSeat (PreferredSeat upper bound)",
        "44 8B 55 0B 44 8B 5D DF 4C 8B 4D D7 83 FE 07 77 41 45 3B DA 74 35",
        14, PatchKind::Imm8Minus1, true
    },
    // 4. ASOMGameMode::FindFreeSeat: free seat search loop (cmp r8d, 8; jl ...)
    {
        "ASOMGameMode::FindFreeSeat (Seat search loop bound)",
        "83 F8 FF 75 EA 45 89 86 60 03 00 00 41 FF C0 41 83 F8 08 7C AA 33 D2 49 8B CF",
        18, PatchKind::Imm8, true
    },
    // 5. ASOMGameMode::SyncSeats: Clamp(MaxSeatPlus1, 2, 8)
    {
        "ASOMGameMode::SyncSeats (NumSeats clamp)",
        "49 8B C9 E8 ?? ?? ?? ?? B8 08 00 00 00 3B D8 0F 4C C3 48 8B 9C 24 ?? ?? ?? ?? 3B C7 0F 4F F8",
        9, PatchKind::Imm32, true
    },
    // 6. ASOMGameMode::Server_RequestSeat: Clamp(NumSeats, 2, 8)
    {
        "ASOMGameMode::Server_RequestSeat (Seat switch clamp)",
        "8B 86 50 03 00 00 B9 08 00 00 00 3B C1 0F 4C C8 85 FF 0F 88 ?? ?? ?? ?? B8 02 00 00 00",
        7, PatchKind::Imm32, true
    },
    // 7. ASOMGameMode::AddBots: Seated.Num() >= 8 cap
    {
        "ASOMGameMode::AddBots (Max seated bots cap)",
        "83 E6 FB 48 85 C9 74 05 E8 ?? ?? ?? ?? 83 FB 08 0F 8D ?? ?? ?? ?? 48 8D 8D 10 01 00 00",
        15, PatchKind::Imm8, false
    },
    // 8. ASOMTable::SetNumSeats: Clamp(InNumSeats, 2, 8) (parametric radius auto-scales!)
    {
        "ASOMTable::SetNumSeats (Table geometry & chair count clamp)",
        "4C 8B F1 B8 08 00 00 00 3B D0 B9 02 00 00 00 0F 4C C2 3B C1 0F 4F C8 41 3B 8E EC 03 00 00",
        4, PatchKind::Imm32, true
    },
    // 9. ASOMDealIntro: Clamp(Count, 2, 8)
    {
        "ASOMDealIntro (Deal animation seat count clamp)",
        "41 8B B6 50 03 00 00 B8 08 00 00 00 3B D0 BF 02 00 00 00 0F 4C C2 3B C7 0F 4F F8 4D 85 C0",
        8, PatchKind::Imm32, false
    },
    // 10. SOMHUDBand: Lobby player list row count (dynamic TArray lookup)
    {
        "SOMHUDBand (Lobby player list row count)",
        "41 BD FF FF FF FF FF C0 49 BF 00 00 00 00 00 00 43 40 89 44 24 78 83 F8 08 0F 8C",
        24, PatchKind::Imm8, false
    },
    // 11. SOMHUD: Round/Game Over Bill scoreboard row count (dynamic TArray lookup)
    {
        "SOMHUD (Scoreboard / Bill row count)",
        "41 FF C4 48 8B 7C 24 38 44 0F B6 6C 24 30 44 89 64 24 44 41 83 FC 08 0F 8C",
        22, PatchKind::Imm8, false
    },
    // 12. SOMHUD: WatchingFull status text (Seated.Num() >= 8)
    {
        "SOMHUD (WatchingFull spectator check)",
        "49 8B CE E8 ?? ?? ?? ?? BE 00 01 00 00 83 78 08 08 7C 07 BF 01 00 00 00 EB 02 33 FF",
        16, PatchKind::Imm8, false
    },
    // 13. SOMHUD: AddBot button enabled (Seated.Num() < 8)
    {
        "SOMHUD (AddBot button enabled check)",
        "40 53 48 83 EC 30 48 8B 09 48 8D 54 24 20 E8 ?? ?? ?? ?? 48 8B 4C 24 20 83 78 08 08 0F 9C C3",
        27, PatchKind::Imm8, false
    },
    // 14. SOMHUD: AddBot/Invite visibility (Seated.Num() < 8)
    {
        "SOMHUD (AddBot/Invite visibility check)",
        "8B 78 08 48 85 C9 74 05 E8 ?? ?? ?? ?? 0F B6 05 ?? ?? ?? ?? 83 FF 08 0F B6 0D ?? ?? ?? ?? 0F 4C C8",
        22, PatchKind::Imm8, false
    },
    // 15. SOMHUD: +/- Bot stepper enabled (Seated.Num() < 8)
    {
        "SOMHUD (Bot stepper enabled check)",
        "39 3A 7D 19 48 83 C1 08 E8 ?? ?? ?? ?? 85 C0 0F 9F C0 48 8B 5C 24 40 48 83 C4 30 5F C3 48 8B 09 48 8D 54 24 20 E8 ?? ?? ?? ?? 48 8B 4C 24 20 83 78 08 08 0F 9C C3",
        50, PatchKind::Imm8, false
    },
};

void ApplySeatSpacingScaleIfConfigured(uint8_t* setNumSeatsMatch, float scale) {
    if (fabsf(scale - 1.0f) < 0.001f || !setNumSeatsMatch) {
        return;
    }
    // Inside ASOMTable::SetNumSeats, ~0x5E bytes after the pattern match is:
    // F3 0F 10 35 [disp32]  (movss xmm6, dword ptr [rip + disp32]) loading 35.375f
    const uint8_t* scanStart = setNumSeatsMatch + 0x40;
    const size_t scanLen = 0x50;
    for (size_t i = 0; i + 8 <= scanLen; ++i) {
        if (scanStart[i] == 0xF3 && scanStart[i + 1] == 0x0F &&
            scanStart[i + 2] == 0x10 && scanStart[i + 3] == 0x35) {
            int32_t disp = 0;
            memcpy(&disp, scanStart + i + 4, sizeof(disp));
            auto* floatAddr = reinterpret_cast<float*>(
                const_cast<uint8_t*>(scanStart + i + 8) + disp);
            if (fabsf(*floatAddr - 35.375f) < 0.01f) {
                float newVal = 35.375f * scale;
                if (WriteProtectedBytes(floatAddr, &newVal, sizeof(newVal))) {
                    LogLine("[OK]   SeatSpacingScale: 35.375 -> %.3f (scale=%.2f)", newVal, scale);
                } else {
                    LogLine("[FAIL] SeatSpacingScale: VirtualProtect failed");
                }
                return;
            }
        }
    }
    LogLine("[WARN] SeatSpacingScale: could not locate 35.375f constant in ASOMTable::SetNumSeats");
}

} // namespace

void ApplyPatches(HMODULE selfModule) {
    if (!IsTargetGameProcess()) {
        return;
    }

    wchar_t dirPath[MAX_PATH] = {};
    if (!GetModuleDirectory(selfModule, dirPath, MAX_PATH)) {
        return;
    }

    Config cfg = LoadConfig(dirPath);
    if (cfg.enableLog) {
        OpenLog(dirPath);
    }

    LogLine("============================================================");
    LogLine("Stuck On Me - More Players Mod v%s", kModVersion);
    LogLine("Config: Enabled=%d, MaxPlayers=%d, BypassEngineCap=%d, SeatSpacingScale=%.2f",
            cfg.enabled ? 1 : 0, cfg.maxPlayers, cfg.bypassEngineCap ? 1 : 0, cfg.seatSpacingScale);

    if (!cfg.enabled) {
        LogLine("Mod disabled in StuckOnMeMorePlayers.ini. Exiting without patching.");
        CloseLog();
        return;
    }

    HMODULE mainMod = GetModuleHandleW(nullptr);
    if (!mainMod) {
        LogLine("[ERROR] GetModuleHandleW(nullptr) failed.");
        CloseLog();
        return;
    }

    SectionRange textSec;
    if (!FindPeSection(mainMod, ".text", textSec)) {
        LogLine("[ERROR] Could not locate .text section in executable.");
        CloseLog();
        return;
    }

    auto* basePtr = reinterpret_cast<uint8_t*>(mainMod);
    LogLine("ImageBase=0x%p, .text=0x%p (size=0x%zX)", basePtr, textSec.start, textSec.size);

    int appliedCount = 0;
    int skippedCount = 0;
    int failedCount = 0;
    uint8_t* setNumSeatsMatch = nullptr;

    for (const auto& spec : kPatches) {
        if (spec.kind == PatchKind::JeToJmp && (!cfg.bypassEngineCap || cfg.maxPlayers <= 16)) {
            LogLine("[SKIP] %s (not needed for MaxPlayers=%d)", spec.name, cfg.maxPlayers);
            ++skippedCount;
            continue;
        }

        int hitCount = 0;
        uint8_t* match = FindUniquePattern(textSec, spec.pattern, &hitCount);
        if (!match) {
            LogLine("[FAIL] %s (hits=%d)", spec.name, hitCount);
            ++failedCount;
            continue;
        }

        if (strstr(spec.name, "ASOMTable::SetNumSeats") != nullptr) {
            setNumSeatsMatch = match;
        }

        uint8_t* patchAddr = match + spec.patchOffset;
        uintptr_t rva = static_cast<uintptr_t>(patchAddr - basePtr);
        bool ok = false;

        switch (spec.kind) {
            case PatchKind::Imm8: {
                uint8_t oldVal = *patchAddr;
                uint8_t newVal = static_cast<uint8_t>(cfg.maxPlayers);
                ok = WriteProtectedBytes(patchAddr, &newVal, 1);
                LogLine("[%s] %s @ RVA 0x%llX: %u -> %u",
                        ok ? "OK" : "FAIL", spec.name, static_cast<unsigned long long>(rva), oldVal, newVal);
                break;
            }
            case PatchKind::Imm8Minus1: {
                uint8_t oldVal = *patchAddr;
                uint8_t newVal = static_cast<uint8_t>(cfg.maxPlayers - 1);
                ok = WriteProtectedBytes(patchAddr, &newVal, 1);
                LogLine("[%s] %s @ RVA 0x%llX: %u -> %u",
                        ok ? "OK" : "FAIL", spec.name, static_cast<unsigned long long>(rva), oldVal, newVal);
                break;
            }
            case PatchKind::Imm32: {
                int32_t oldVal = 0;
                memcpy(&oldVal, patchAddr, sizeof(oldVal));
                int32_t newVal = static_cast<int32_t>(cfg.maxPlayers);
                ok = WriteProtectedBytes(patchAddr, &newVal, sizeof(newVal));
                LogLine("[%s] %s @ RVA 0x%llX: %d -> %d",
                        ok ? "OK" : "FAIL", spec.name, static_cast<unsigned long long>(rva), oldVal, newVal);
                break;
            }
            case PatchKind::JeToJmp: {
                uint8_t oldVal = *patchAddr;
                uint8_t newVal = 0xEB; // short JMP
                ok = WriteProtectedBytes(patchAddr, &newVal, 1);
                LogLine("[%s] %s @ RVA 0x%llX: 0x%02X -> 0x%02X",
                        ok ? "OK" : "FAIL", spec.name, static_cast<unsigned long long>(rva), oldVal, newVal);
                break;
            }
        }

        if (ok) {
            ++appliedCount;
        } else {
            ++failedCount;
        }
    }

    ApplySeatSpacingScaleIfConfigured(setNumSeatsMatch, cfg.seatSpacingScale);

    LogLine("Summary: %d applied, %d skipped, %d failed.", appliedCount, skippedCount, failedCount);
    LogLine("============================================================");
    CloseLog();
}

} // namespace som_mod
