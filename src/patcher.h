#pragma once

#include <windows.h>

namespace som_mod {

// Applies all Stuck On Me More Players patches to the current process if it is
// StuckOnMe-Win64-Shipping.exe. Safe to call directly from DllMain (no LoadLibrary calls).
void ApplyPatches(HMODULE selfModule);

} // namespace som_mod
