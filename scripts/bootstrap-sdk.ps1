$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
$sdkVersion = '10.0.28000.3231'
$packageRoot = Join-Path $projectRoot 'external/windows-sdk'
New-Item -ItemType Directory -Path $packageRoot -Force | Out-Null
foreach ($package in @('microsoft.windows.sdk.cpp', 'microsoft.windows.sdk.cpp.x64')) {
    $destination = Join-Path $packageRoot $package
    if (Test-Path (Join-Path $destination '.complete')) { continue }
    $archive = Join-Path $packageRoot "$package.$sdkVersion.zip"
    $url = "https://api.nuget.org/v3-flatcontainer/$package/$sdkVersion/$package.$sdkVersion.nupkg"
    Write-Host "Downloading $package $sdkVersion"
    & curl.exe --fail --silent --show-error --location --retry 2 --connect-timeout 20 --max-time 240 --output $archive $url
    if ($LASTEXITCODE -ne 0) { throw "SDK package download failed: $package" }
    New-Item -ItemType Directory -Path $destination -Force | Out-Null
    & tar.exe -xf $archive -C $destination
    if ($LASTEXITCODE -ne 0) { throw "SDK package extraction failed: $package" }
    New-Item -ItemType File -Path (Join-Path $destination '.complete') -Force | Out-Null
}
Write-Host "SDK packages are local to $packageRoot"
