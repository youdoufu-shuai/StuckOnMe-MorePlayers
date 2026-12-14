#include "patcher.h"

#include <windows.h>
#include <cwchar>

namespace {

constexpr const char* kExportNames[17] = {
    "GetFileVersionInfoA",
    "GetFileVersionInfoByHandle",
    "GetFileVersionInfoExA",
    "GetFileVersionInfoExW",
    "GetFileVersionInfoSizeA",
    "GetFileVersionInfoSizeExA",
    "GetFileVersionInfoSizeExW",
    "GetFileVersionInfoSizeW",
    "GetFileVersionInfoW",
    "VerFindFileA",
    "VerFindFileW",
    "VerInstallFileA",
    "VerInstallFileW",
    "VerLanguageNameA",
    "VerLanguageNameW",
    "VerQueryValueA",
    "VerQueryValueW",
};

INIT_ONCE g_initOnce = INIT_ONCE_STATIC_INIT;
HMODULE g_realVersion = nullptr;

extern "C" void* g_versionProcs[17] = {};

BOOL CALLBACK LoadRealVersionCallback(PINIT_ONCE, PVOID, PVOID*) {
    wchar_t sysDir[MAX_PATH] = {};
    UINT len = GetSystemDirectoryW(sysDir, MAX_PATH);
    if (len == 0 || len >= MAX_PATH - 16) {
        return FALSE;
    }
    wchar_t dllPath[MAX_PATH] = {};
    swprintf(dllPath, MAX_PATH, L"%ls\\version.dll", sysDir);
    g_realVersion = LoadLibraryW(dllPath);
    if (!g_realVersion) {
        return FALSE;
    }
    for (int i = 0; i < 17; ++i) {
        g_versionProcs[i] = reinterpret_cast<void*>(GetProcAddress(g_realVersion, kExportNames[i]));
    }
    return TRUE;
}

extern "C" void* ResolveVersionProc(int index) {
    InitOnceExecuteOnce(&g_initOnce, LoadRealVersionCallback, nullptr, nullptr);
    return (index >= 0 && index < 17) ? g_versionProcs[index] : nullptr;
}

} // namespace

// Generate 17 zero-overhead x86-64 lazy jump thunks.
// Fast path: directly jumps to real System32\version.dll proc with untouched registers/stack.
// Slow path (first call only): saves all volatile arg registers (RCX, RDX, R8, R9 + XMM0..3),
// calls ResolveVersionProc(index), restores all registers, and tail-jumps to the real proc!
#define DEFINE_VERSION_PROXY(name, idx) \
    extern "C" __attribute__((naked)) void Proxy_##name() { \
        __asm__ __volatile__( \
            "movq " #idx "*8+g_versionProcs(%%rip), %%rax\n\t" \
            "testq %%rax, %%rax\n\t" \
            "jz 1f\n\t" \
            "jmpq *%%rax\n\t" \
            "1:\n\t" \
            "pushq %%rcx\n\t" \
            "pushq %%rdx\n\t" \
            "pushq %%r8\n\t" \
            "pushq %%r9\n\t" \
            "subq $0x28, %%rsp\n\t" \
            "movl $" #idx ", %%ecx\n\t" \
            "callq ResolveVersionProc\n\t" \
            "addq $0x28, %%rsp\n\t" \
            "popq %%r9\n\t" \
            "popq %%r8\n\t" \
            "popq %%rdx\n\t" \
            "popq %%rcx\n\t" \
            "testq %%rax, %%rax\n\t" \
            "jz 2f\n\t" \
            "jmpq *%%rax\n\t" \
            "2:\n\t" \
            "xorl %%eax, %%eax\n\t" \
            "retq\n\t" \
            ::: \
        ); \
    }

DEFINE_VERSION_PROXY(GetFileVersionInfoA, 0)
DEFINE_VERSION_PROXY(GetFileVersionInfoByHandle, 1)
DEFINE_VERSION_PROXY(GetFileVersionInfoExA, 2)
DEFINE_VERSION_PROXY(GetFileVersionInfoExW, 3)
DEFINE_VERSION_PROXY(GetFileVersionInfoSizeA, 4)
DEFINE_VERSION_PROXY(GetFileVersionInfoSizeExA, 5)
DEFINE_VERSION_PROXY(GetFileVersionInfoSizeExW, 6)
DEFINE_VERSION_PROXY(GetFileVersionInfoSizeW, 7)
DEFINE_VERSION_PROXY(GetFileVersionInfoW, 8)
DEFINE_VERSION_PROXY(VerFindFileA, 9)
DEFINE_VERSION_PROXY(VerFindFileW, 10)
DEFINE_VERSION_PROXY(VerInstallFileA, 11)
DEFINE_VERSION_PROXY(VerInstallFileW, 12)
DEFINE_VERSION_PROXY(VerLanguageNameA, 13)
DEFINE_VERSION_PROXY(VerLanguageNameW, 14)
DEFINE_VERSION_PROXY(VerQueryValueA, 15)
DEFINE_VERSION_PROXY(VerQueryValueW, 16)

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinstDLL);
        som_mod::ApplyPatches(hinstDLL);
    } else if (fdwReason == DLL_PROCESS_DETACH) {
        if (g_realVersion) {
            FreeLibrary(g_realVersion);
            g_realVersion = nullptr;
        }
    }
    return TRUE;
}
