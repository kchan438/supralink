# Build the native head-unit payload in WSL, then package it on Windows.
param([string]$Release)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$runtimePython = Join-Path $env:USERPROFILE '.cache\codex-runtimes\codex-primary-runtime\dependencies\python\python.exe'
$python = if (Test-Path -LiteralPath $runtimePython) { $runtimePython } else { (Get-Command python -ErrorAction Stop).Source }
$saved = @{}
Push-Location -LiteralPath $repo
try {
    & wsl.exe -d Ubuntu --cd $repo --exec bash tools/build-native.sh
    if ($LASTEXITCODE -ne 0) { throw "The native WSL build failed (exit $LASTEXITCODE)." }
    foreach ($name in 'GO', 'GOCACHE', 'GOMODCACHE') {
        $saved[$name] = [Environment]::GetEnvironmentVariable($name, 'Process')
    }
    $localGo = Join-Path $repo 'build\toolchain\go\bin\go.exe'
    if (Test-Path -LiteralPath $localGo) { $env:GO = $localGo }
    $env:GOCACHE = Join-Path $repo 'build\gocache'
    $env:GOMODCACHE = Join-Path $repo 'build\modcache'
    $releaseArgs = @()
    $zipName = 'SupraLink-Installer-T24081I-Fullscreen-Windows.zip'
    if ($Release) {
        $releaseArgs = @('--release', $Release)
        $zipName = "SupraLink-$Release-T24081I-Installer-Windows.zip"
    }
    & $python tools/package-windows.py --payload build/native/SupraLink @releaseArgs
    if ($LASTEXITCODE -ne 0) { throw "Installer packaging failed (exit $LASTEXITCODE)." }
    $archive = Get-Item -LiteralPath (Join-Path build $zipName)
    Write-Output $archive.FullName
    (Get-FileHash -Algorithm SHA256 -LiteralPath $archive.FullName).Hash
} finally {
    foreach ($name in $saved.Keys) {
        [Environment]::SetEnvironmentVariable($name, $saved[$name], 'Process')
    }
    Pop-Location
}
