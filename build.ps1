param(
    [string]$ZigExe = ""
)

$ErrorActionPreference = "Stop"
$ProjectDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$OutDir = Join-Path $ProjectDir "dist"
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

# Resolve zig executable (either explicit, PATH, or python -m ziglang)
$usePythonZig = $false
if (-not $ZigExe) {
    $cmd = Get-Command zig -ErrorAction SilentlyContinue
    if ($cmd) {
        $ZigExe = $cmd.Source
    } else {
        $venvPy = "C:\Users\24942\.gemini\antigravity\brain\1f24dc7a-8c11-49e7-839f-7160cab80589\scratch\re_venv\Scripts\python.exe"
        if (Test-Path $venvPy) {
            $ZigExe = $venvPy
            $usePythonZig = $true
        } else {
            throw "Could not find zig compiler. Install Zig or pass -ZigExe."
        }
    }
}

$Src1 = Join-Path $ProjectDir "src\version_proxy.cpp"
$Src2 = Join-Path $ProjectDir "src\patcher.cpp"
$Def  = Join-Path $ProjectDir "src\version.def"
$OutDll = Join-Path $OutDir "version.dll"

$argsList = @(
    "c++",
    "-target", "x86_64-windows-gnu",
    "-std=c++17",
    "-O2",
    "-fno-exceptions",
    "-fno-rtti",
    "-shared",
    "-s",
    $Src1,
    $Src2,
    $Def,
    "-o", $OutDll
)

Write-Host "Building $OutDll ..."
if ($usePythonZig) {
    & $ZigExe -m ziglang @argsList
} else {
    & $ZigExe @argsList
}

if ($LASTEXITCODE -ne 0) {
    throw "Build failed with exit code $LASTEXITCODE"
}

Copy-Item (Join-Path $ProjectDir "StuckOnMeMorePlayers.ini") (Join-Path $OutDir "StuckOnMeMorePlayers.ini") -Force
Write-Host "Build succeeded: $OutDll"
Get-Item $OutDll | Select-Object FullName, Length, LastWriteTime
