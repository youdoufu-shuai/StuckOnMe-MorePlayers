$ErrorActionPreference = "Stop"
$ProjectDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$DistDir = Join-Path $ProjectDir "dist"
$RelFiles = Join-Path $ProjectDir "release_files"
$ReleaseDir = Join-Path $ProjectDir "release"
$StageDir = Join-Path $ReleaseDir "staging_v1.3.0"

if (Test-Path $StageDir) { Remove-Item $StageDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $StageDir | Out-Null

# Copy release payload
Copy-Item (Join-Path $DistDir "version.dll") $StageDir -Force
Copy-Item (Join-Path $DistDir "StuckOnMeMorePlayers.ini") $StageDir -Force
Copy-Item (Join-Path $RelFiles "安装Mod.bat") $StageDir -Force
Copy-Item (Join-Path $RelFiles "卸载Mod.bat") $StageDir -Force
Copy-Item (Join-Path $RelFiles "installer_core.ps1") $StageDir -Force
Copy-Item (Join-Path $RelFiles "使用说明.txt") $StageDir -Force

# Compute SHA256 for transparency/security
$hashes = Get-ChildItem $StageDir -File | Sort-Object Name | ForEach-Object {
    $h = (Get-FileHash $_.FullName -Algorithm SHA256).Hash
    "$h  $($_.Name)"
}
Set-Content -Path (Join-Path $StageDir "SHA256.txt") -Value $hashes -Encoding UTF8

# Create release ZIP
$ZipPath = Join-Path $ReleaseDir "StuckOnMe-MorePlayers-v1.3.0.zip"
if (Test-Path $ZipPath) { Remove-Item $ZipPath -Force }
Compress-Archive -Path (Join-Path $StageDir "*") -DestinationPath $ZipPath -CompressionLevel Optimal

# Write ZIP SHA256 too
$zipHash = (Get-FileHash $ZipPath -Algorithm SHA256).Hash
$summaryHash = @("$zipHash  StuckOnMe-MorePlayers-v1.3.0.zip", "") + $hashes
Set-Content -Path (Join-Path $ReleaseDir "SHA256.txt") -Value $summaryHash -Encoding UTF8

# Clean staging folder
Remove-Item $StageDir -Recurse -Force

Write-Host "Release package built successfully:"
Get-Item $ZipPath | Select-Object FullName, Length, LastWriteTime
Write-Host "=== SHA256 ==="
Get-Content (Join-Path $ReleaseDir "SHA256.txt")
