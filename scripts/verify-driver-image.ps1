param([Parameter(Mandatory = $true)][string]$Image)
$ErrorActionPreference = 'Stop'
$imagePath = (Resolve-Path -LiteralPath $Image).Path
$bytes = [IO.File]::ReadAllBytes($imagePath)
if ($bytes.Length -lt 512 -or $bytes[0] -ne 0x4d -or $bytes[1] -ne 0x5a) { throw 'Missing DOS/PE image header.' }
$pe = [BitConverter]::ToInt32($bytes, 0x3c)
if ($pe -lt 0 -or $pe -gt $bytes.Length - 256) { throw 'Invalid PE header offset.' }
if ([BitConverter]::ToUInt32($bytes, $pe) -ne 0x4550) { throw 'Missing PE signature.' }
if ([BitConverter]::ToUInt16($bytes, $pe + 4) -ne 0x8664) { throw 'Kernel image is not AMD64.' }
$optional = $pe + 24
if ([BitConverter]::ToUInt16($bytes, $optional) -ne 0x20b) { throw 'Kernel image is not PE32+.' }
if ([BitConverter]::ToUInt16($bytes, $optional + 68) -ne 1) { throw 'Kernel image does not use the Native subsystem.' }
$flags = [BitConverter]::ToUInt16($bytes, $optional + 70)
if (($flags -band 0x140) -ne 0x140) { throw 'ASLR or NX compatibility is missing.' }
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vsRoot = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$tools = Get-ChildItem (Join-Path $vsRoot 'VC/Tools/MSVC') -Directory | Sort-Object Name -Descending | Select-Object -First 1
$dumpbin = Join-Path $tools.FullName 'bin/Hostx64/x64/dumpbin.exe'
$imports = & $dumpbin /nologo /imports $imagePath
if ($LASTEXITCODE -ne 0) { throw 'Kernel import inspection failed.' }
$importMatches = [regex]::Matches(($imports -join "`n"), '(?im)^\s+([a-z0-9_.-]+\.(?:dll|exe|sys))\s*$')
if (!$importMatches.Count) { throw 'No kernel imports found.' }
foreach ($match in $importMatches) {
    $name = $match.Groups[1].Value
    if ($name -notin @('ntoskrnl.exe', 'hal.dll', 'dxgkrnl.sys')) { throw "Unexpected kernel dependency: $name" }
}
Write-Host 'PASS: native AMD64 kernel image, ASLR/NX flags and kernel-only imports. This does not verify signing or hardware behavior.'
