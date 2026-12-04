param([ValidateSet('all', 'vr', 'driver')][string]$Track = 'all')
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
$dependencies = Get-Content (Join-Path $projectRoot 'dependencies.json') -Raw | ConvertFrom-Json
function Get-PinnedSource($specification, $directory, $sparsePaths) {
    $destination = Join-Path $projectRoot $directory
    if (!(Test-Path (Join-Path $destination '.git'))) {
        if ($sparsePaths) {
            & git clone --filter=blob:none --sparse $specification.repository $destination
        } else {
            & git clone --filter=blob:none $specification.repository $destination
        }
        if ($LASTEXITCODE -ne 0) { throw "Clone failed: $directory" }
    }
    $dirty = & git -C $destination status --porcelain
    if ($dirty) { throw "Preserving local changes in $directory; cannot change revision." }
    & git -C $destination fetch --depth 1 origin $specification.commit
    if ($LASTEXITCODE -ne 0) { throw "Fetch failed: $directory" }
    if ($sparsePaths) {
        & git -C $destination sparse-checkout set @sparsePaths
        if ($LASTEXITCODE -ne 0) { throw "Sparse checkout failed: $directory" }
    }
    & git -C $destination switch --detach $specification.commit
    if ($LASTEXITCODE -ne 0) { throw "Checkout failed: $directory" }
}
if ($Track -in @('all', 'driver')) {
    Get-PinnedSource $dependencies.mesa 'external/mesa' @('src/intel', 'src/vulkan/winsys', 'src/vulkan/wsi', 'include')
}
Get-PinnedSource $dependencies.vulkanHeaders 'external/Vulkan-Headers' $null
if ($Track -in @('all', 'vr')) {
    Get-PinnedSource $dependencies.openxrSdk 'external/OpenXR-SDK' $null
}
