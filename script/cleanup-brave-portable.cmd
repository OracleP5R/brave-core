@echo off
rem Copyright (c) 2026 The Brave Authors. All rights reserved.
rem This Source Code Form is subject to the terms of the Mozilla Public
rem License, v. 2.0. If a copy of the MPL was not distributed with this file,
rem You can obtain one at https://mozilla.org/MPL/2.0/.
setlocal
set "BRAVE_PORTABLE_CLEANUP=%~f0"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "$s=[IO.File]::ReadAllText($env:BRAVE_PORTABLE_CLEANUP); $m='# BEGIN CLEANUP POWERSHELL'; $i=$s.LastIndexOf($m); if ($i -lt 0) { throw 'Embedded cleanup script not found' }; & ([scriptblock]::Create($s.Substring($i + $m.Length)))"
set "RESULT=%ERRORLEVEL%"
pause
exit /b %RESULT%
# BEGIN CLEANUP POWERSHELL
$ErrorActionPreference = 'Stop'
try {
  $root = [IO.Path]::GetFullPath((Split-Path -Parent $env:BRAVE_PORTABLE_CLEANUP)).TrimEnd('\')
  $state = Join-Path $root 'portable-state'
  if (-not (Test-Path -LiteralPath $state)) {
    throw 'No portable-state folder found. Copy this cleanup script into the build folder and run it there before deleting the folder.'
  }
  $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
  $principal = New-Object Security.Principal.WindowsPrincipal($identity)
  if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    Write-Host 'Administrator approval is needed to restore recorded machine settings.'
    $args = '/d /c ""' + $env:BRAVE_PORTABLE_CLEANUP + '""'
    $child = Start-Process -FilePath $env:ComSpec -Verb RunAs -ArgumentList $args -Wait -PassThru
    exit $child.ExitCode
  }
  $report = New-Object 'System.Collections.Generic.List[string]'
  function Note([string]$line) { Write-Host $line; $report.Add($line) }
  Note "Portable Brave cleanup report: $(Get-Date -Format s)"
  Note "Build folder: $root"
  Note ''
  Note 'Close all builds and back up the installer before deleting the build folder.'
  Note 'Deleting the folder removes the checkout, local tools, downloads, configured caches and this report.'
  Note ''
  $records = @(
    @{ file = 'developer-mode.json'; path = 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\AppModelUnlock'; name = 'AllowDevelopmentWithoutDevLicense' },
    @{ file = 'long-paths.json'; path = 'HKLM:\SYSTEM\CurrentControlSet\Control\FileSystem'; name = 'LongPathsEnabled' }
  )
  foreach ($record in $records) {
    $journal = Join-Path $state $record.file
    if (-not (Test-Path -LiteralPath $journal)) {
      Note "No recorded change to $($record.name) by this build."
      continue
    }
    $snapshot = Get-Content -LiteralPath $journal -Raw | ConvertFrom-Json
    if ($snapshot.path -ne $record.path -or $snapshot.name -ne $record.name) {
      Note "MANUAL: Invalid journal $journal; no registry change was made."
      continue
    }
    if (Test-Path -LiteralPath "$journal.restored") {
      Note "$($record.name) was restored by an earlier cleanup; verify its current state if needed."
      if (-not $snapshot.keyExisted) { Note "MANUAL: Review the possibly empty registry key $($record.path)." }
      continue
    }
    $key = Get-Item -LiteralPath $record.path -ErrorAction SilentlyContinue
    $valueExists = $key -and ($key.GetValueNames() -contains $record.name)
    if (-not $valueExists -or $key.GetValue($record.name) -ne 1) {
      Note "MANUAL: $($record.path)\$($record.name) is no longer the value set by this builder; it was left unchanged."
      continue
    }
    if ($snapshot.existed -and $snapshot.kind -ne 'DWord') {
      Note "MANUAL: Restore $($record.path)\$($record.name) from $journal (original type: $($snapshot.kind))."
      continue
    }
    Write-Host "The builder enabled $($record.name). Restoring it can affect other software."
    $answer = Read-Host 'Restore its recorded previous value? Type YES to restore; Enter to leave it'
    if ($answer -cne 'YES') {
      Note "MANUAL: $($record.path)\$($record.name) remains enabled; previous state is in $journal."
      continue
    }
    try {
      if ($snapshot.existed) {
        [void](New-ItemProperty -Path $record.path -Name $record.name -Value ([int]$snapshot.value) -PropertyType DWord -Force)
      } else {
        Remove-ItemProperty -Path $record.path -Name $record.name
      }
      Note "Restored $($record.name) to its recorded previous state."
      if (-not $snapshot.keyExisted) { Note "MANUAL: Review the possibly empty registry key $($record.path); it was not removed automatically." }
      Set-Content -LiteralPath "$journal.restored" -Value 'Restored by cleanup.' -Encoding UTF8
    } catch {
      Note "MANUAL: Could not restore $($record.name): $($_.Exception.Message). Previous state: $journal"
    }
  }
  Note ''
  $vsJournal = Join-Path $state 'visual-studio-install.txt'
  if (Test-Path -LiteralPath $vsJournal) {
    Note 'Visual Studio installation or modification was attempted:'
    foreach ($line in (Get-Content -LiteralPath $vsJournal)) { Note "  $line" }
    $newVS = Join-Path $state 'new-vs-path.txt'
    $uninstalled = Join-Path $state 'new-vs-uninstalled.txt'
    $vsInstaller = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vs_installer.exe'
    if ((Test-Path -LiteralPath $newVS) -and -not (Test-Path -LiteralPath $uninstalled)) {
      $target = (Get-Content -LiteralPath $newVS -Raw).Trim()
      $expected = Join-Path $root 'tools\vs2026'
      if ($target -ieq $expected -and (Test-Path -LiteralPath $vsInstaller)) {
        Write-Host "The builder attempted a new Visual Studio instance at $target."
        Write-Host 'Removing it may affect other projects that now use it.'
        $answer = Read-Host 'Uninstall this instance using Visual Studio Installer? Type YES to uninstall'
        if ($answer -ceq 'YES') {
          $args = @('uninstall', '--installPath', ('"' + $target + '"'), '--passive', '--wait', '--norestart')
          $p = Start-Process -FilePath $vsInstaller -ArgumentList $args -Wait -PassThru
          if ($p.ExitCode -eq 0 -or $p.ExitCode -eq 3010) {
            Set-Content -LiteralPath $uninstalled -Value "Installer exit code: $($p.ExitCode)" -Encoding UTF8
            Note "Visual Studio Installer reported uninstall success (exit $($p.ExitCode)); verify shared components and reboot if requested."
          } else {
            Note "MANUAL: Visual Studio uninstall exited $($p.ExitCode); review Visual Studio Installer."
          }
        } else { Note "MANUAL: New Visual Studio instance was left at $target." }
      } else { Note 'MANUAL: Verify the new Visual Studio instance and use Visual Studio Installer to remove it if appropriate.' }
    } elseif (Test-Path -LiteralPath $uninstalled) {
      Note 'The recorded Visual Studio instance was previously sent to the uninstaller; verify it and any shared components.'
    } else {
      Note 'MANUAL: Review the pre-existing Visual Studio instance and added workloads in Visual Studio Installer.'
    }
    Note 'Do not delete its installation folder before uninstalling. Components may be shared.'
  } else { Note 'No Visual Studio install or modification was recorded by this build.' }
  $sdkJournal = Join-Path $state 'windows-sdk-install.txt'
  if (Test-Path -LiteralPath $sdkJournal) {
    Note 'MANUAL: Windows SDK installation was attempted:'
    foreach ($line in (Get-Content -LiteralPath $sdkJournal)) { Note "  $line" }
    Note 'Review the Windows SDK in Installed apps; it may be shared with other software.'
  } else { Note 'No Windows SDK installation was recorded by this build.' }
  Note ''
  Note 'UNKNOWN: Windows, antivirus, Visual Studio Installer and build tools may leave logs, caches, registry entries, or other files outside this folder. This script cannot identify or guarantee removal of all such traces.'
  Note 'The older non-portable builder is not tracked or cleaned up by this script.'
  $reportPath = Join-Path $root 'cleanup-report.txt'
  $report | Set-Content -LiteralPath $reportPath -Encoding UTF8
  Write-Host "`nReport saved to $reportPath. Copy it elsewhere before deleting the build folder."
  exit 0
} catch {
  Write-Host "Cleanup failed: $($_.Exception.Message)" -ForegroundColor Red
  exit 1
}
