@echo off
chcp 65001 >nul
setlocal EnableDelayedExpansion
title Stuck On Me - 多人人数上限突破 Mod 安装程序

echo ============================================================
echo    Stuck On Me - More Players Mod v1.2.0 一键安装程序
echo ============================================================
echo.

set "SCRIPT_DIR=%~dp0"
set "GAME_BIN="

:: 使用 PowerShell 自动从 Steam 注册表与 libraryfolders.vdf 搜索游戏目录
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

if defined GAME_BIN (
    echo [已自动检测到游戏目录]
    echo   !GAME_BIN!
    echo.
) else (
    echo [未自动检测到 Stuck On Me 安装目录]
    echo 请在 Steam 中右键 Stuck On Me ^> 管理 ^> 浏览本地文件，复制文件夹路径并粘贴到下方：
    set /p "USER_DIR=游戏根目录路径: "
    set "USER_DIR=!USER_DIR:"=!"
    if exist "!USER_DIR!\StuckOnMe\Binaries\Win64\StuckOnMe-Win64-Shipping.exe" (
        set "GAME_BIN=!USER_DIR!\StuckOnMe\Binaries\Win64"
    ) else if exist "!USER_DIR!\StuckOnMe-Win64-Shipping.exe" (
        set "GAME_BIN=!USER_DIR!"
    ) else (
        echo.
        echo [错误] 该目录下未找到 StuckOnMe-Win64-Shipping.exe，请检查路径后重试！
        pause
        exit /b 1
    )
)

tasklist /FI "IMAGENAME eq StuckOnMe-Win64-Shipping.exe" 2>nul | find /I "StuckOnMe-Win64-Shipping.exe" >nul
if not errorlevel 1 (
    echo [提示] 检测到 Stuck On Me 正在运行，请先关闭游戏后重新运行本安装程序！
    echo.
    pause
    exit /b 1
)

echo 正在复制 Mod 文件...
copy /Y "!SCRIPT_DIR!version.dll" "!GAME_BIN!\version.dll" >nul
if errorlevel 1 (
    echo [错误] 复制 version.dll 失败！请确认游戏已完全关闭后重试。
    pause
    exit /b 1
)

if not exist "!GAME_BIN!\StuckOnMeMorePlayers.ini" (
    copy /Y "!SCRIPT_DIR!StuckOnMeMorePlayers.ini" "!GAME_BIN!\StuckOnMeMorePlayers.ini" >nul
    echo [完成] 已写入默认配置文件 StuckOnMeMorePlayers.ini (默认 MaxPlayers=16)
) else (
    echo [保留] 检测到已有 StuckOnMeMorePlayers.ini，保留你原有的配置。
)

echo.
echo ============================================================
echo   安装成功！(More Players Mod v1.2.0)
echo.
echo   【如何确认生效】
echo   直接从 Steam 启动 Stuck On Me，在主界面右下角看到：
echo     [多人Mod v1.2.0 已生效 ^| 上限16人]
echo   即表示 Mod 已成功加载！
echo.
echo   【联机须知】
echo   1. 房主和所有加入房间的好友都必须安装 v1.2.0 并保持 MaxPlayers 一致
echo   2. 必须由已安装 v1.2.0 的房主重启游戏后【重新开房】
echo   3. 如需修改人数上限 (8~32)，请用记事本编辑：
echo      !GAME_BIN!\StuckOnMeMorePlayers.ini
echo ============================================================
echo.
pause
