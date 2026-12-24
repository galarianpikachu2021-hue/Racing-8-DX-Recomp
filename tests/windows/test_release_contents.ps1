# SPDX-License-Identifier: GPL-3.0-or-later
# test_release_contents.ps1 <folder> [-RequirePlugins]: the folder holds what a user needs and nothing derived from a game or from NVIDIA.
param([Parameter(Mandatory = $true)][string]$Dir, [switch]$RequirePlugins)
$d = (Resolve-Path $Dir).Path
$fail = @()
foreach ($f in 'kartrecomp.exe', 'kartrecomp-setup.exe', 'kartrecomp-build.exe', 'engine\mk8d-engine.exe', 'engine\ENGINE_VERSION', 'tools\kartrecomp-export.exe',
               'toolchain\bin\clang.exe', 'toolchain\bin\ld.lld.exe', 'data\mk8d-3.0.4\hot_blocks.txt', 'data\mk8d-3.0.4\ui_cmn_hashes.txt', 'data\mk8d-3.0.5\hot_blocks.txt', 'data\mk8d-4.0.1\hot_blocks.txt', 'README-WINDOWS.txt', 'Collect-Logs.cmd', 'Diagnose-System.ps1', 'recomplauncher.json') {
    if (-not (Test-Path "$d\$f")) { $fail += "missing $f" }
}
# every data file the repository has for a supported update (CTGP roots, menu-merge hashes, ...), not only the ones listed above
$repoData = Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) 'data'
if (Test-Path $repoData) {
    Get-ChildItem $repoData -Directory -Filter 'mk8d-*' | ForEach-Object {
        foreach ($f in (Get-ChildItem $_.FullName -File | Where-Object { $_.Extension -ne '.md' })) {
            if (-not (Test-Path "$d\data\$($_.Name)\$($f.Name)")) { $fail += "missing data\$($_.Name)\$($f.Name)" }
        }
    }
}
# recomplauncher.json: valid, and its programs are the Windows ones that are in the folder
if (Test-Path "$d\recomplauncher.json") {
    try {
        $rl = Get-Content "$d\recomplauncher.json" -Raw | ConvertFrom-Json
        foreach ($p in @($rl.prepare.program) + @($rl.start.program)) { if (-not (Test-Path "$d\$p")) { $fail += "recomplauncher.json names $p, which is not in the folder" } }
        if ($rl.repo -ne 'galarianpikachu2021-hue/Racing-8-DX-Recomp') { $fail += 'recomplauncher.json: wrong repo' }
    } catch { $fail += "recomplauncher.json is not valid JSON: $_" }
}
# ENGINE_VERSION must be the stamp compiled into the engine (Setup compares the game against it)
if ((Test-Path "$d\engine\ENGINE_VERSION") -and (Test-Path "$d\engine\mk8d-engine.exe")) {
    $stamp = (Get-Content "$d\engine\ENGINE_VERSION" -Raw).Trim()
    if (-not [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes("$d\engine\mk8d-engine.exe")).Contains($stamp)) { $fail += "engine\ENGINE_VERSION ($stamp) is not the stamp compiled into the engine" }
}
if ($RequirePlugins) {
    if (-not (Test-Path "$d\engine\mimalloc-LICENSE.txt")) { $fail += 'no mimalloc-LICENSE.txt in engine (mimalloc is linked into the engine)' }
    foreach ($f in 'kr_upscaler_fsr3.dll', 'kr_framegen_fsr3.dll', 'kr_upscaler_fsr4.dll', 'kr_framegen_fsr4.dll', 'amd_fidelityfx_loader_vk.dll', 'amd_fidelityfx_upscaler_vk.dll', 'amd_fidelityfx_framegeneration_vk.dll', 'AMD-FSR-SDK-LICENSE.txt') {
        if (-not (Test-Path "$d\engine\plugins\$f")) { $fail += "no $f in engine\plugins" }
    }
}
# The launcher's "Set up NVIDIA DLSS" builds the plugin on the user's PC from our own GPL source in plugin-src\dlss (no NVIDIA file).
$dlssSrc = "$d\plugin-src\dlss"
foreach ($f in 'install-windows.ps1', 'kr_upscaler_dlss.cpp', 'kr_upscaler_abi.h', 'forwarder.c') { if (-not (Test-Path "$dlssSrc\$f")) { $fail += "no plugin-src\dlss\$f (the DLSS button needs it)" } }
if (Test-Path $dlssSrc) {
    $extra = Get-ChildItem $dlssSrc -Recurse | Where-Object { $_.Name -notin 'install-windows.ps1', 'kr_upscaler_dlss.cpp', 'kr_upscaler_abi.h', 'forwarder.c' }
    foreach ($e in $extra) { $fail += "unexpected file in plugin-src\dlss: $($e.Name)" }
}
$bad = Get-ChildItem $d -Recurse -File | Where-Object { $_.FullName -notlike "$dlssSrc\*" } | Where-Object { $_.Extension -in '.nsp', '.nca', '.keys', '.nso', '.xci', '.nsz' -or $_.Name -like 'recompiled_*' -or $_.Name -like 'nvngx*' -or $_.Name -like '*dlss*' -or $_.Name -eq 'prod.keys' }
foreach ($b in $bad) { $fail += "must not ship: $($b.FullName.Substring($d.Length))" }
if ((Test-Path "$d\userdata")) { $fail += 'userdata folder must not be shipped' }
# every exe and dll resolves its imports against the folder or the system
$objdump = "$d\toolchain\bin\llvm-objdump.exe"
if (Test-Path $objdump) {
    $have = @{}
    Get-ChildItem $d -Recurse -Filter *.dll | ForEach-Object { $have[$_.Name.ToLower()] = $true }
    foreach ($exe in 'kartrecomp.exe', 'engine\mk8d-engine.exe', 'tools\kartrecomp-export.exe') {
        $dir = Split-Path "$d\$exe"
        $own = @{}; Get-ChildItem $dir -Filter *.dll | ForEach-Object { $own[$_.Name.ToLower()] = $true }
        foreach ($dll in (& $objdump -p "$d\$exe" | Select-String 'DLL Name:' | ForEach-Object { ($_ -split ':')[1].Trim().ToLower() })) {
            $system = Test-Path "$env:SystemRoot\System32\$dll"
            if ($dll -ne (Split-Path $exe -Leaf).ToLower() -and -not $own.ContainsKey($dll) -and -not $system -and $dll -notlike 'api-ms-win-*') { $fail += "$exe needs $dll, which is neither beside it nor a Windows DLL" }
        }
    }
}
if ($fail) { $fail | ForEach-Object { Write-Host "FAIL: $_" }; exit 1 }
Write-Host 'PASS'
exit 0
