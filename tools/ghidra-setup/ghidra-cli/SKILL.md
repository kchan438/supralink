---
name: ghidra-cli
description: Inspect an authorized local binary with Ghidra headless when asked to identify functions, decompile code, find strings, or trace callers and cross-references.
---

On the NC-218 Windows desktop use PowerShell and set:

```powershell
$cli = "$env:LOCALAPPDATA/Programs/ghidra-cli/bin/ghidra.exe"
$env:GHIDRA_INSTALL_DIR = "$env:LOCALAPPDATA/Programs/REA/tools/ghidra_12.1.4_PUBLIC"
$env:GHIDRA_CLI_JAVA_HOME = "$env:LOCALAPPDATA/Programs/REA/tools/jdk-21.0.12.1+1"
```

Use the explicit executable because the desktop's bare `ghidra` command opens the GUI.
Use a fresh named project for imports. Run `& $cli import $binary --project $project`,
then `& $cli --project $project --program $filename function list`. Use
`decompile <function>`, `find string <text>`, or `x-ref to <address>` in the same
project and program. Record the input hash, observed function/address and tool
version. Distinguish decompiler inference from observed bytes and symbols.
Finish with `& $cli stop --project $project`.
