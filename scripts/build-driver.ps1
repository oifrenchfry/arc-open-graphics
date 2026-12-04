param([switch]$Test)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
if (!(Test-Path -LiteralPath $vswhere)) { throw 'Visual Studio C++ x64 tools are required.' }
$vsRoot = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vsRoot) { throw 'No Visual Studio x64 C++ toolset found.' }
$toolset = Get-ChildItem (Join-Path $vsRoot 'VC/Tools/MSVC') -Directory | Sort-Object Name -Descending | Select-Object -First 1
$compiler = Join-Path $toolset.FullName 'bin/Hostx64/x64/cl.exe'
$linker = Join-Path $toolset.FullName 'bin/Hostx64/x64/link.exe'
$sdkRoot = Join-Path $projectRoot 'external/windows-sdk/microsoft.windows.sdk.cpp/c'
$sdkLibRoot = Join-Path $projectRoot 'external/windows-sdk/microsoft.windows.sdk.cpp.x64/c'
$wdkRoot = Join-Path $projectRoot 'external/windows-wdk/microsoft.windows.wdk.x64/c'
$sdkVersion = '10.0.28000.0'
$kernelIncludes = @(
    (Join-Path $toolset.FullName 'include'),
    (Join-Path $wdkRoot "Include/$sdkVersion/km"),
    (Join-Path $wdkRoot "Include/$sdkVersion/shared"),
    (Join-Path $sdkRoot "Include/$sdkVersion/shared"),
    (Join-Path $sdkRoot "Include/$sdkVersion/ucrt")
)
$kernelLibrary = Join-Path $wdkRoot "Lib/$sdkVersion/km/x64"
foreach ($path in @($kernelIncludes + @($kernelLibrary))) {
    if (!(Test-Path -LiteralPath $path)) { throw "Missing dependency: $path. Run driver prepare first." }
}
$output = Join-Path $projectRoot 'out/driver'
New-Item -ItemType Directory -Path $output -Force | Out-Null
$includes = @($kernelIncludes | ForEach-Object { "/I$_" })
$kernelFlags = @('/nologo', '/c', '/TC', '/std:c11', '/kernel', '/GS', '/Zl', '/O2', '/Oi', '/W4', '/WX', '/D_AMD64_', '/DWINVER=0x0A00', '/D_WIN32_WINNT=0x0A00')
Push-Location $output
try {
    & $compiler @kernelFlags @includes (Join-Path $projectRoot 'driver/core/arc_core.c') /Foarc_core_kernel.obj
    if ($LASTEXITCODE -ne 0) { throw 'Kernel core compilation failed.' }
    & $compiler @kernelFlags @includes (Join-Path $projectRoot 'driver/kmd/arc_kmd.c') /Foarc_kmd.obj
    if ($LASTEXITCODE -ne 0) { throw 'WDDM miniport shell compilation failed.' }
    & $linker /nologo /DRIVER /SUBSYSTEM:NATIVE /NODEFAULTLIB /MACHINE:X64 /ENTRY:GsDriverEntry /DYNAMICBASE /NXCOMPAT /INTEGRITYCHECK /OUT:arc_kmd.sys /MAP:arc_kmd.map arc_kmd.obj arc_core_kernel.obj "/LIBPATH:$kernelLibrary" ntoskrnl.lib hal.lib displib.lib BufferOverflowFastFailK.lib
    if ($LASTEXITCODE -ne 0) { throw 'Kernel image link failed.' }
    & (Join-Path $projectRoot 'scripts/verify-driver-image.ps1') -Image (Join-Path $output 'arc_kmd.sys')

    $hostIncludes = @(
        (Join-Path $toolset.FullName 'include'),
        (Join-Path $sdkRoot "Include/$sdkVersion/ucrt"),
        (Join-Path $sdkRoot "Include/$sdkVersion/shared"),
        (Join-Path $sdkRoot "Include/$sdkVersion/um")
    ) | ForEach-Object { "/I$_" }
    $hostLibraries = @(
        (Join-Path $toolset.FullName 'lib/x64'),
        (Join-Path $sdkLibRoot 'ucrt/x64'),
        (Join-Path $sdkLibRoot 'um/x64')
    ) | ForEach-Object { "/LIBPATH:$_" }
    & $compiler /nologo /c /TC /std:c11 /MD /O2 /W4 /WX @hostIncludes (Join-Path $projectRoot 'driver/core/arc_core.c') /Foarc_core_host.obj
    if ($LASTEXITCODE -ne 0) { throw 'Host core compilation failed.' }
    & $compiler /nologo /std:c++20 /EHsc /MD /O2 /W4 /WX @hostIncludes (Join-Path $projectRoot 'tests/driver_core_tests.cpp') /Fodriver_core_tests.obj arc_core_host.obj /link @hostLibraries /OUT:driver-core-tests.exe
    if ($LASTEXITCODE -ne 0) { throw 'Driver core tests compilation failed.' }
    if ($Test) {
        & (Join-Path $output 'driver-core-tests.exe')
        if ($LASTEXITCODE -ne 0) { throw 'Driver core tests failed.' }
    }
} finally { Pop-Location }
Write-Host "Built unsigned compile-only $output/arc_kmd.sys. Registration is blocked; no driver was installed or loaded."
