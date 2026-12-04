$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
$archive = Join-Path $projectRoot 'out/ArcOpenGraphics-0.2.0-win64.zip'
$stage = Join-Path $projectRoot ('out/package-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path (Join-Path $stage 'out') -Force | Out-Null
foreach ($binary in @('arc_vr_layer.dll', 'arc_vr_layer.json', 'vr-layer-tests.exe')) {
    $source = Join-Path $projectRoot "out/$binary"
    if (!(Test-Path -LiteralPath $source)) { throw "Missing VR build artifact: $source" }
    Copy-Item -LiteralPath $source -Destination (Join-Path $stage 'out')
}
foreach ($binary in @('arc-port.exe', 'arc_win32_transport.dll')) {
    $source = Join-Path $projectRoot "out/$binary"
    if (Test-Path -LiteralPath $source) { Copy-Item -LiteralPath $source -Destination (Join-Path $stage 'out') }
}
foreach ($entry in @('README.md', 'LICENSE', 'NOTICE.md', 'DONATE.md', 'donations.json', 'arc.ps1', 'dependencies.json', 'docs', 'vr/README.md', 'driver/README.md', 'driver/status.json')) {
    $source = Join-Path $projectRoot $entry
    $destination = Join-Path $stage $entry
    New-Item -ItemType Directory -Path (Split-Path $destination -Parent) -Force | Out-Null
    Copy-Item -LiteralPath $source -Destination $destination -Recurse -Force
}
$inputs = @(Get-ChildItem -LiteralPath $stage | Select-Object -ExpandProperty FullName)
Compress-Archive -LiteralPath $inputs -DestinationPath $archive -Force
Write-Host "Packaged $archive"
