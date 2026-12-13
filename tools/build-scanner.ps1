[CmdletBinding()]
param(
    [string]$Go = "go", [string]$Python = "python",
    [string]$Inputs, [string]$Distro = "Ubuntu",
    [switch]$RebuildHelper, [switch]$Run
)
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
Push-Location $repo
try {
    if (!$Inputs) { $Inputs = Join-Path $repo "local-inputs" }
    if ($Go -eq "go" -and (Test-Path build/toolchain/go/bin/go.exe)) {
        $Go = (Resolve-Path build/toolchain/go/bin/go.exe).Path
    }
    & $Python tools/scanner-catalog.py
    if ($LASTEXITCODE) { throw "Catalog preparation failed" }
    if ($RebuildHelper) {
        $linuxInputs = wsl.exe -d $Distro --exec wslpath -a ($Inputs.Replace('\','/'))
        if ($LASTEXITCODE) { throw "Cannot locate QNX inputs" }
        wsl.exe -d $Distro --cd $repo --exec env "SUPRALINK_LOCAL_INPUTS=$linuxInputs" bash tools/build-scanner-native.sh
        if ($LASTEXITCODE) { throw "MOST helper build failed" }
    } else {
        $helper = "installer/cmd/scanner/data/most.qnx"
        Copy-Item -LiteralPath "native/scanner/most-v0.1.2.qnx" -Destination $helper
        $expected = "331B7583005EB4259832A13F0F1215A2BEA146F6099F3C2AA1EAC4D6FD159F39"
        if ((Get-FileHash -Algorithm SHA256 -LiteralPath $helper).Hash -ne $expected) {
            throw "Unexpected MOST helper. Check the scanner source and binary before building."
        }
    }
    Set-Location installer
    & $Go test -count=1 -tags scanner ./cmd/scanner
    if ($LASTEXITCODE) { throw "Scanner tests failed" }
    & $Go vet -tags scanner ./cmd/scanner
    if ($LASTEXITCODE) { throw "Scanner vet failed" }
    $arch = & $Go env GOARCH
    if ($arch -ne 'amd64' -or (& $Go env GOOS) -ne 'windows') { throw "Use Windows x64 Go" }
    $exe = Join-Path $repo "build/SupraLink-Scanner-v0.1.3-Windows-x64.exe"
    & $Go build -tags scanner -trimpath -buildvcs=false -o $exe ./cmd/scanner
    if ($LASTEXITCODE) { throw "Windows build failed" }
    & $exe -mode demo -out (Join-Path $repo "build/scanner")
    if ($LASTEXITCODE) { throw "Scanner smoke test failed" }
    Get-FileHash -Algorithm SHA256 -LiteralPath $exe
    Write-Host "Scanner ready at $exe"
    if ($Run) {
        & $exe
        if ($LASTEXITCODE) { throw "Scanner stopped. Check its last message and any partial export." }
    }
} finally {
    Pop-Location
}
