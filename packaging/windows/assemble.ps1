# SPDX-License-Identifier: GPL-3.0-or-later
# assemble.ps1 -Engine <dir> -Launcher <dir> -Toolchain <dir> -Out <dir>: lays out the Windows folder that is zipped for users.
#   kartrecomp.exe (+ Qt DLLs), kartrecomp-setup.exe, kartrecomp-build.exe
#   engine\   mk8d-engine.exe, its DLLs, ENGINE_VERSION, plugins\
#   tools\    kartrecomp-export.exe (+ the same DLLs)
#   toolchain\  clang + lld + mingw-w64 (builds the game modules on the user's PC)
#   data\mk8d-<update>\hot_blocks.txt (one per supported update)
#   data\mk8d-<update>\pipelines.txt when present (shader preparation, docs/dev/PRECOMPILE.md)
# Never game files: nothing is read from outside the three inputs and the repository.
param(
    [Parameter(Mandatory = $true)][string]$Engine,
    [Parameter(Mandatory = $true)][string]$Launcher,
    [Parameter(Mandatory = $true)][string]$Toolchain,
    [Parameter(Mandatory = $true)][string]$Out,
    [string]$Plugins = ''
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
if (Test-Path $Out) { Remove-Item -Recurse -Force $Out }
New-Item -ItemType Directory -Path "$Out\engine\plugins", "$Out\tools", "$Out\data\mk8d-3.0.4" | Out-Null
Copy-Item "$Launcher\*" $Out -Recurse
Copy-Item "$Engine\mk8d-engine.exe", "$Engine\ENGINE_VERSION" "$Out\engine"
Copy-Item "$Engine\kartrecomp-export.exe" "$Out\tools"
if (Test-Path "$Engine\mimalloc-LICENSE.txt") { Copy-Item "$Engine\mimalloc-LICENSE.txt" "$Out\engine" }
Get-ChildItem $Engine -Filter *.dll | ForEach-Object { Copy-Item $_.FullName "$Out\engine"; Copy-Item $_.FullName "$Out\tools" }
if ($Plugins -and (Test-Path $Plugins)) { Copy-Item "$Plugins\*" "$Out\engine\plugins" -Recurse }
Copy-Item $Toolchain "$Out\toolchain" -Recurse
# Every data file of each supported update (hot list, menu-merge hashes, CTGP roots, pipeline list, ...), as the AppImage ships them:
# a file left out here broke a feature on Windows only (ui_cmn_hashes.txt in v0.2.4, ctgp_roots.txt in the 0.2.5 betas, #28).
Get-ChildItem "$repo\data" -Directory -Filter "mk8d-*" | ForEach-Object {
    $dest = "$Out\data\$($_.Name)"
    New-Item -ItemType Directory -Force -Path $dest | Out-Null
    Get-ChildItem $_.FullName -File | Where-Object { $_.Extension -ne '.md' } | ForEach-Object { Copy-Item $_.FullName $dest }
}
foreach ($f in 'LEGAL.md', 'LICENSE') { if (Test-Path "$repo\$f") { Copy-Item "$repo\$f" $Out } }
Copy-Item "$repo\app\fonts\Saira-OFL.txt" $Out  # licence of the launcher's built-in font
Copy-Item "$repo\packaging\windows\README-WINDOWS.txt", "$repo\packaging\windows\Collect-Logs.cmd", "$repo\packaging\windows\Diagnose-System.ps1" $Out
# RecompLauncher reads this from the top of the release zip (issue #39); the Linux AppImage carries the repo's own recomplauncher.json.
Copy-Item "$repo\packaging\windows\recomplauncher.json" $Out
# The launcher's "Set up NVIDIA DLSS" builds the plugin on the user's PC from this GPL source; no NVIDIA file is in the zip (LEGAL.md).
New-Item -ItemType Directory -Force "$Out\plugin-src\dlss" | Out-Null
Copy-Item "$repo\plugins\dlss\install-windows.ps1", "$repo\plugins\dlss\kr_upscaler_dlss.cpp", "$repo\plugins\dlss\kr_upscaler_abi.h", "$repo\plugins\windows\forwarder.c" "$Out\plugin-src\dlss"
Write-Host "assembled $Out"
