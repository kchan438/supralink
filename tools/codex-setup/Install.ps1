#requires -Version 7.0
[CmdletBinding()]
param([switch]$VerifyOnly)
$ErrorActionPreference = 'Stop'
$base = if ($env:CODEX_HOME) { $env:CODEX_HOME } else { Join-Path $HOME '.codex' }
$root = Join-Path $base 'skills'
$manifest = Get-Content "$PSScriptRoot/manifest.json" -Raw | ConvertFrom-Json
$temp = New-Item -ItemType Directory (Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid()))
foreach ($command in 'git','gh','npx','jupyter','jq') {
    if (!(Get-Command $command -ErrorAction SilentlyContinue)) {
        Write-Warning "Missing command: $command (see setup README for applicable workflows)"
    }
}
function Invoke-Git {
    & git @args
    if ($LASTEXITCODE) { throw "Git failed ($LASTEXITCODE): $($args[0])" }
}
function Inventory($dir) {
    Get-ChildItem -LiteralPath $dir -Recurse -Force -File | ForEach-Object {
        $rel = [IO.Path]::GetRelativePath($dir, $_.FullName)
        "$rel $((Get-FileHash -LiteralPath $_.FullName).Hash)"
    } | Sort-Object
}
try {
    foreach ($source in $manifest) {
        $repoDir = Join-Path $temp ($source.repo.Replace('/','-'))
        Invoke-Git init --quiet --bare $repoDir
        Invoke-Git -C $repoDir fetch --quiet --depth=1 "https://github.com/$($source.repo).git" $source.ref
        $zip = "$repoDir.zip"
        Invoke-Git -C $repoDir archive --format=zip "--output=$zip" $source.ref -- @($source.paths)
        $sourceDir = "$repoDir-export"
        Expand-Archive -LiteralPath $zip -DestinationPath $sourceDir
        foreach ($path in $source.paths) {
            $name = Split-Path $path -Leaf
            $src = Join-Path $sourceDir $path
            $dest = Join-Path $root $name
            $metadata = Get-Content "$src/SKILL.md" -Raw
            if ($metadata -notmatch "(?m)^name: ['`"]?$([regex]::Escape($name))['`"]?\s*$" -or $metadata -notmatch '(?m)^description: .+') { throw "Invalid metadata for $name" }
            if (!(Test-Path -LiteralPath $dest)) {
                if ($VerifyOnly) { throw "Missing $name" }
                [IO.Directory]::CreateDirectory($root) | Out-Null
                # Move a complete directory into place; fail if it already exists.
                $stage = [IO.Path]::GetFullPath((Join-Path $root ('.pending-' + [guid]::NewGuid())))
                try {
                    Copy-Item -LiteralPath $src -Destination $stage -Recurse
                    [IO.Directory]::Move($stage,$dest)
                } finally {
                    if ([IO.Path]::GetDirectoryName($stage) -eq [IO.Path]::GetFullPath($root) -and
                        (Test-Path -LiteralPath $stage)) {
                        Remove-Item -LiteralPath $stage -Recurse -Force
                    }
                }
                Write-Output "Installed $name"
            }
            if (Compare-Object @(Inventory $src) @(Inventory $dest)) { throw "Local changes in $dest; preserved." }
            Write-Output "Verified $name"
        }
    }
    $file = Join-Path $base 'AGENTS.md'
    $marker = '<!-- codex-setup routing -->'
    $block = $marker + "`n" + [IO.File]::ReadAllText("$PSScriptRoot/routing.md").TrimEnd().Replace("`r`n","`n") + "`n<!-- end codex-setup routing -->"
    $current = if (Test-Path $file) { [IO.File]::ReadAllText($file).Replace("`r`n","`n") } else { '' }
    if (!$current.Contains($block)) {
        if ($VerifyOnly -or $current.Contains($marker)) { throw "Missing or modified routing block in $file" }
        [IO.File]::AppendAllText($file,"`n`n$block`n")
    }
    Write-Output "Verified global routing in $file"
} finally {
    if ($temp.Parent.FullName -eq [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\','/')) {
        Remove-Item -LiteralPath $temp.FullName -Recurse -Force
    }
}
