<#
.SYNOPSIS
  Start a PsyRate session.
.EXAMPLE
  .\tools\run_experiment.ps1 -Config Experiments/demo_osc.json -Participant P07 -Session 1
  .\tools\run_experiment.ps1 -Config Experiments/demo_slider.json -Participant P01 -Desktop
  .\tools\run_experiment.ps1 -Config Experiments/demo_osc.json -Participant AUTO -AutoTest   # headless pipeline test
#>
param(
  [string]$Config = "Experiments/demo_slider.json",
  [string]$Participant = "TEST",
  [int]$Session = 1,
  [switch]$Desktop,
  [switch]$AutoTest,
  [string]$Audio = "",
  [string]$Engine = "E:\UNREALENGINE\UE_5.8"
)
$root = Split-Path -Parent $PSScriptRoot
$project = Join-Path $root "PsyRateLab.uproject"
$ueArgs = @($project, "-game", "-PsyConfig=$Config", "-Participant=$Participant", "-Session=$Session", "-log")
if ($Audio) { $ueArgs += "-PsyAudio=$Audio" }
if ($AutoTest) {
  $exe = Join-Path $Engine "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
  $ueArgs += @("-nullrhi", "-nosound", "-unattended", "-PsyAutoRespond", "-PsyQuitOnEnd", "-PsyTimeScale=0.05")
} else {
  $exe = Join-Path $Engine "Engine\Binaries\Win64\UnrealEditor.exe"
  if ($Desktop) { $ueArgs += @("-nohmd", "-windowed", "-ResX=1600", "-ResY=900") }
}
Write-Host "$exe $($ueArgs -join ' ')"
& $exe @ueArgs
