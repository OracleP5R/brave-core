@echo off
rem Copyright (c) 2026 The Brave Authors. All rights reserved.
rem This Source Code Form is subject to the terms of the Mozilla Public
rem License, v. 2.0. If a copy of the MPL was not distributed with this file,
rem You can obtain one at https://mozilla.org/MPL/2.0/.
setlocal
set "BRAVE_PORTABLE_SCRIPT=%~f0"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "$s=[IO.File]::ReadAllText($env:BRAVE_PORTABLE_SCRIPT); $m='# BEGIN PORTABLE POWERSHELL'; $i=$s.LastIndexOf($m); if ($i -lt 0) { throw 'Embedded script not found' }; & ([scriptblock]::Create($s.Substring($i + $m.Length)))"
set "RESULT=%ERRORLEVEL%"
if not "%RESULT%"=="0" echo Build failed. See the output above.
pause
exit /b %RESULT%
# BEGIN PORTABLE POWERSHELL
$ErrorActionPreference = 'Stop'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
try {
  $root = [IO.Path]::GetFullPath((Split-Path -Parent $env:BRAVE_PORTABLE_SCRIPT)).TrimEnd('\')
  if ($root -notmatch '^[A-Za-z]:\\' -or $root -match '\s') {
    throw 'Place this file in a local NTFS folder with no spaces, for example C:\BravePortable.'
  }
  if (-not [Environment]::Is64BitOperatingSystem) { throw '64-bit Windows is required.' }
  $driveLetter = $root.Substring(0, 1)
  $drive = Get-Volume -DriveLetter $driveLetter -ErrorAction Stop
  if ($drive.FileSystem -ne 'NTFS') { throw 'The build folder must be on NTFS.' }
  $free = [math]::Round((Get-PSDrive -Name $driveLetter).Free / 1073741824, 1)
  Write-Host "Build folder: $root`nFree disk space: $free GB"
  Write-Host 'A first build typically needs at least 100 GB free; reruns also need substantial free space.'
  $alreadySynced = Test-Path (Join-Path $root 'src\chrome\VERSION')
  if (-not $alreadySynced -and $free -lt 100) { throw 'A first build requires at least 100 GB free before starting.' }
  if ($alreadySynced -and $free -lt 20) { throw 'Less than 20 GB is free. Free space before continuing.' }

  $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
  $principal = New-Object Security.Principal.WindowsPrincipal($identity)
  if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    Write-Host 'Administrator approval is needed to install missing Windows prerequisites.'
    Write-Host 'Windows, Visual Studio and SDK installers can make changes outside this folder.'
    $args = '/d /c ""' + $env:BRAVE_PORTABLE_SCRIPT + '""'
    $child = Start-Process -FilePath $env:ComSpec -Verb RunAs -ArgumentList $args -Wait -PassThru
    exit $child.ExitCode
  }
  $tools = Join-Path $root 'tools'
  $cache = Join-Path $root 'downloads'
  $homeDir = Join-Path $root 'home'
  $temp = Join-Path $root 'temp'
  foreach ($dir in @($tools, $cache, $homeDir, $temp, (Join-Path $homeDir 'AppData\Roaming'), (Join-Path $homeDir 'AppData\Local'))) {
    [void][IO.Directory]::CreateDirectory($dir)
  }
  $env:TEMP = $temp; $env:TMP = $temp
  function Download([string]$url, [string]$file) {
    if (Test-Path -LiteralPath $file) {
      if ((Get-Item -LiteralPath $file).Length -gt 0) { Write-Host "Reusing $file"; return }
      Remove-Item -LiteralPath $file -Force
    }
    Write-Host "Downloading $url"
    $partial = "$file.partial"
    try {
      Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile $partial
      Move-Item -LiteralPath $partial -Destination $file -Force
    } catch {
      Remove-Item -LiteralPath $partial -Force -ErrorAction SilentlyContinue
      throw
    }
  }
  $state = Join-Path $root 'portable-state'
  [void][IO.Directory]::CreateDirectory($state)
  function Set-TrackedDword([string]$path, [string]$name, [string]$journal) {
    $keyExists = Test-Path -LiteralPath $path
    $key = if ($keyExists) { Get-Item -LiteralPath $path } else { $null }
    $hasValue = $keyExists -and ($key.GetValueNames() -contains $name)
    $current = if ($hasValue) { $key.GetValue($name) } else { $null }
    if ($current -eq 1) { Write-Host "$name already enabled"; return }
    if ((-not (Test-Path -LiteralPath $journal)) -or (Test-Path -LiteralPath "$journal.restored")) {
      $record = [ordered]@{ path = $path; name = $name; keyExisted = $keyExists;
        existed = $hasValue; value = $current;
        kind = if ($hasValue) { [string]$key.GetValueKind($name) } else { $null } }
      $record | ConvertTo-Json | Set-Content -LiteralPath $journal -Encoding UTF8
    }
    Remove-Item -LiteralPath "$journal.restored" -Force -ErrorAction SilentlyContinue
    if (-not $keyExists) { [void](New-Item -Path $path -Force) }
    [void](New-ItemProperty -Path $path -Name $name -Value 1 -PropertyType DWord -Force)
    Write-Host "Enabled $name (previous state recorded for cleanup)."
  }
  Set-TrackedDword 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\AppModelUnlock' `
    'AllowDevelopmentWithoutDevLicense' (Join-Path $state 'developer-mode.json')
  Set-TrackedDword 'HKLM:\SYSTEM\CurrentControlSet\Control\FileSystem' `
    'LongPathsEnabled' (Join-Path $state 'long-paths.json')

  $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
  function Find-VS([bool]$requireComponents) {
    if (-not (Test-Path -LiteralPath $vswhere)) { return $null }
    $arguments = @('-version', '[18.0,19.0)', '-products', '*')
    if ($requireComponents) {
      $arguments += @('-requires', 'Microsoft.VisualStudio.Workload.NativeDesktop',
        'Microsoft.VisualStudio.Component.VC.ATLMFC')
    }
    $arguments += @('-property', 'installationPath')
    return (& $vswhere @arguments | Select-Object -First 1)
  }
  $vs = Find-VS $true
  if (-not $vs) {
    $existingVS = Find-VS $false
    $bootstrapper = Join-Path $cache 'vs_community_2026.exe'
    Download 'https://aka.ms/vs/18/stable/vs_community.exe' $bootstrapper
    if ($existingVS) {
      $installer = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vs_installer.exe'
      if (-not (Test-Path -LiteralPath $installer)) { throw 'Visual Studio Installer was not found; repair the existing installation first.' }
      $targetVS = $existingVS
      $vsArgs = @('modify', '--installPath', ('"' + $targetVS + '"'))
      $description = "Modified pre-existing Visual Studio: $targetVS"
    } else {
      $installer = $bootstrapper
      $targetVS = Join-Path $tools 'vs2026'
      $newVSJournal = Join-Path $state 'new-vs-path.txt'
      if ((Test-Path -LiteralPath $targetVS) -and -not (Test-Path -LiteralPath $newVSJournal)) {
        throw "Visual Studio target already exists but is not tracked by this build: $targetVS"
      }
      if (-not (Test-Path -LiteralPath $newVSJournal)) {
        Set-Content -LiteralPath $newVSJournal -Value $targetVS -Encoding UTF8
      }
      Remove-Item -LiteralPath (Join-Path $state 'new-vs-uninstalled.txt') -Force -ErrorAction SilentlyContinue
      $vsArgs = @('--installPath', ('"' + $targetVS + '"'))
      $description = "New Visual Studio installation requested at: $targetVS"
    }
    $journal = Join-Path $state 'visual-studio-install.txt'
    if (-not (Test-Path -LiteralPath $journal)) {
      @($description, 'The Visual Studio Installer can also write shared files and registry entries outside the build folder.') |
        Set-Content -LiteralPath $journal -Encoding UTF8
    }
    $vsArgs += @('--passive', '--wait', '--norestart', '--includeRecommended',
      '--add', 'Microsoft.VisualStudio.Workload.NativeDesktop',
      '--add', 'Microsoft.VisualStudio.Component.VC.ATLMFC')
    Write-Host "Installing missing Visual Studio components: $targetVS"
    $p = Start-Process -FilePath $installer -ArgumentList $vsArgs -Wait -PassThru
    if ($p.ExitCode -eq 3010) { throw 'Visual Studio requests a reboot. Restart Windows and rerun this launcher.' }
    if ($p.ExitCode -ne 0) { throw "Visual Studio setup exited with $($p.ExitCode); inspect Visual Studio Installer and retry." }
    $vs = Find-VS $true
    if (-not $vs) { throw 'Required Visual Studio components were not detected after setup; reboot or inspect Visual Studio Installer.' }
  }
  $env:vs2026_install = $vs
  Write-Host "Using Visual Studio: $vs"

  $kits = (Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows Kits\Installed Roots' -ErrorAction SilentlyContinue).KitsRoot10
  if (-not $kits -or -not (Test-Path (Join-Path $kits 'Include\10.0.28000.0')) -or -not (Test-Path (Join-Path $kits 'Debuggers\x64\dbghelp.dll'))) {
    $sdk = Join-Path $cache 'winsdksetup-10.0.28000.2270.exe'
    Download 'https://go.microsoft.com/fwlink/?linkid=2370315' $sdk
    $journal = Join-Path $state 'windows-sdk-install.txt'
    if (-not (Test-Path -LiteralPath $journal)) {
      @('Windows SDK 10.0.28000.2270 installation was attempted.',
        'The SDK installer can write shared files and registry entries outside the build folder.',
        "SDK root before setup: $kits") | Set-Content -LiteralPath $journal -Encoding UTF8
    }
    $sdkArgs = @('/features', '+', '/quiet', '/norestart', '/ceip', 'off', '/log',
      ('"' + (Join-Path $state 'windows-sdk-install.log') + '"'))
    Write-Host 'Installing the Windows SDK and Debugging Tools (shared system components).'
    $p = Start-Process -FilePath $sdk -ArgumentList $sdkArgs -Wait -PassThru
    if ($p.ExitCode -eq 3010) { throw 'Windows SDK setup requests a reboot. Restart Windows and rerun this launcher.' }
    if ($p.ExitCode -ne 0) { throw "Windows SDK setup exited with $($p.ExitCode); inspect portable-state\windows-sdk-install.log." }
    $kits = (Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows Kits\Installed Roots' -ErrorAction SilentlyContinue).KitsRoot10
    if (-not $kits -or -not (Test-Path (Join-Path $kits 'Include\10.0.28000.0')) -or -not (Test-Path (Join-Path $kits 'Debuggers\x64\dbghelp.dll'))) {
      throw 'Windows SDK headers or Debugging Tools were not found after setup; inspect the SDK setup log.'
    }
  }
  $env:HOME = $homeDir
  $env:APPDATA = Join-Path $homeDir 'AppData\Roaming'
  $env:LOCALAPPDATA = Join-Path $homeDir 'AppData\Local'
  $env:XDG_CACHE_HOME = Join-Path $homeDir '.cache'
  $env:npm_config_cache = Join-Path $homeDir 'npm-cache'
  $env:PNPM_HOME = Join-Path $tools 'pnpm'
  $env:GIT_CONFIG_GLOBAL = Join-Path $homeDir '.gitconfig'
  $env:GIT_CONFIG_NOSYSTEM = '1'
  $env:DEPOT_TOOLS_WIN_TOOLCHAIN = '0'
  $gitRoot = Join-Path $tools 'git'
  $gitExe = Join-Path $gitRoot 'cmd\git.exe'
  if (-not (Test-Path -LiteralPath $gitExe)) {
    $archive = Join-Path $cache 'PortableGit-2.56.1.2-64-bit.7z.exe'
    Download 'https://github.com/git-for-windows/git/releases/download/v2.56.1.windows.2/PortableGit-2.56.1.2-64-bit.7z.exe' $archive
    [void][IO.Directory]::CreateDirectory($gitRoot)
    $p = Start-Process -FilePath $archive -ArgumentList @('-y', "-o$gitRoot") -Wait -PassThru
    if ($p.ExitCode -ne 0 -or -not (Test-Path -LiteralPath $gitExe)) { throw 'Portable Git extraction failed. Remove its cached archive and tools\git before retrying.' }
  }
  $nodeRoot = Join-Path $tools 'node-v26.14.0-win-x64'
  if (-not (Test-Path (Join-Path $nodeRoot 'node.exe'))) {
    $archive = Join-Path $cache 'node-v26.14.0-win-x64.zip'
    Download 'https://nodejs.org/dist/v26.14.0/node-v26.14.0-win-x64.zip' $archive
    Expand-Archive -LiteralPath $archive -DestinationPath $tools -Force
  }
  $pythonRoot = Join-Path $tools 'python'
  if (-not (Test-Path (Join-Path $pythonRoot 'tools\python.exe'))) {
    $archive = Join-Path $cache 'python-3.12.10.zip'
    Download 'https://www.nuget.org/api/v2/package/python/3.12.10' $archive
    Expand-Archive -LiteralPath $archive -DestinationPath $pythonRoot -Force
  }
  $env:Path = "$gitRoot\cmd;$nodeRoot;$pythonRoot\tools;$env:PNPM_HOME;$env:Path"
  if (-not (Test-Path (Join-Path $env:PNPM_HOME 'pnpm.cmd'))) {
    & (Join-Path $nodeRoot 'npm.cmd') install --global --prefix $env:PNPM_HOME pnpm@11.28.11
    if ($LASTEXITCODE -ne 0) { throw 'Installing local pnpm failed.' }
  }
  $env:npm_config_store_dir = Join-Path $homeDir 'pnpm-store'
  & $gitExe config --global core.autocrlf false
  & $gitExe config --global core.longpaths true
  & $gitExe config --global user.name 'Brave Builder'
  & $gitExe config --global user.email 'brave-builder@example.invalid'
  $src = Join-Path $root 'src'
  $brave = Join-Path $src 'brave'
  [void][IO.Directory]::CreateDirectory($src)
  if (-not (Test-Path (Join-Path $brave '.git'))) {
    if (Test-Path -LiteralPath $brave) { throw 'The src\brave folder exists but is not a Git checkout. Inspect it before retrying.' }
    Write-Host 'Cloning the current repository snapshot without full Git history.'
    & $gitExe clone --depth 1 --single-branch https://github.com/OracleP5R/brave-core.git $brave
    if ($LASTEXITCODE -ne 0) {
      throw 'Cloning brave-core failed. Check your connection and retry. If src\brave remains, inspect it before removing or renaming it.'
    }
  } else {
    & $gitExe -C $brave rev-parse --verify HEAD 2>$null | Out-Null
    if ($LASTEXITCODE -ne 0) {
      throw 'The existing src\brave checkout has no valid HEAD. Inspect it before removing or renaming it, then retry.'
    }
    Write-Host 'Reusing existing brave-core checkout; it will not be updated automatically.'
  }
  $envFile = Join-Path $brave '.env'
  if (-not (Test-Path -LiteralPath $envFile)) {
    @('is_brave_release_build=0','brave_google_api_key=not-a-real-key','brave_safebrowsing_api_key=not-a-real-key','brave_services_key=not-a-real-key','brave_stats_api_key=not-a-real-key','brave_sync_endpoint=https://sync-v2.brave.com/v2','google_default_client_id=not-a-real-id','google_default_client_secret=not-a-real-secret','service_key_aichat=not-a-real-key','service_key_search=not-a-real-key','service_key_stt=not-a-real-key') | Set-Content -LiteralPath $envFile
  }
  function Repair-InvalidLastChange([string]$BraveDir) {
    $lastChange = Join-Path $root 'src\build\util\LASTCHANGE'
    $timeFile = "$lastChange.committime"
    if (-not (Test-Path -LiteralPath $lastChange) -or
        -not (Test-Path -LiteralPath $timeFile)) {
      throw 'LASTCHANGE files are missing. Complete Chromium sync and hooks before building.'
    }
    $revision = Get-Content -LiteralPath $lastChange -Raw
    $timeText = ([string](Get-Content -LiteralPath $timeFile -Raw)).Trim()
    [long]$timestamp = 0
    $validTime = [long]::TryParse($timeText, [ref]$timestamp) -and
      $timestamp -gt 2142000 -and $timestamp -le 4294967295
    if ($validTime -and $revision -notmatch '(?m)^LASTCHANGE=0{40}\s*$') { return }

    $head = @(& $gitExe -C $BraveDir log -1 '--format=%H %ct' HEAD)
    if ($LASTEXITCODE -ne 0 -or $head.Count -ne 1) {
      throw 'Could not obtain the Brave checkout HEAD and timestamp for LASTCHANGE.'
    }
    $match = [regex]::Match($head[0], '^([0-9a-fA-F]{40}) ([0-9]+)$')
    if (-not $match.Success) {
      throw 'Could not parse the Brave checkout HEAD and timestamp for LASTCHANGE.'
    }
    $hash = $match.Groups[1].Value
    [long]$timestamp = $match.Groups[2].Value
    if ($timestamp -le 2142000 -or $timestamp -gt 4294967295) {
      throw 'Brave checkout HEAD has an invalid Windows build timestamp.'
    }
    $year = [DateTimeOffset]::FromUnixTimeSeconds($timestamp).UtcDateTime.Year
    Write-Host 'WARNING: LASTCHANGE has no valid version commit; using the actual Brave HEAD revision and commit time for this local test build.'
    [IO.File]::WriteAllText($lastChange, "LASTCHANGE=$hash`nLASTCHANGE_YEAR=$year`n", [Text.Encoding]::ASCII)
    [IO.File]::WriteAllText($timeFile, $timestamp.ToString(), [Text.Encoding]::ASCII)
  }

  Push-Location $brave
  try {
    $pnpm = Join-Path $env:PNPM_HOME 'pnpm.cmd'
    if ((Test-Path (Join-Path $root '.brave_latest_successful_sync.json')) -and (Test-Path (Join-Path $src 'chrome\VERSION'))) {
      & $pnpm run sync --no-history
    } else {
      & $pnpm run init --no-history
    }
    if ($LASTEXITCODE -ne 0) { throw 'Chromium sync failed.' }
    Repair-InvalidLastChange $brave
    & $pnpm run create_dist Release --skip_signing
    if ($LASTEXITCODE -ne 0) { throw 'Installer build failed.' }
  } finally { Pop-Location }
  $out = Join-Path $src 'out\Release'
  $installer = Get-ChildItem -Path $out -Filter 'brave_installer*.exe' | Select-Object -First 1
  if (-not $installer) { throw "No brave_installer*.exe found in $out." }
  $dest = Join-Path $root 'installer'
  [void][IO.Directory]::CreateDirectory($dest)
  Copy-Item -LiteralPath $installer.FullName -Destination $dest -Force
  Write-Host "SUCCESS: unsigned test installer at $dest\$($installer.Name)"
  exit 0
} catch {
  Write-Host "FAILED: $($_.Exception.Message)" -ForegroundColor Red
  Write-Host $_.ScriptStackTrace
  exit 1
}
