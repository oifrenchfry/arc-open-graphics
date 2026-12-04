param([ValidateSet('all', 'vr', 'driver-tools')][string]$Track = 'all', [switch]$Test)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
if (!(Test-Path $vswhere)) { throw 'Install Visual Studio C++ build tools first.' }
$vsRoot = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vsRoot) { throw 'Visual Studio x64 C++ tools were not found.' }
$toolset = Get-ChildItem (Join-Path $vsRoot 'VC/Tools/MSVC') -Directory | Sort-Object Name -Descending | Select-Object -First 1
$compiler = Join-Path $toolset.FullName 'bin/Hostx64/x64/cl.exe'
$sdkRoot = Join-Path $projectRoot 'external/windows-sdk/microsoft.windows.sdk.cpp/c'
$sdkLibRoot = Join-Path $projectRoot 'external/windows-sdk/microsoft.windows.sdk.cpp.x64/c'
$sdkInclude = Get-ChildItem (Join-Path $sdkRoot 'Include') -Directory | Sort-Object Name -Descending | Select-Object -First 1
if (!$sdkInclude) { throw 'Run scripts/bootstrap-sdk.ps1 first.' }
$sdkVersion = $sdkInclude.Name
$includeRoots = @(
    (Join-Path $toolset.FullName 'include'),
    (Join-Path $sdkInclude.FullName 'ucrt'),
    (Join-Path $sdkInclude.FullName 'shared'),
    (Join-Path $sdkInclude.FullName 'um'),
    (Join-Path $sdkInclude.FullName 'winrt'),
    (Join-Path $projectRoot 'external/Vulkan-Headers/include'),
    (Join-Path $projectRoot 'include')
)
if ($Track -in @('all', 'vr')) { $includeRoots += Join-Path $projectRoot 'external/OpenXR-SDK/include' }
$libraryRoots = @(
    (Join-Path $toolset.FullName 'lib/x64'),
    (Join-Path $sdkLibRoot 'ucrt/x64'),
    (Join-Path $sdkLibRoot 'um/x64')
)
foreach ($directory in @($includeRoots + $libraryRoots)) {
    if (!(Test-Path -LiteralPath $directory)) { throw "Missing dependency directory: $directory" }
}
$output = Join-Path $projectRoot 'out'
New-Item -ItemType Directory -Path $output -Force | Out-Null
$common = @('/nologo', '/std:c++20', '/EHsc', '/MD', '/O2', '/W4', '/utf-8')
$includes = @($includeRoots | ForEach-Object { "/I$_" })
$libraries = @($libraryRoots | ForEach-Object { "/LIBPATH:$_" })
Push-Location $output
try {
    if ($Track -in @('all', 'driver-tools')) {
    & $compiler @common @includes /DARC_TRANSPORT_BUILD /LD (Join-Path $projectRoot 'src/transport.cpp') (Join-Path $projectRoot 'src/wddm.cpp') /link @libraries /OUT:arc_win32_transport.dll /IMPLIB:arc_win32_transport.lib d3d11.lib dxgi.lib gdi32.lib
    if ($LASTEXITCODE -ne 0) { throw 'Transport DLL compilation failed.' }
    & $compiler @common @includes (Join-Path $projectRoot 'src/main.cpp') /Fomain.obj /link @libraries /OUT:arc-port.exe arc_win32_transport.lib
    if ($LASTEXITCODE -ne 0) { throw 'Host compilation failed.' }
    if ($Test -and $Track -eq 'driver-tools') {
        & (Join-Path $output 'arc-port.exe') --frames 32
        if ($LASTEXITCODE -ne 0) { throw "GPU interop check did not pass (exit $LASTEXITCODE)." }
    }
    }
    if ($Track -in @('all', 'vr')) {
        & $compiler @common @includes /LD (Join-Path $projectRoot 'vr/layer.cpp') /Folayer.obj /link @libraries /OUT:arc_vr_layer.dll
        if ($LASTEXITCODE -ne 0) { throw 'OpenXR layer compilation failed.' }
        Copy-Item -LiteralPath (Join-Path $projectRoot 'vr/arc_vr_layer.json') -Destination $output
        & $compiler @common @includes (Join-Path $projectRoot 'tests/vr_layer_tests.cpp') /Fovr_layer_tests.obj /link @libraries /OUT:vr-layer-tests.exe
        if ($LASTEXITCODE -ne 0) { throw 'OpenXR tests compilation failed.' }
        & $compiler @common @includes (Join-Path $projectRoot 'tests/launcher_probe.cpp') /Folauncher_probe.obj /link @libraries /OUT:launcher-probe.exe
        if ($LASTEXITCODE -ne 0) { throw 'Launcher probe compilation failed.' }
        if ($Test) {
            & (Join-Path $output 'vr-layer-tests.exe')
            if ($LASTEXITCODE -ne 0) { throw 'OpenXR layer contract tests failed.' }
            & (Join-Path $projectRoot 'tests/launcher_tests.ps1') -OutputDirectory $output
        }
    }
} finally { Pop-Location }
Write-Host "Built track '$Track' in $output"
