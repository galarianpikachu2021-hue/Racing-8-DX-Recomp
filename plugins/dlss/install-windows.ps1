# SPDX-License-Identifier: GPL-3.0-or-later
# install-windows.ps1 -Src <plugin source dir> -Dest <plugins dir> [-Work <dir>]: builds the NVIDIA DLSS plugin on THIS PC and installs it.
# NVIDIA's SDK (github.com/NVIDIA/DLSS) is downloaded here, linked into the plugin here, and never leaves this PC: it is not part of any
# release (its licence forbids shipping it with open-source code). The launcher runs this from "Set up NVIDIA DLSS".
#   -Src   holds kr_upscaler_dlss.cpp, kr_upscaler_abi.h and forwarder.c (the zip carries them under plugin-src\dlss)
#   -Dest  where the engine looks for user plugins (<exe folder>\userdata\data\kartrecomp\plugins)
# Needs: Visual Studio Build Tools (the "Desktop development with C++" workload: NVIDIA's library is an MSVC one), internet access, and an
# NVIDIA GPU with a current driver at run time. The Vulkan headers are downloaded too unless the Vulkan SDK is installed.
param(
    [Parameter(Mandatory = $true)][string]$Src,
    [Parameter(Mandatory = $true)][string]$Dest,
    [string]$Work = ''
)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
function Say($m) { Write-Host $m }
function Die($m) { Write-Host "ERROR: $m"; exit 1 }

$Src = (Resolve-Path $Src).Path
foreach ($f in 'kr_upscaler_dlss.cpp', 'kr_upscaler_abi.h', 'forwarder.c') { if (-not (Test-Path "$Src\$f")) { Die "plugin source not found: $Src\$f" } }
if (-not $Work) { $Work = Join-Path $env:LOCALAPPDATA 'kartrecomp\dlss-build' }
New-Item -ItemType Directory -Force $Work, $Dest | Out-Null
$Dest = (Resolve-Path $Dest).Path
$Work = (Resolve-Path $Work).Path

# --- the MSVC compiler -------------------------------------------------------------------------------------------------------------------
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = ''
if (Test-Path $vswhere) { $vs = (& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1) }
$vcvars = if ($vs) { Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat' } else { '' }
if (-not $vcvars -or -not (Test-Path $vcvars)) {
    Die "the Microsoft C++ compiler was not found. Install 'Build Tools for Visual Studio' (https://aka.ms/vs/17/release/vs_BuildTools.exe), tick 'Desktop development with C++', then try again."
}
Say "Using the C++ compiler from $vs"
foreach ($line in (cmd /c "`"$vcvars`" >nul 2>nul && set")) {
    if ($line -match '^([^=]+)=(.*)$') { Set-Item -Path "Env:$($Matches[1])" -Value $Matches[2] }
}

function Get-Zip($url, $into, $what) {
    $zip = Join-Path $Work ([IO.Path]::GetFileName($into) + '.zip')
    Say "Downloading $what ..."
    Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile $zip
    $tmp = "$into.extract"
    if (Test-Path $tmp) { Remove-Item -Recurse -Force $tmp }
    Expand-Archive -Path $zip -DestinationPath $tmp -Force
    if (Test-Path $into) { Remove-Item -Recurse -Force $into }
    Move-Item (Get-ChildItem $tmp -Directory | Select-Object -First 1).FullName $into
    Remove-Item -Recurse -Force $tmp, $zip
}

# --- NVIDIA's SDK (downloaded to this PC only) -----------------------------------------------------------------------------------------------
$sdk = Join-Path $Work 'dlss'
$lib = "$sdk\lib\Windows_x86_64"
if (Test-Path "$lib\x64\nvsdk_ngx_d.lib") { Say "Using the DLSS SDK already downloaded in $sdk" }
else { Get-Zip 'https://github.com/NVIDIA/DLSS/archive/refs/heads/main.zip' $sdk "NVIDIA's DLSS SDK (github.com/NVIDIA/DLSS)" }
foreach ($p in "$sdk\include\nvsdk_ngx.h", "$lib\x64\nvsdk_ngx_d.lib", "$lib\rel\nvngx_dlss.dll", "$lib\rel\nvngx_dlssg.dll") {
    if (-not (Test-Path $p)) { Die "the downloaded SDK has no $p (NVIDIA changed the layout?)" }
}

# --- Vulkan headers ------------------------------------------------------------------------------------------------------------------------
$vkInc = ''
if ($env:VULKAN_SDK -and (Test-Path "$env:VULKAN_SDK\Include\vulkan\vulkan.h")) { $vkInc = "$env:VULKAN_SDK\Include" }
else {
    $vkDir = Join-Path $Work 'vulkan-headers'
    if (-not (Test-Path "$vkDir\include\vulkan\vulkan.h")) { Get-Zip 'https://github.com/KhronosGroup/Vulkan-Headers/archive/refs/heads/main.zip' $vkDir 'the Vulkan headers (github.com/KhronosGroup/Vulkan-Headers)' }
    $vkInc = "$vkDir\include"
}

# --- build ---------------------------------------------------------------------------------------------------------------------------------
$obj = Join-Path $Work 'obj'
if (Test-Path $obj) { Remove-Item -Recurse -Force $obj }
New-Item -ItemType Directory $obj | Out-Null
Say 'Compiling the plugin ...'
& cl /nologo /std:c++17 /O2 /MD /EHsc /c "/I$sdk\include" "/I$vkInc" "/I$Src" "/Fo$obj\plugin.obj" "$Src\kr_upscaler_dlss.cpp"
if ($LASTEXITCODE) { Die 'compiling the DLSS plugin failed (see above).' }
& link /nologo /DLL "/OUT:$obj\kr_upscaler_dlss.dll" "$obj\plugin.obj" "$lib\x64\nvsdk_ngx_d.lib" advapi32.lib user32.lib shell32.lib ole32.lib
if ($LASTEXITCODE) { Die 'linking kr_upscaler_dlss.dll failed (see above).' }
& cl /nologo /O2 /LD "$Src\forwarder.c" "/Fe:$obj\kr_framegen_dlss.dll" "/Fo$obj\forwarder.obj"
if ($LASTEXITCODE) { Die 'building the frame-generation forwarder failed (see above).' }

Say "Installing into $Dest ..."
Copy-Item "$obj\kr_upscaler_dlss.dll", "$obj\kr_framegen_dlss.dll", "$lib\rel\nvngx_dlss.dll", "$lib\rel\nvngx_dlssg.dll" $Dest -Force
Remove-Item -Recurse -Force $obj
Say 'Done: DLSS is installed. Pick NVIDIA DLSS as the upscaler (launcher: Enhancements, or F10 in game).'
exit 0
