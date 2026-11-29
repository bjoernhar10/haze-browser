#Requires -Version 7.2
# Copyright 2026 The Haze Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file.

<#
.SYNOPSIS
  The Windows part of scripts/ci.sh smoke: starts haze.exe once and checks
  the window title, the profile folder and that nothing landed in Chromium's.

.DESCRIPTION
  scripts\ci_smoke.ps1 dev|release SHOTS_DIR

  Runs on a throwaway CI runner, so it uses the default profile location on
  purpose: that location is part of what is being checked.
#>

[CmdletBinding()]
param(
  [Parameter(Mandatory, Position = 0)]
  [ValidateSet('dev', 'release')]
  [string] $Config,

  [Parameter(Mandatory, Position = 1)]
  [string] $Shots
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing, System.Windows.Forms

$HazeRoot = Split-Path -Parent $PSScriptRoot
$OutDir = Join-Path $HazeRoot ('build\src\' + ($Config -eq 'dev' ? 'out\Dev' : 'out\Release'))
$Exe = Join-Path $OutDir 'haze.exe'
New-Item -ItemType Directory -Force -Path $Shots | Out-Null
$failed = $false

if (-not (Test-Path -LiteralPath $Exe)) { throw "no $Exe" }
$info = (Get-Item -LiteralPath $Exe).VersionInfo
Write-Host "haze.exe: $($info.ProductName) $($info.ProductVersion), $($info.FileDescription)"
if ($info.ProductName -ne 'Haze') { Write-Host 'error: ProductName is not Haze'; $failed = $true }

$process = Start-Process -FilePath $Exe -ArgumentList '--no-first-run', 'about:blank' -PassThru
Start-Sleep -Seconds 30
if ($process.HasExited) { throw "haze.exe exited at start with $($process.ExitCode)" }

$titles = @(Get-Process -Name haze | Where-Object { $_.MainWindowTitle } | ForEach-Object MainWindowTitle)
Write-Host "windows: $($titles -join ' | ')"
if (-not ($titles | Where-Object { $_ -like '*Haze' })) { Write-Host 'error: no window titled Haze'; $failed = $true }

$bounds = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
$bitmap = [System.Drawing.Bitmap]::new($bounds.Width, $bounds.Height)
$graphics = [System.Drawing.Graphics]::FromImage($bitmap)
$graphics.CopyFromScreen($bounds.Location, [System.Drawing.Point]::Empty, $bounds.Size)
$bitmap.Save((Join-Path $Shots 'windows.png'), [System.Drawing.Imaging.ImageFormat]::Png)
$graphics.Dispose(); $bitmap.Dispose()

Stop-Process -Name haze -ErrorAction SilentlyContinue
Start-Sleep -Seconds 5

$userData = Join-Path $env:LOCALAPPDATA 'Haze\User Data'
if (Test-Path -LiteralPath $userData) { Write-Host "profile: $userData" }
else { Write-Host "error: no profile at $userData"; $failed = $true }
$chromium = Join-Path $env:LOCALAPPDATA 'Chromium\User Data'
if (Test-Path -LiteralPath $chromium) { Write-Host "error: Haze also wrote $chromium"; $failed = $true }

if ($failed) { exit 1 }
