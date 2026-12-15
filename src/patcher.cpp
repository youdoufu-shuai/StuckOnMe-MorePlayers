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

constexpr const char* kModVersion = "1.3.0";
constexpr int kMinPlayers = 8;
constexpr int kMaxPlayersHardCap = 32;
constexpr int kDefaultMaxPlayers = 16;

constexpr uint32_t kSeatBubbleStride = 0x78;
constexpr int kExpandedSeatCount = 32;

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
        "; 自动解除 UE5 引擎层 AGameSession 人数上限拦截 (1=启用，强烈建议保持开启)\r\n"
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
    // 2. AGameSession::ApproveLogin: bypass UE5 AtCapacity() check (protects against DefaultGame.ini MaxPlayers=8 or 16)
    {
        "AGameSession::ApproveLogin (UE5 AtCapacity bypass)",
        "FF 90 68 07 00 00 48 8B 6C 24 70 84 C0 74 0C 48 8D 15 ?? ?? ?? ?? E9",
        13, PatchKind::JeToJmp, true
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
        "FF C0 89 44 24 ?? 49 BF 00 00 00 00 00 00 43 40 83 F8 08 0F 8C",
        18, PatchKind::Imm8, false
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
        "48 8D 55 07 48 8B CE E8 ?? ?? ?? ?? 41 BE 00 01 00 00 83 78 08 08 7C 05 41 B7 01 EB 03 45 32 FF",
        21, PatchKind::Imm8, false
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
    // 16. ASOMGameMode::Rejoin: saved seat index validation (cmp edx, 7; ja ...)
    {
        "ASOMGameMode::Rejoin (Saved seat restore upper bound)",
        "8B 55 18 83 FA 07 0F 87 ?? ?? 00 00 8B 87 40 03 00 00 39 45 20 0F 85 ?? ?? 00 00 45 84 ED",
        5, PatchKind::Imm8Minus1, false
    },
};

using ASOMHUDCtorFn = void (*)(void*);
using ASOMHUDScalarDtorFn = void* (*)(void*, uint32_t);
using FTextDefaultCtorFn = void* (*)(void*);

ASOMHUDCtorFn g_origASOMHUDCtor = nullptr;
ASOMHUDScalarDtorFn g_origASOMHUDScalarDtor = nullptr;
FTextDefaultCtorFn g_ftextDefaultCtor = nullptr;
uint32_t g_newSeatBubblesOffset = 0;

void Hooked_ASOMHUD_InternalCtor(void* objectInitializer) {
    if (!objectInitializer) return;
    void* obj = *reinterpret_cast<void**>(objectInitializer);
    if (!obj) return;
    g_origASOMHUDCtor(obj);

    auto* base = reinterpret_cast<uint8_t*>(obj) + g_newSeatBubblesOffset;
    memset(base, 0, static_cast<size_t>(kExpandedSeatCount) * kSeatBubbleStride);
    for (int i = 0; i < kExpandedSeatCount; ++i) {
        uint8_t* slot = base + static_cast<size_t>(i) * kSeatBubbleStride;
        g_ftextDefaultCtor(slot + 0x00);
        g_ftextDefaultCtor(slot + 0x38);
        g_ftextDefaultCtor(slot + 0x50);
        g_ftextDefaultCtor(slot + 0x60);
    }
}

void* Hooked_ASOMHUD_ScalarDtor(void* self, uint32_t flags) {
    if (self) {
        auto* base = reinterpret_cast<uint8_t*>(self) + g_newSeatBubblesOffset;
        constexpr size_t kFTextOffsets[4] = { 0x00, 0x38, 0x50, 0x60 };
        for (int i = 0; i < kExpandedSeatCount; ++i) {
            uint8_t* slot = base + static_cast<size_t>(i) * kSeatBubbleStride;
            for (size_t off : kFTextOffsets) {
                auto** ptrSlot = reinterpret_cast<void**>(slot + off);
                void* textData = *ptrSlot;
                if (textData) {
                    *ptrSlot = nullptr;
                    void** vtbl = *reinterpret_cast<void***>(textData);
                    auto releaseFn = reinterpret_cast<void (*)(void*, void*)>(vtbl[2]);
                    uint64_t dummy[4] = {};
                    releaseFn(textData, dummy);
                }
            }
        }
    }
    return g_origASOMHUDScalarDtor(self, flags);
}

uint8_t* FindASOMHUDStaticClassSite(const SectionRange& textSec, const SectionRange& rdataSec, int* outCount) {
    constexpr const char* kStaticClassPat =
        "48 8D 05 ?? ?? ?? ?? 49 89 43 D0 48 8D 05 ?? ?? ?? ?? 49 89 43 C8 "
        "49 C7 43 C0 00 00 00 00 C7 44 24 30 0C 00 00 10 C7 44 24 28 08 00 00 00 "
        "C7 44 24 20 ?? ?? 00 00 E8";
    CompiledPattern pat;
    if (!ParsePattern(kStaticClassPat, pat) || textSec.size < pat.len) {
        if (outCount) *outCount = 0;
        return nullptr;
    }

    constexpr uint8_t kSomHudUtf16[14] = { 'S',0,'O',0,'M',0,'H',0,'U',0,'D',0,0,0 };
    uint8_t* rdataStart = rdataSec.start;
    uint8_t* rdataEnd = rdataSec.start + rdataSec.size;

    uint8_t* found = nullptr;
    int count = 0;
    const size_t limit = textSec.size - pat.len;
    size_t pos = 0;

    while (pos <= limit) {
        const uint8_t* hit = static_cast<const uint8_t*>(
            memchr(textSec.start + pos, pat.bytes[0], (limit - pos) + 1));
        if (!hit) break;

        const size_t candidate = static_cast<size_t>(hit - textSec.start);
        bool match = true;
        for (size_t j = 0; j < pat.len; ++j) {
            if (pat.mask[j] && textSec.start[candidate + j] != pat.bytes[j]) {
                match = false;
                break;
            }
        }
        if (match && candidate >= 0x40) {
            // Verify preceding 0x40 bytes contain `lea rdx, L"SOMHUD"` (48 8D 15 disp32)
            uint8_t* p = textSec.start + candidate;
            bool isSomHud = false;
            for (int back = 7; back <= 0x40; ++back) {
                uint8_t* q = p - back;
                if (q[0] == 0x48 && q[1] == 0x8D && q[2] == 0x15) {
                    int32_t disp = 0;
                    memcpy(&disp, q + 3, sizeof(disp));
                    uint8_t* target = q + 7 + disp;
                    if (target >= rdataStart && target + sizeof(kSomHudUtf16) <= rdataEnd &&
                        memcmp(target, kSomHudUtf16, sizeof(kSomHudUtf16)) == 0) {
                        isSomHud = true;
                        break;
                    }
                }
            }
            if (isSomHud) {
                found = p;
                ++count;
                if (count > 1) break;
            }
        }
        pos = candidate + 1;
    }

    if (outCount) *outCount = count;
    return (count == 1) ? found : nullptr;
}

bool ExpandHudSeatBubbles(const SectionRange& textSec, const SectionRange& rdataSec, uint8_t* basePtr, int maxPlayers, int& appliedCount) {
    // 1. Dynamically locate ASOMHUD::GetPrivateStaticClass (adapts automatically to future sizeof(ASOMHUD) changes!)
    int hits = 0;
    uint8_t* scMatch = FindASOMHUDStaticClassSite(textSec, rdataSec, &hits);
    if (!scMatch) {
        LogLine("[WARN] ExpandHudSeatBubbles: ASOMHUD::GetPrivateStaticClass not found (hits=%d); skipping bubble expansion.", hits);
        return false;
    }

    uint8_t* sizeofAddr1 = scMatch + 50;
    uint32_t origHudSize = 0;
    memcpy(&origHudSize, sizeofAddr1, sizeof(origHudSize));
    if (origHudSize < 0x0A00 || origHudSize > 0x4000) {
        LogLine("[WARN] ExpandHudSeatBubbles: unexpected origHudSize 0x%X; skipping.", origHudSize);
        return false;
    }

    int32_t thunkDisp = 0;
    memcpy(&thunkDisp, scMatch + 3, sizeof(thunkDisp));
    uint8_t* internalCtorThunk = scMatch + 7 + thunkDisp;

    // Verify InternalCtorThunk: 48 8B 09 48 85 C9 0F 85 <rel32> C3
    if (!(internalCtorThunk[0] == 0x48 && internalCtorThunk[1] == 0x8B && internalCtorThunk[2] == 0x09 &&
          internalCtorThunk[3] == 0x48 && internalCtorThunk[4] == 0x85 && internalCtorThunk[5] == 0xC9 &&
          internalCtorThunk[6] == 0x0F && internalCtorThunk[7] == 0x85)) {
        LogLine("[WARN] ExpandHudSeatBubbles: unexpected InternalCtorThunk prologue; skipping.");
        return false;
    }

    int32_t ctorRel = 0;
    memcpy(&ctorRel, internalCtorThunk + 8, sizeof(ctorRel));
    uint8_t* ctorAddr = internalCtorThunk + 12 + ctorRel;

    // 2. Find ASOMHUD vtable write in ctor: 48 8D 05 ?? ?? ?? ?? 48 89 07
    void** hudVtable = nullptr;
    for (size_t i = 0; i + 10 <= 0x80; ++i) {
        if (ctorAddr[i] == 0x48 && ctorAddr[i + 1] == 0x8D && ctorAddr[i + 2] == 0x05 &&
            ctorAddr[i + 7] == 0x48 && ctorAddr[i + 8] == 0x89 && ctorAddr[i + 9] == 0x07) {
            int32_t vtDisp = 0;
            memcpy(&vtDisp, ctorAddr + i + 3, sizeof(vtDisp));
            hudVtable = reinterpret_cast<void**>(ctorAddr + i + 7 + vtDisp);
            break;
        }
    }
    if (!hudVtable || !hudVtable[0]) {
        LogLine("[WARN] ExpandHudSeatBubbles: could not locate ASOMHUD vtable; skipping.");
        return false;
    }

    auto* scalarDtorAddr = reinterpret_cast<uint8_t*>(hudVtable[0]);
    uint8_t* sizeofAddr2 = nullptr;
    for (size_t i = 0; i + 5 <= 0x50; ++i) {
        if (scalarDtorAddr[i] == 0xBA) {
            uint32_t imm = 0;
            memcpy(&imm, scalarDtorAddr + i + 1, sizeof(imm));
            if (imm == origHudSize) {
                sizeofAddr2 = scalarDtorAddr + i + 1;
                break;
            }
        }
    }
    if (!sizeofAddr2) {
        LogLine("[WARN] ExpandHudSeatBubbles: could not locate sizeof 0x%X in ASOMHUD ScalarDtor; skipping.", origHudSize);
        return false;
    }

    // 3. Dynamically locate FText::FText() call and original SeatBubbles base offset inside ASOMHUD::ctor
    uint8_t* ftextCtorAddr = nullptr;
    uint32_t origSeatBubblesOffset = 0;
    for (size_t i = 0x380; i + 8 <= 0x700; ++i) {
        if (ctorAddr[i] == 0xE8 && ctorAddr[i + 5] == 0x0F &&
            ctorAddr[i + 6] == 0x10 && ctorAddr[i + 7] == 0x05) {
            int32_t ftRel = 0;
            memcpy(&ftRel, ctorAddr + i + 1, sizeof(ftRel));
            ftextCtorAddr = ctorAddr + i + 5 + ftRel;
            for (size_t back = 7; back <= 0xD0 && back <= i; ++back) {
                size_t j = i - back;
                if (ctorAddr[j] == 0x48 && ctorAddr[j + 1] == 0x8D && ctorAddr[j + 2] == 0x9F) {
                    memcpy(&origSeatBubblesOffset, ctorAddr + j + 3, sizeof(origSeatBubblesOffset));
                    break;
                }
            }
            break;
        }
    }
    if (!ftextCtorAddr || origSeatBubblesOffset < 0x0400 || origSeatBubblesOffset + 8 * kSeatBubbleStride > origHudSize) {
        LogLine("[WARN] ExpandHudSeatBubbles: could not locate FText::FText() or SeatBubbles base (off=0x%X); skipping.",
                origSeatBubblesOffset);
        return false;
    }

    const uint32_t newSeatBubblesOffset = (origHudSize + 0x10u) & ~0xFu;
    const uint32_t seatBubblesDelta = newSeatBubblesOffset - origSeatBubblesOffset;
    const uint32_t newHudSize = newSeatBubblesOffset + static_cast<uint32_t>(kExpandedSeatCount) * kSeatBubbleStride;

    // 4. Find all 6 SeatBubbles loop/cap/reset AOBs atomically before patching anything
    uint8_t* loop2Match = FindUniquePattern(textSec,
        "8B 74 24 34 48 8B 45 D0 FF C6 89 74 24 34 83 FE 08 0F 8C ?? ?? FF FF", &hits);
    uint8_t* loop3Match = FindUniquePattern(textSec,
        "8B 44 24 34 FF C0 89 44 24 34 83 F8 08 0F 8C ?? ?? FF FF 48 8B 4D D0", &hits);
    uint8_t* resetMatch = FindUniquePattern(textSec,
        "E8 ?? ?? ?? ?? 49 8D 97 ?? ?? 00 00 48 89 45 00 4C 8D 82 C0 03 00 00 49 3B D0 74 1E 48 83 C2 48", &hits);
    uint8_t* projMatch = FindUniquePattern(textSec,
        "49 63 86 60 03 00 00 85 C0 0F 88 ?? ?? 00 00 83 F8 08 0F 8D ?? ?? 00 00", &hits);
    uint8_t* localCapMatch = FindUniquePattern(textSec,
        "45 8B 91 60 03 00 00 45 85 D2 0F 88 ?? ?? 00 00 41 83 FA 08 0F 8D ?? ?? 00 00", &hits);
    uint8_t* emoteCapMatch = FindUniquePattern(textSec,
        "48 8B D9 48 8D BA 60 03 00 00 41 0F B6 F0 83 3F 07 0F 87 ?? 00 00 00", &hits);

    if (!loop2Match || !loop3Match || !resetMatch || !projMatch || !localCapMatch || !emoteCapMatch) {
        LogLine("[WARN] ExpandHudSeatBubbles: missing AOB (l2=%d l3=%d rst=%d prj=%d loc=%d emo=%d); skipping.",
                loop2Match ? 1 : 0, loop3Match ? 1 : 0, resetMatch ? 1 : 0,
                projMatch ? 1 : 0, localCapMatch ? 1 : 0, emoteCapMatch ? 1 : 0);
        return false;
    }

    uint32_t resetBaseVal = 0;
    memcpy(&resetBaseVal, resetMatch + 8, sizeof(resetBaseVal));
    if (resetBaseVal != origSeatBubblesOffset) {
        LogLine("[WARN] ExpandHudSeatBubbles: reset base 0x%X != ctor base 0x%X; skipping.",
                resetBaseVal, origSeatBubblesOffset);
        return false;
    }

    // 5. Collect all SeatBubbles disp32 sites (imul r64, r64, 0x78 followed within 115 bytes by disp32 in [base..base+0x77])
    uint8_t* textEnd = textSec.start + textSec.size;
    uint8_t* scanStart = (ctorAddr > textSec.start + 0x4000) ? (ctorAddr - 0x4000) : textSec.start;
    uint8_t* scanEnd = (ctorAddr + 0x80000 < textEnd) ? (ctorAddr + 0x80000) : textEnd;
    uint8_t* resetBaseAddr = resetMatch + 8;

    uint8_t* dispSites[96];
    int dispCount = 0;

    for (uint8_t* p = scanStart; p + 4 <= scanEnd; ) {
        if ((p[0] == 0x48 || p[0] == 0x49 || p[0] == 0x4C || p[0] == 0x4D) &&
            p[1] == 0x6B && (p[2] & 0xC0) == 0xC0 && p[3] == 0x78) {
            uint8_t* q = p + 4;
            uint8_t* qLimit = (p + 4 + 115 < scanEnd - 4) ? (p + 4 + 115) : (scanEnd - 4);
            while (q <= qLimit) {
                if (q[0] == 0xCC && q[1] == 0xCC) {
                    break;
                }
                uint32_t val = 0;
                memcpy(&val, q, sizeof(val));
                if (val >= origSeatBubblesOffset && val <= origSeatBubblesOffset + kSeatBubbleStride - 1) {
                    uint8_t prev = *(q - 1);
                    if (prev != 0xE8 && prev != 0xE9 && q != resetBaseAddr) {
                        bool dup = false;
                        for (int k = 0; k < dispCount; ++k) {
                            if (dispSites[k] == q) {
                                dup = true;
                                break;
                            }
                        }
                        if (!dup && dispCount < 96) {
                            dispSites[dispCount++] = q;
                        }
                        q += 4;
                        continue;
                    }
                }
                ++q;
            }
            p += 4;
        } else {
            ++p;
        }
    }

    if (dispCount < 30 || dispCount > 64) {
        LogLine("[WARN] ExpandHudSeatBubbles: unexpected disp32 site count=%d (expected ~36); skipping.", dispCount);
        return false;
    }

    // 6. All prerequisites verified! Commit atomically.
    g_origASOMHUDCtor = reinterpret_cast<ASOMHUDCtorFn>(ctorAddr);
    g_origASOMHUDScalarDtor = reinterpret_cast<ASOMHUDScalarDtorFn>(scalarDtorAddr);
    g_ftextDefaultCtor = reinterpret_cast<FTextDefaultCtorFn>(ftextCtorAddr);
    g_newSeatBubblesOffset = newSeatBubblesOffset;

    uint32_t newSpanBytes = static_cast<uint32_t>(kExpandedSeatCount) * kSeatBubbleStride;
    uint8_t maxP8 = static_cast<uint8_t>(maxPlayers);
    uint8_t maxP8Minus1 = static_cast<uint8_t>(maxPlayers - 1);

    uint8_t jmpStub[12] = { 0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0 };
    uint64_t hookCtorPtr = reinterpret_cast<uint64_t>(&Hooked_ASOMHUD_InternalCtor);
    memcpy(jmpStub + 2, &hookCtorPtr, sizeof(hookCtorPtr));

    void* hookDtorPtr = reinterpret_cast<void*>(&Hooked_ASOMHUD_ScalarDtor);

    bool ok = true;
    ok &= WriteProtectedBytes(sizeofAddr1, &newHudSize, sizeof(newHudSize));
    ok &= WriteProtectedBytes(sizeofAddr2, &newHudSize, sizeof(newHudSize));
    ok &= WriteProtectedBytes(internalCtorThunk, jmpStub, sizeof(jmpStub));
    ok &= WriteProtectedBytes(&hudVtable[0], &hookDtorPtr, sizeof(hookDtorPtr));

    for (int k = 0; k < dispCount; ++k) {
        uint32_t oldDisp = 0;
        memcpy(&oldDisp, dispSites[k], sizeof(oldDisp));
        uint32_t newDisp = oldDisp + seatBubblesDelta;
        ok &= WriteProtectedBytes(dispSites[k], &newDisp, sizeof(newDisp));
    }

    ok &= WriteProtectedBytes(resetMatch + 8, &newSeatBubblesOffset, sizeof(newSeatBubblesOffset));
    ok &= WriteProtectedBytes(resetMatch + 19, &newSpanBytes, sizeof(newSpanBytes));
    ok &= WriteProtectedBytes(loop2Match + 16, &maxP8, 1);
    ok &= WriteProtectedBytes(loop3Match + 12, &maxP8, 1);
    ok &= WriteProtectedBytes(projMatch + 17, &maxP8, 1);
    ok &= WriteProtectedBytes(localCapMatch + 19, &maxP8, 1);
    ok &= WriteProtectedBytes(emoteCapMatch + 16, &maxP8Minus1, 1);

    LogLine("[%s] ASOMHUD::SeatBubbles[8 -> %d] expanded: sizeof 0x%X->0x%X, base 0x%X->0x%X, %d disp32 sites relocated, ctor@RVA 0x%llX, dtor@RVA 0x%llX, FText@RVA 0x%llX",
            ok ? "OK" : "FAIL",
            kExpandedSeatCount,
            origHudSize, newHudSize,
            origSeatBubblesOffset, newSeatBubblesOffset,
            dispCount,
            static_cast<unsigned long long>(ctorAddr - basePtr),
            static_cast<unsigned long long>(scalarDtorAddr - basePtr),
            static_cast<unsigned long long>(ftextCtorAddr - basePtr));

    if (ok) {
        appliedCount += 1;
    }
    return ok;
}

wchar_t g_menuBadgeFmt[128] = {};

void ApplyMenuStatusBadge(const SectionRange& textSec, uint8_t* basePtr, int maxPlayers, int failedCount, int& appliedCount) {
    // Main menu bottom-right version line:
    //   call IsDemoBuild; test al, al; lea rcx, L"v{0} · {1} · Demo"; lea rdx, L"v{0} · {1}"; cmovne rdx, rcx
    // Overwrite the 18 bytes [match+7..match+24] with: mov rdx, &g_menuBadgeFmt[0] (10 bytes) + 8 NOPs.
    constexpr const char* kMenuFooterPat =
        "E8 ?? ?? ?? ?? 84 C0 48 8D 0D ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 0F 45 D1 "
        "48 8D 4D 90 E8 ?? ?? ?? ?? 48 8B D0 48 8D 4D 80 41 B0 01";
    int hits = 0;
    uint8_t* match = FindUniquePattern(textSec, kMenuFooterPat, &hits);
    if (!match) {
        LogLine("[WARN] MenuStatusBadge: main menu footer pattern not found (hits=%d); skipping.", hits);
        return;
    }

    if (failedCount == 0) {
        // L"v{0} · {1} · [多人Mod v1.3.0 已生效 | 上限%d人]"
        swprintf(g_menuBadgeFmt, 128,
                 L"v{0} \u00B7 {1} \u00B7 [\u591A\u4EBA" L"Mod v1.3.0 \u5DF2\u751F\u6548 | \u4E0A\u9650%d\u4EBA]",
                 maxPlayers);
    } else {
        // L"v{0} · {1} · [多人Mod v1.3.0 部分补丁失败]"
        swprintf(g_menuBadgeFmt, 128,
                 L"v{0} \u00B7 {1} \u00B7 [\u591A\u4EBA" L"Mod v1.3.0 \u90E8\u5206\u8865\u4E01\u5931\u8D25]");
    }

    uint8_t patchBytes[18] = {
        0x48, 0xBA, 0, 0, 0, 0, 0, 0, 0, 0,
        0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90
    };
    uint64_t strPtr = reinterpret_cast<uint64_t>(g_menuBadgeFmt);
    memcpy(patchBytes + 2, &strPtr, sizeof(strPtr));

    uint8_t* patchAddr = match + 7;
    bool ok = WriteProtectedBytes(patchAddr, patchBytes, sizeof(patchBytes));
    LogLine("[%s] MenuStatusBadge (Main menu loaded indicator) @ RVA 0x%llX",
            ok ? "OK" : "FAIL",
            static_cast<unsigned long long>(patchAddr - basePtr));
    if (ok) {
        appliedCount += 1;
    }
}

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
    SectionRange rdataSec;
    if (!FindPeSection(mainMod, ".text", textSec) || !FindPeSection(mainMod, ".rdata", rdataSec)) {
        LogLine("[ERROR] Could not locate .text/.rdata sections in executable.");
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
        if (spec.kind == PatchKind::JeToJmp && !cfg.bypassEngineCap) {
            LogLine("[SKIP] %s (BypassEngineCap=0)", spec.name);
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
    if (cfg.maxPlayers > kMinPlayers) {
        ExpandHudSeatBubbles(textSec, rdataSec, basePtr, cfg.maxPlayers, appliedCount);
    }
    ApplyMenuStatusBadge(textSec, basePtr, cfg.maxPlayers, failedCount, appliedCount);

    LogLine("Summary: %d applied, %d skipped, %d failed.", appliedCount, skippedCount, failedCount);
    LogLine("============================================================");
    CloseLog();
}

} // namespace som_mod
