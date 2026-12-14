param(
    [string]$GameDir = "D:\SteamLibrary\steamapps\common\Stuck On Me"
)

$ErrorActionPreference = "Stop"
$BinDir = Join-Path $GameDir "StuckOnMe\Binaries\Win64"

foreach ($f in @("version.dll", "StuckOnMeMorePlayers.ini", "StuckOnMeMorePlayers.log")) {
    $p = Join-Path $BinDir $f
    if (Test-Path $p) {
        Remove-Item $p -Force
        Write-Host "已移除: $p"
    }
}
Write-Host "卸载完成，游戏已恢复为原版。"
