param(
    [string]$GameDir = "D:\SteamLibrary\steamapps\common\Stuck On Me"
)

$ErrorActionPreference = "Stop"
$ProjectDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$DistDir = Join-Path $ProjectDir "dist"
$BinDir = Join-Path $GameDir "StuckOnMe\Binaries\Win64"

if (-not (Test-Path (Join-Path $BinDir "StuckOnMe-Win64-Shipping.exe"))) {
    throw "未找到游戏主程序: $BinDir\StuckOnMe-Win64-Shipping.exe ，请使用 -GameDir 参数指定正确的游戏目录。"
}

Copy-Item (Join-Path $DistDir "version.dll") (Join-Path $BinDir "version.dll") -Force
if (-not (Test-Path (Join-Path $BinDir "StuckOnMeMorePlayers.ini"))) {
    Copy-Item (Join-Path $DistDir "StuckOnMeMorePlayers.ini") (Join-Path $BinDir "StuckOnMeMorePlayers.ini") -Force
    Write-Host "已复制默认配置文件: $BinDir\StuckOnMeMorePlayers.ini"
} else {
    Write-Host "保留现有配置文件: $BinDir\StuckOnMeMorePlayers.ini"
}

Write-Host "安装完成！请正常启动 Stuck On Me，并查看 $BinDir\StuckOnMeMorePlayers.log 确认生效。"
