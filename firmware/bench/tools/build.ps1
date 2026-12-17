param(
    [string]$Fqbn = "esp32:esp32:esp32",
    [string]$StateRoot = (Join-Path $env:LOCALAPPDATA "MarineIoTBench\8dc5a0c"),
    [switch]$InitializeFreshKeys
)
$ErrorActionPreference = "Stop"
$repo = (& git -C $PSScriptRoot rev-parse --show-toplevel)
if ($LASTEXITCODE -ne 0 -or !$repo) { throw "Git repository not found." }
$repo = ($repo | Select-Object -First 1).Trim()
$head = (& git -C $repo rev-parse HEAD)
if ($LASTEXITCODE -ne 0) { throw "Could not identify Git HEAD." }
$bench = Join-Path $repo "firmware\bench"
$lib = Join-Path $repo "firmware\libraries\MarineProtocol"
$root = [IO.Path]::GetFullPath($StateRoot)
$repoFull = [IO.Path]::GetFullPath($repo).TrimEnd([char[]]@('\','/'))
if ($root.Equals($repoFull,[StringComparison]::OrdinalIgnoreCase) -or
    $root.StartsWith($repoFull + [IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)) {
    throw "Keep the local state/key directory outside the repository."
}

$keyFile = Join-Path $root "BenchKeys.h"
if (!(Test-Path -LiteralPath $root)) {
    if (!$InitializeFreshKeys) { throw "No local bench state. For completely new, unprovisioned hardware only, use -InitializeFreshKeys." }
    New-Item -ItemType Directory -Path $root | Out-Null
    $rng = [Security.Cryptography.RandomNumberGenerator]::Create()
    try {
        $a = New-Object byte[] 16
        $b = New-Object byte[] 16
        $domain = New-Object byte[] 4
        do { $rng.GetBytes($domain); $net = [BitConverter]::ToUInt32($domain,0) } while ($net -eq 0)
        $rng.GetBytes($a)
        do { $rng.GetBytes($b) } while ([Convert]::ToBase64String($a) -eq [Convert]::ToBase64String($b))
        $hexA = ($a | ForEach-Object { "0x{0:X2}" -f $_ }) -join ","
        $hexB = ($b | ForEach-Object { "0x{0:X2}" -f $_ }) -join ","
        $hexNet = "0x{0:X8}u" -f $net
        $keyText = "#pragma once`r`n#include <stdint.h>`r`nnamespace bench {`r`nconstexpr uint32_t networkId = $hexNet;`r`nconst uint8_t uplinkKey[16] = {$hexA};`r`nconst uint8_t downlinkKey[16] = {$hexB};`r`n}`r`n"
        [IO.File]::WriteAllText($keyFile,$keyText,[Text.Encoding]::ASCII)
    } finally { $rng.Dispose() }
} else {
    if (!(Test-Path -LiteralPath $keyFile -PathType Leaf)) {
        throw "Existing bench directory is missing keys. Refusing to replace identities."
    }
    if ($InitializeFreshKeys) { throw "Existing bench keys are preserved. Run without -InitializeFreshKeys." }
}
$keyText = [IO.File]::ReadAllText($keyFile)
if ($keyText -notmatch 'networkId\s*=\s*0x[0-9A-Fa-f]{8}u;' -or
    $keyText -notmatch 'uplinkKey\[16\]\s*=\s*\{(?:0x[0-9A-Fa-f]{2},){15}0x[0-9A-Fa-f]{2}\};' -or
    $keyText -notmatch 'downlinkKey\[16\]\s*=\s*\{(?:0x[0-9A-Fa-f]{2},){15}0x[0-9A-Fa-f]{2}\};') {
    throw "Invalid bench key file; refusing to replace it."
}

$cliCmd = Get-Command arduino-cli.exe -ErrorAction SilentlyContinue
if ($cliCmd) { $cli = $cliCmd.Source }
else {
    $cli = Get-ChildItem -Path @("C:\Program Files\Arduino IDE","$env:LOCALAPPDATA\Programs\Arduino IDE") -Filter arduino-cli.exe -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty FullName
}
if (!$cli -or !(Test-Path -LiteralPath $cli -PathType Leaf)) { throw "Arduino CLI not found." }
& $cli version
if ($LASTEXITCODE -ne 0) { throw "Arduino CLI could not start." }

$run = Join-Path $root ("run-" + [guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $run | Out-Null
$g = Join-Path $run "MarineBenchGateway"
$b = Join-Path $run "MarineBenchBuoy"
$files = @{
    MarineBenchGateway = @("MarineBenchGateway.ino","App.cpp","BenchCommon.h","HardwareConfig.h")
    MarineBenchBuoy = @("MarineBenchBuoy.ino","App.cpp","BenchCommon.h","HardwareConfig.h","Sensors.h","Sensors.cpp")
}
foreach ($role in @("MarineBenchGateway","MarineBenchBuoy")) {
    $target = Join-Path $run $role
    New-Item -ItemType Directory -Path $target | Out-Null
    foreach ($name in $files[$role]) {
        Copy-Item -LiteralPath (Join-Path (Join-Path $bench $role) $name) -Destination $target
    }
    Copy-Item -LiteralPath $keyFile -Destination (Join-Path $target "BenchKeys.h")
}
$build = Join-Path $run "build"
$gb = Join-Path $build "gateway"
$bb = Join-Path $build "buoy"
New-Item -ItemType Directory -Path $build | Out-Null
New-Item -ItemType Directory -Path $gb,$bb | Out-Null
Write-Host "FQBN: $Fqbn"
Write-Host "BUILD_GATEWAY"
& $cli compile --fqbn $Fqbn --library $lib --output-dir $gb $g
if ($LASTEXITCODE -ne 0) { throw "Gateway build failed. Nothing flashed." }
Write-Host "BUILD_BUOY"
& $cli compile --fqbn $Fqbn --library $lib --output-dir $bb $b
if ($LASTEXITCODE -ne 0) { throw "Buoy build failed. Nothing flashed." }
$meta = [ordered]@{ base="$head"; protocolBase="8dc5a0ca10608ae99de2169d9ffaa5c46a7f9d82"; fqbn=$Fqbn; cli=$cli; gatewaySketch=$g; gatewayBuild=$gb; buoySketch=$b; buoyBuild=$bb }
$meta | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $root "latest-build.json") -Encoding ASCII
Write-Host "BENCH_BUILD_OK"
Write-Host "Gateway build: $gb"
Write-Host "Buoy build: $bb"
Write-Host "No upload, filesystem format, NVS write, commit, or push performed."
