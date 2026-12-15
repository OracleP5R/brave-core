# Copyright (c) 2026 The Brave Authors. All rights reserved.
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this file,
# You can obtain one at https://mozilla.org/MPL/2.0/.

<#
.SYNOPSIS
Install the Windows SDK pinned by Chromium 160.0.8195.35, non-interactively.

.DESCRIPTION
Used by the GitHub Actions installer workflow. It is idempotent: if the
10.0.28000.0 headers and Debugging Tools are present, it does nothing, and
otherwise it reuses a cached installer instead of downloading it again.
#>

[CmdletBinding()]
param(
  [string]$ToolsDir = $(
    if ($env:GITHUB_WORKSPACE) {
      Join-Path $env:GITHUB_WORKSPACE '_tools'
    } else {
      Join-Path (Get-Location) '_tools'
    }
  )
)

$ErrorActionPreference = 'Stop'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

function Download-File([string[]]$Urls, [string]$OutFile) {
  if (Test-Path -LiteralPath $OutFile) {
    $cached = Get-Item -LiteralPath $OutFile
    if ($cached.Length -gt 0) {
      Write-Host "Using cached download: $OutFile"
      return
    }
  }
  foreach ($url in $Urls) {
    $tempFile = "$OutFile.tmp"
    Remove-Item -LiteralPath $tempFile -Force -ErrorAction SilentlyContinue
    try {
      Write-Host "Downloading $url"
      Invoke-WebRequest -Uri $url -OutFile $tempFile -UseBasicParsing `
        -ErrorAction Stop
      Move-Item -LiteralPath $tempFile -Destination $OutFile -Force
      return
    } catch {
      Remove-Item -LiteralPath $tempFile -Force -ErrorAction SilentlyContinue
      Write-Warning "Download failed: $($_.Exception.Message)"
    }
  }
  throw "Could not download any of: $($Urls -join ', ')"
}

$installedRoots = 'HKLM:\SOFTWARE\Microsoft\Windows Kits\Installed Roots'
$kitsRoot = (Get-ItemProperty -Path $installedRoots `
  -ErrorAction SilentlyContinue).KitsRoot10
if ($kitsRoot -and
    (Test-Path (Join-Path $kitsRoot 'Include\10.0.28000.0')) -and
    (Test-Path (Join-Path $kitsRoot 'Debuggers\x64\dbghelp.dll'))) {
  Write-Host 'Windows SDK 10.0.28000 and Debugging Tools are already installed.'
  exit 0
}

New-Item -ItemType Directory -Force -Path $ToolsDir | Out-Null
# Exact SDK build pinned by Chromium 160.0.8195.35's build/vs_toolchain.py.
$sdkUrl = 'https://go.microsoft.com/fwlink/?linkid=2370315'
$sdk = Join-Path $ToolsDir 'winsdksetup-10.0.28000.2270.exe'
$log = Join-Path $ToolsDir 'winsdksetup.log'
Download-File @($sdkUrl) $sdk

$proc = Start-Process -FilePath $sdk -Wait -PassThru -ArgumentList @(
  '/features', '+',
  '/quiet', '/norestart',
  '/ceip', 'off',
  '/log', ('"' + $log + '"')
)
if ($proc.ExitCode -ne 0 -and $proc.ExitCode -ne 3010) {
  throw "Windows SDK installer exited with $($proc.ExitCode). See $log."
}
Write-Host 'Windows SDK 10.0.28000.2270 installed.'
