# Ghidra CLI on Windows x64

NC-218 uses Ghidra 12.1.4 and the full JDK 21.0.12.1 from its existing REA installation. Their user-relative paths are in [the skill](ghidra-cli/SKILL.md). On another machine, locate `support/analyzeHeadless.bat` and `bin/javac.exe` and supply their installation roots to the test. Visual Studio C++ x64 build tools compile the fixture.

## Install the reviewed Windows release

From this directory in PowerShell, download the upstream v0.2.2 archive and verify its recorded GitHub release digest before copying the CLI. The dedicated executable path preserves the existing GUI launcher.

```powershell
$ErrorActionPreference = 'Stop'
$name = 'ghidra-cli-v0.2.2-x86_64-pc-windows-msvc.zip'
$stage = New-Item -ItemType Directory (Join-Path $env:TEMP ([guid]::NewGuid()))
$zip = Join-Path $stage $name
Invoke-WebRequest "https://github.com/akiselev/ghidra-cli/releases/download/v0.2.2/$name" -OutFile $zip
if ((Get-FileHash $zip).Hash -ne '36D1B70CBC6FF20860953631D73707B9EA05A29BFC705C8222E4E1BDB3F608F8') {
    throw 'Unexpected release archive digest.'
}
Expand-Archive $zip "$stage/release"
$exe = Get-ChildItem "$stage/release" -Recurse -Filter ghidra.exe
$bin = New-Item -Force -ItemType Directory "$env:LOCALAPPDATA/Programs/ghidra-cli/bin"
$target = Join-Path $bin 'ghidra.exe'
if (Test-Path $target) {
    if ((Get-FileHash $target).Hash -ne (Get-FileHash $exe.FullName).Hash) {
        throw "Existing executable differs. Review and back it up before updating $target."
    }
} else { Copy-Item $exe.FullName $target }
$base = if ($env:CODEX_HOME) { $env:CODEX_HOME } else { "$env:USERPROFILE/.codex" }
$skill = Join-Path $base 'skills/ghidra-cli'
if (!(Test-Path $skill)) { Copy-Item ./ghidra-cli $skill -Recurse }
elseif ((Get-FileHash "$skill/SKILL.md").Hash -ne (Get-FileHash ./ghidra-cli/SKILL.md).Hash) {
    throw "Existing skill differs. Review and back it up before updating $skill."
}
./Test-GhidraCli.ps1
```

The test builds a local DLL, imports it into a unique temporary project, checks that decompiling its exported function recovers addition by seven, and requests bridge shutdown. Test files remain under the temporary directory for inspection. Rust is only needed for building the CLI from source.
