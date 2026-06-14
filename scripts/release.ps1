# Release Build Script

param (
    [string]$Version = "v1.0.0"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = Split-Path -Parent $root
$buildDir = "$root\build"
$outDir = "$root\release\ProCon2Win"

Write-Host "=== Building Release $Version ==="

# Clean
if (Test-Path $buildDir) { Remove-Item -Recurse -Force $buildDir }
if (Test-Path $outDir) { Remove-Item -Recurse -Force $outDir }

# Build
cmake -B $buildDir -A x64
cmake --build $buildDir --config Release

# Package
New-Item -ItemType Directory -Force -Path $outDir | Out-Null
copy "$buildDir\Release\procon2win.exe" $outDir
copy "$buildDir\Release\procon2win-cli-proxy.exe" $outDir
copy "$buildDir\Release\procon2win-cli-test.exe" $outDir
copy "$buildDir\Release\procon2win-cli-config.exe" $outDir
copy "$buildDir\Release\libusb-1.0.dll" $outDir

# Zip
Compress-Archive -Path $outDir -DestinationPath "$root\release\ProCon2Win-$Version-portable.zip"
Remove-Item -Recurse -Force $outDir
Write-Host "Done: release/ProCon2Win-$Version-portable.zip"
