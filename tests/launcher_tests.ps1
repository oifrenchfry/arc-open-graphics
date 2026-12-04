param([string]$OutputDirectory)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
if (!$OutputDirectory) { $OutputDirectory = Join-Path $projectRoot 'out' }
$OutputDirectory = (Resolve-Path -LiteralPath $OutputDirectory).Path
$variables = @('XR_API_LAYER_PATH', 'XR_ENABLE_API_LAYERS', 'ARC_VR_SERIALIZE_VULKAN', 'ARC_VR_LOG')
$saved = @{}
foreach ($name in $variables) { $saved[$name] = [Environment]::GetEnvironmentVariable($name, 'Process') }
$resultFile = Join-Path $OutputDirectory 'launcher-test-result.txt'
try {
    [Environment]::SetEnvironmentVariable('XR_API_LAYER_PATH', 'PARENT_PATH', 'Process')
    [Environment]::SetEnvironmentVariable('XR_ENABLE_API_LAYERS', 'PARENT_LAYER', 'Process')
    [Environment]::SetEnvironmentVariable('ARC_VR_SERIALIZE_VULKAN', 'PARENT_FLAG', 'Process')
    [Environment]::SetEnvironmentVariable('ARC_VR_LOG', 'PARENT_LOG', 'Process')
    $arguments = @($resultFile, 'spaces here', 'quote"inside', 'trailing slash\', '', 'x\" spaces')
    & (Join-Path $projectRoot 'arc.ps1') -Track vr -Action run -Application (Join-Path $OutputDirectory 'launcher-probe.exe') -LayerDirectory $OutputDirectory -AppArgs $arguments -SerializeVulkan -Wait
    if ((Get-Content -LiteralPath $resultFile -Raw) -ne 'PASS') { throw 'Child process environment/argument check failed.' }
    $expected = @('PARENT_PATH', 'PARENT_LAYER', 'PARENT_FLAG', 'PARENT_LOG')
    for ($i = 0; $i -lt $variables.Count; $i++) {
        if ([Environment]::GetEnvironmentVariable($variables[$i], 'Process') -cne $expected[$i]) {
            throw "Launcher modified parent variable $($variables[$i])."
        }
    }
    Write-Host 'PASS: process-local layer activation, inherited settings, argument quoting, and parent environment preservation.'
} finally {
    foreach ($name in $variables) { [Environment]::SetEnvironmentVariable($name, $saved[$name], 'Process') }
}
