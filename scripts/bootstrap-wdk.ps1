$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
$dependencies = Get-Content (Join-Path $projectRoot 'dependencies.json') -Raw | ConvertFrom-Json
$version = $dependencies.windowsWdk.version
$packageRoot = Join-Path $projectRoot 'external/windows-wdk'
$destination = Join-Path $packageRoot 'microsoft.windows.wdk.x64'
$marker = Join-Path $destination ".complete-$version"
if (Test-Path -LiteralPath $marker) { Write-Host "WDK $version is ready."; return }
New-Item -ItemType Directory -Path $packageRoot -Force | Out-Null
$archive = Join-Path $packageRoot "microsoft.windows.wdk.x64.$version.zip"
$url = "https://api.nuget.org/v3-flatcontainer/microsoft.windows.wdk.x64/$version/microsoft.windows.wdk.x64.$version.nupkg"
Write-Host "Downloading official Windows Driver Kit $version into the workspace"
& curl.exe --fail --silent --show-error --location --retry 2 --connect-timeout 20 --max-time 240 --output $archive $url
if ($LASTEXITCODE -ne 0) { throw 'WDK package download failed.' }
New-Item -ItemType Directory -Path $destination -Force | Out-Null
& tar.exe -xf $archive -C $destination
if ($LASTEXITCODE -ne 0) { throw 'WDK package extraction failed.' }
New-Item -ItemType File -Path $marker -Force | Out-Null
Write-Host "WDK ready at $destination"
