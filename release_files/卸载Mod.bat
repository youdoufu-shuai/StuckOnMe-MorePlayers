@echo off
chcp 65001 >nul
setlocal EnableDelayedExpansion
title Stuck On Me - 多人人数上限突破 Mod 卸载程序

echo ============================================================
echo    Stuck On Me - More Players Mod 卸载程序
echo ============================================================
echo.

set "GAME_BIN="

for /f "usebackq delims=" %%I in (`powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$found = $null; $roots = @();" ^
  "$reg = (Get-ItemProperty 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue).SteamPath;" ^
  "if ($reg) { $roots += ($reg -replace '/', '\') };" ^
  "$reg2 = (Get-ItemProperty 'HKLM:\SOFTWARE\WOW6432Node\Valve\Steam' -ErrorAction SilentlyContinue).InstallPath;" ^
  "if ($reg2) { $roots += $reg2 };" ^
  "foreach ($r in ($roots | Select-Object -Unique)) {" ^
  "  $vdf = Join-Path $r 'steamapps\libraryfolders.vdf';" ^
  "  if (Test-Path $vdf) {" ^
  "    $txt = Get-Content $vdf -Raw;" ^
  "    [regex]::Matches($txt, '\"path\"\s+\"([^\"]+)\"') | ForEach-Object { $roots += ($_.Groups[1].Value -replace '\\\\', '\') };" ^
  "  }" ^
  "};" ^
  "foreach ($d in (Get-PSDrive -PSProvider FileSystem | Select-Object -ExpandProperty Root)) {" ^
  "  $roots += (Join-Path $d 'SteamLibrary'); $roots += (Join-Path $d 'Program Files (x86)\Steam'); $roots += (Join-Path $d 'Steam');" ^
  "};" ^
  "foreach ($r in ($roots | Select-Object -Unique)) {" ^
  "  $bin = Join-Path $r 'steamapps\common\Stuck On Me\StuckOnMe\Binaries\Win64';" ^
  "  if (Test-Path (Join-Path $bin 'StuckOnMe-Win64-Shipping.exe')) { $found = $bin; break }" ^
  "};" ^
  "if ($found) { Write-Output $found }"`) do (
    set "GAME_BIN=%%I"
)

if not defined GAME_BIN (
    set /p "USER_DIR=请输入 Stuck On Me 游戏根目录路径: "
    set "USER_DIR=!USER_DIR:"=!"
    if exist "!USER_DIR!\StuckOnMe\Binaries\Win64\StuckOnMe-Win64-Shipping.exe" (
        set "GAME_BIN=!USER_DIR!\StuckOnMe\Binaries\Win64"
    ) else if exist "!USER_DIR!\StuckOnMe-Win64-Shipping.exe" (
        set "GAME_BIN=!USER_DIR!"
    ) else (
        echo [错误] 未找到游戏程序。
        pause
        exit /b 1
    )
)

echo 目标目录: !GAME_BIN!
for %%F in (version.dll StuckOnMeMorePlayers.ini StuckOnMeMorePlayers.log) do (
    if exist "!GAME_BIN!\%%F" (
        del /F /Q "!GAME_BIN!\%%F"
        echo [已删除] %%F
    )
)

echo.
echo 卸载完成，游戏已无痕恢复原版！
pause
