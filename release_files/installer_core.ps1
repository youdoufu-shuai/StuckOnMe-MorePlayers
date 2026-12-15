param(
    [ValidateSet("install", "uninstall")]
    [string]$Action = "install",
    [switch]$NonInteractive
)

$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

function Find-GameBinDir {
    $roots = New-Object System.Collections.Generic.List[string]

    $reg1 = (Get-ItemProperty 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue).SteamPath
    if ($reg1) { $roots.Add(($reg1 -replace '/', '\')) }

    $reg2 = (Get-ItemProperty 'HKLM:\SOFTWARE\WOW6432Node\Valve\Steam' -ErrorAction SilentlyContinue).InstallPath
    if ($reg2) { $roots.Add($reg2) }

    $reg3 = (Get-ItemProperty 'HKLM:\SOFTWARE\Valve\Steam' -ErrorAction SilentlyContinue).InstallPath
    if ($reg3) { $roots.Add($reg3) }

    $initialRoots = @($roots | Select-Object -Unique)
    foreach ($r in $initialRoots) {
        $vdf = Join-Path $r 'steamapps\libraryfolders.vdf'
        if (Test-Path $vdf) {
            $txt = Get-Content $vdf -Raw -ErrorAction SilentlyContinue
            if ($txt) {
                foreach ($m in [regex]::Matches($txt, '"path"\s+"([^"]+)"')) {
                    $roots.Add(($m.Groups[1].Value -replace '\\\\', '\'))
                }
            }
        }
    }

    foreach ($d in (Get-PSDrive -PSProvider FileSystem | Select-Object -ExpandProperty Root)) {
        $roots.Add((Join-Path $d 'SteamLibrary'))
        $roots.Add((Join-Path $d 'Steam'))
        $roots.Add((Join-Path $d 'Program Files (x86)\Steam'))
        $roots.Add((Join-Path $d 'Program Files\Steam'))
        $roots.Add((Join-Path $d 'Games\SteamLibrary'))
        $roots.Add((Join-Path $d 'Games\Steam'))
    }

    foreach ($r in ($roots | Select-Object -Unique)) {
        if ([string]::IsNullOrWhiteSpace($r)) { continue }
        $bin = Join-Path $r 'steamapps\common\Stuck On Me\StuckOnMe\Binaries\Win64'
        if (Test-Path (Join-Path $bin 'StuckOnMe-Win64-Shipping.exe')) {
            return $bin
        }
    }
    return $null
}

function Resolve-ManualDir([string]$inputDir) {
    $d = $inputDir.Trim().Trim('"').Trim("'")
    if ([string]::IsNullOrWhiteSpace($d)) { return $null }
    if (Test-Path (Join-Path $d 'StuckOnMe-Win64-Shipping.exe')) { return $d }
    $sub = Join-Path $d 'StuckOnMe\Binaries\Win64'
    if (Test-Path (Join-Path $sub 'StuckOnMe-Win64-Shipping.exe')) { return $sub }
    $sub2 = Join-Path $d 'Binaries\Win64'
    if (Test-Path (Join-Path $sub2 'StuckOnMe-Win64-Shipping.exe')) { return $sub2 }
    return $null
}

Write-Host "============================================================" -ForegroundColor Cyan
if ($Action -eq "install") {
    Write-Host "   Stuck On Me - More Players Mod v1.2.0 一键安装程序" -ForegroundColor Cyan
} else {
    Write-Host "   Stuck On Me - More Players Mod 一键卸载程序" -ForegroundColor Cyan
}
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host ""

$srcDll = Join-Path $PSScriptRoot "version.dll"
$srcIni = Join-Path $PSScriptRoot "StuckOnMeMorePlayers.ini"

if ($Action -eq "install" -and -not (Test-Path $srcDll)) {
    Write-Host "[错误] 未在当前文件夹找到 version.dll！" -ForegroundColor Red
    Write-Host "请先将整个压缩包【全部解压】到一个文件夹后，再双击「安装Mod.bat」。" -ForegroundColor Yellow
    Write-Host "不要直接在压缩软件预览窗口里双击运行！" -ForegroundColor Yellow
    exit 1
}

$running = Get-Process -Name "StuckOnMe-Win64-Shipping" -ErrorAction SilentlyContinue
if ($running) {
    Write-Host "[提示] 检测到 Stuck On Me 正在运行，请先完全关闭游戏后再安装/卸载！" -ForegroundColor Yellow
    exit 1
}

$gameBin = Find-GameBinDir
if ($gameBin) {
    Write-Host "[已自动检测到游戏目录]" -ForegroundColor Green
    Write-Host "  $gameBin"
    Write-Host ""
} else {
    Write-Host "[未自动检测到 Stuck On Me 目录]" -ForegroundColor Yellow
    Write-Host "请在 Steam 中右键 Stuck On Me -> 管理 -> 浏览本地文件，把路径粘贴到下方并回车："
    if ($NonInteractive) { exit 1 }
    $manual = Read-Host "游戏目录路径"
    $gameBin = Resolve-ManualDir $manual
    if (-not $gameBin) {
        Write-Host "[错误] 该目录下未找到 StuckOnMe-Win64-Shipping.exe，请检查路径后重试。" -ForegroundColor Red
        exit 1
    }
}

if ($Action -eq "install") {
    $dstDll = Join-Path $gameBin "version.dll"
    $dstIni = Join-Path $gameBin "StuckOnMeMorePlayers.ini"

    Copy-Item -Path $srcDll -Destination $dstDll -Force
    $h1 = (Get-FileHash $srcDll -Algorithm SHA256).Hash
    $h2 = (Get-FileHash $dstDll -Algorithm SHA256).Hash
    if ($h1 -ne $h2) {
        Write-Host "[错误] 复制校验失败，请检查杀毒软件是否拦截或目录权限。" -ForegroundColor Red
        exit 1
    }
    Write-Host "[完成] 已安装 version.dll (SHA256 校验通过)" -ForegroundColor Green

    if (-not (Test-Path $dstIni)) {
        if (Test-Path $srcIni) {
            Copy-Item -Path $srcIni -Destination $dstIni -Force
            Write-Host "[完成] 已写入默认配置 StuckOnMeMorePlayers.ini (默认上限 16 人)" -ForegroundColor Green
        }
    } else {
        Write-Host "[保留] 保留你原有的 StuckOnMeMorePlayers.ini 配置" -ForegroundColor Cyan
    }

    Write-Host ""
    Write-Host "============================================================" -ForegroundColor Green
    Write-Host "  安装成功！(More Players Mod v1.2.0)" -ForegroundColor Green
    Write-Host ""
    Write-Host "  【如何确认已生效】" -ForegroundColor White
    Write-Host "  从 Steam 启动 Stuck On Me，在主界面右下角看到：" -ForegroundColor White
    Write-Host "    [多人Mod v1.2.0 已生效 | 上限16人]" -ForegroundColor Yellow
    Write-Host "  即表示安装成功！" -ForegroundColor White
    Write-Host ""
    Write-Host "  【联机须知】" -ForegroundColor White
    Write-Host "  1. 房主和所有好友都要安装本 Mod 并保持 MaxPlayers 一致" -ForegroundColor White
    Write-Host "  2. 必须由装了本 Mod 的房主重启游戏后【重新开房】" -ForegroundColor White
    Write-Host "============================================================" -ForegroundColor Green
} else {
    foreach ($f in @("version.dll", "StuckOnMeMorePlayers.ini", "StuckOnMeMorePlayers.log")) {
        $p = Join-Path $gameBin $f
        if (Test-Path $p) {
            Remove-Item -Path $p -Force
            Write-Host "[已删除] $f" -ForegroundColor Green
        }
    }
    Write-Host ""
    Write-Host "卸载完成，游戏已无痕恢复原版！" -ForegroundColor Green
}
exit 0
