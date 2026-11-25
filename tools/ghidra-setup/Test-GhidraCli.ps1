param(
    [string]$Cli = "$env:LOCALAPPDATA/Programs/ghidra-cli/bin/ghidra.exe",
    [string]$Ghidra = "$env:LOCALAPPDATA/Programs/REA/tools/ghidra_12.1.4_PUBLIC",
    [string]$Jdk = "$env:LOCALAPPDATA/Programs/REA/tools/jdk-21.0.12.1+1"
)
$ErrorActionPreference = 'Stop'
$env:GHIDRA_INSTALL_DIR = $Ghidra
$env:GHIDRA_CLI_JAVA_HOME = $Jdk
$project = 'Smoke' + [guid]::NewGuid().ToString('N')
$work = New-Item -ItemType Directory -Path (Join-Path $env:TEMP $project)
$env:GHIDRA_PROJECT_DIR = $work.FullName
$vswhere = "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe"
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'Install Visual Studio C++ x64 build tools.' }
Push-Location $work
try {
    Copy-Item "$PSScriptRoot/smoke.c" .
    & cmd.exe /d /c "call `"$vs\VC\Auxiliary\Build\vcvars64.bat`" && cl /nologo /LD /GS- smoke.c /link /NOENTRY /NODEFAULTLIB"
    if ($LASTEXITCODE) { throw 'Fixture compilation failed.' }
    & $Cli import "$work/smoke.dll" --project $project
    if ($LASTEXITCODE) { throw 'Import failed.' }
    $result = & $Cli --project $project --program smoke.dll decompile fixture_add_seven
    if ($LASTEXITCODE -or (($result -join "`n") -notmatch '\+\s*(0x0*7|7)\b')) {
        throw "Unexpected decompilation: $result"
    }
    $result
} finally {
    try { & $Cli stop --project $project } finally { Pop-Location }
}
