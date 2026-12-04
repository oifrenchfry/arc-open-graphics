param(
    [ValidateSet('vr', 'driver')][string]$Track = 'vr',
    [ValidateSet('status', 'prepare', 'build', 'test', 'run')][string]$Action = 'status',
    [string]$Application,
    [string[]]$AppArgs = @(),
    [switch]$SerializeVulkan,
    [switch]$Wait,
    [string]$LayerDirectory
)
$ErrorActionPreference = 'Stop'
$projectRoot = $PSScriptRoot
if ($Track -eq 'driver') {
    $status = Get-Content (Join-Path $projectRoot 'driver/status.json') -Raw | ConvertFrom-Json
    if ($Action -eq 'status') { $status | ConvertTo-Json -Depth 6; return }
    if ($Action -eq 'prepare') {
        & (Join-Path $projectRoot 'scripts/fetch-sources.ps1') -Track driver
        if (!$?) { throw 'Driver source preparation failed.' }
        & (Join-Path $projectRoot 'scripts/bootstrap-sdk.ps1')
        & (Join-Path $projectRoot 'scripts/bootstrap-wdk.ps1')
        return
    }
    if ($Action -eq 'build') { & (Join-Path $projectRoot 'scripts/build-driver.ps1'); return }
    if ($Action -eq 'test') { & (Join-Path $projectRoot 'scripts/build-driver.ps1') -Test; return }
    throw 'The kernel milestone is compile-only and deliberately refuses registration. Hardware initialization and open UMD are not implemented; no install/run path is available.'
}
switch ($Action) {
    'status' {
        Write-Host 'VR track: OpenXR tracing layer plus optional Vulkan queue serialization. Uses installed driver; no headset fix verified.'
    }
    'prepare' {
        & (Join-Path $projectRoot 'scripts/fetch-sources.ps1') -Track vr
        if (!$?) { throw 'VR source preparation failed.' }
        & (Join-Path $projectRoot 'scripts/bootstrap-sdk.ps1')
        if (!$?) { throw 'SDK preparation failed.' }
    }
    'build' { & (Join-Path $projectRoot 'scripts/build.ps1') -Track vr }
    'test' { & (Join-Path $projectRoot 'scripts/build.ps1') -Track vr -Test }
    'run' {
        if (!$Application) { throw '-Application must identify the OpenXR application executable.' }
        $executable = (Resolve-Path -LiteralPath $Application).Path
        if (![IO.File]::Exists($executable) -or [IO.Path]::GetExtension($executable) -ine '.exe') {
            throw '-Application must be an existing Windows .exe file.'
        }
        $layerRoot = if ($LayerDirectory) { (Resolve-Path -LiteralPath $LayerDirectory).Path } else { Join-Path $projectRoot 'out' }
        foreach ($filename in @('arc_vr_layer.dll', 'arc_vr_layer.json')) {
            if (!(Test-Path -LiteralPath (Join-Path $layerRoot $filename))) { throw 'Build the VR track first.' }
        }
        function ConvertTo-WindowsArgument([string]$Value) {
            if ($Value.Length -gt 0 -and $Value -notmatch '[\s"]') { return $Value }
            $escaped = [regex]::Replace($Value, '(\\*)"', '$1$1\"')
            $escaped = [regex]::Replace($escaped, '(\\+)$', '$1$1')
            return '"' + $escaped + '"'
        }
        $start = New-Object System.Diagnostics.ProcessStartInfo
        $start.FileName = $executable
        $start.WorkingDirectory = Split-Path $executable -Parent
        $start.UseShellExecute = $false
        $start.Arguments = (@($AppArgs | ForEach-Object { ConvertTo-WindowsArgument $_ }) -join ' ')
        $existingPath = $start.EnvironmentVariables['XR_API_LAYER_PATH']
        $start.EnvironmentVariables['XR_API_LAYER_PATH'] = if ($existingPath) { "$layerRoot;$existingPath" } else { $layerRoot }
        $layerName = 'XR_APILAYER_ARC_vr_compat'
        $existingLayers = $start.EnvironmentVariables['XR_ENABLE_API_LAYERS']
        $start.EnvironmentVariables['XR_ENABLE_API_LAYERS'] = if ($existingLayers) { "$layerName;$existingLayers" } else { $layerName }
        $start.EnvironmentVariables['ARC_VR_SERIALIZE_VULKAN'] = if ($SerializeVulkan) { '1' } else { '0' }
        $logRoot = Join-Path $layerRoot 'logs'
        New-Item -ItemType Directory -Path $logRoot -Force | Out-Null
        $logFile = Join-Path $logRoot ("vr-{0}.log" -f [Guid]::NewGuid().ToString('N'))
        $start.EnvironmentVariables['ARC_VR_LOG'] = $logFile
        Write-Host "Launching with process-local OpenXR layer. Log: $logFile"
        if ($SerializeVulkan) { Write-Host 'Experimental queue serialization enabled; it may reduce performance.' }
        $process = [Diagnostics.Process]::Start($start)
        Write-Host "Started PID $($process.Id). Parent environment and registry were not changed."
        if ($Wait) {
            $process.WaitForExit()
            $childExitCode = $process.ExitCode
            $process.Dispose()
            if ($childExitCode -ne 0) { throw "Application exited with code $childExitCode." }
            return
        }
        $process.Dispose()
    }
}
