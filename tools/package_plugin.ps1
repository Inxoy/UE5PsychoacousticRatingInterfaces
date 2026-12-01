<#
.SYNOPSIS
  Compile the PsyRate plugin into a ready-made binary package (Win64: editor DLLs + Development/Shipping libs).
.EXAMPLE
  .\tools\package_plugin.ps1
  .\tools\package_plugin.ps1 -Zip      # also writes Build\PsyRate_UE5.8_Win64.zip
#>
param(
  [string]$Engine = "E:\UNREALENGINE\UE_5.8",
  [switch]$Zip
)
$root = Split-Path -Parent $PSScriptRoot
$out = Join-Path $root "Build\PsyRate_UE5.8_Win64"
if (Test-Path $out) { Remove-Item -Recurse -Force $out }
& (Join-Path $Engine "Engine\Build\BatchFiles\RunUAT.bat") BuildPlugin "-Plugin=$root\Plugins\PsyRate\PsyRate.uplugin" "-Package=$out" -TargetPlatforms=Win64 -Rocket
if ($LASTEXITCODE -ne 0) { Write-Error "BuildPlugin failed ($LASTEXITCODE)"; exit $LASTEXITCODE }
if ($Zip) {
  $zipPath = "$out.zip"
  if (Test-Path $zipPath) { Remove-Item $zipPath }
  Compress-Archive -Path "$out\*" -DestinationPath $zipPath
  Write-Host "Wrote $zipPath"
}
Write-Host "Package: $out  ->  copy this folder to <YourProject>\Plugins\PsyRate"
