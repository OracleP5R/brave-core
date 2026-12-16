# Copyright (c) 2026 The Brave Authors. All rights reserved.
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this file,
# You can obtain one at https://mozilla.org/MPL/2.0/.

<#
.SYNOPSIS
One-click bootstrap and unsigned Brave installer build for Windows 10 x64.

.DESCRIPTION
Starting from a clean Windows 10 x64 machine, this script:

  * self-elevates to Administrator,
  * asks where to save the finished installer, whether to shut down when done,
    and whether to close non-essential apps/Explorer to free memory,
  * maximizes the build console and restores Explorer unless shutdown runs,
  * enables Developer Mode / long paths and adds a Defender exclusion,
  * installs Git, Node.js 26, Python 3, pnpm and Chocolatey when missing,
  * caches downloaded installers and reuses an existing Chromium checkout,
  * installs the Visual Studio 2026 (18.0) Community "Desktop development
    with C++" workload with ATL/MFC components,
  * installs the exact Windows 11 SDK 10.0.28000.2270 pinned by Chromium
    160.0.8195.35 (works on Windows 10),
  * clones this repository into <RootDir>\src\brave and checks out <Branch>,
  * writes a local .env with dummy API keys (required by is_official_build),
  * runs a shallow `pnpm run init --no-history` on first run, incremental
    `pnpm run sync` on reruns, and `pnpm run create_dist Release --skip_signing`,
  * copies the resulting unsigned installer into the chosen destination.

The result is for local testing only. It is unsigned and uses placeholder
service keys; do not distribute it.

.PARAMETER RootDir
Build root. Must be on an NTFS drive, have no spaces, and have ~100 GB free.
Default: C:\brave-build

.PARAMETER RepoUrl
Repository to clone. Default: this fork.

.PARAMETER Branch
Branch or tag to build. Default: master (the repository's default branch).

.PARAMETER BuildConfig
Brave build configuration passed to create_dist. Default: Release.

.PARAMETER InstallerDir
Folder to copy the finished installer into. When omitted, an Explorer folder
picker asks for it at startup.

.PARAMETER ShutdownWhenDone
Shut down automatically after a successful build. When omitted, a Yes/No
dialog asks at startup.

.PARAMETER CloseUnneededApps
Close non-essential visible apps and Windows Explorer before building. When
omitted, a Yes/No dialog asks at startup. Explorer is restored at the end
unless shutdown was actually scheduled; other closed apps are not reopened.

.PARAMETER NoPrompt
Skip all startup dialogs. Uses <RootDir>\installer as the destination, does
not shut down, and does not close apps.

.PARAMETER FullHistory
Fetch full Chromium Git history instead of the default shallow checkout.
Uses more disk space.

.PARAMETER MinFreeGB
Fail before building if the build drive has less than this much free space.
Default: 100.

.PARAMETER SkipPrereqs
Skip installing toolchains and assume they are already present. Windows
Developer Mode/long-path settings and Git configuration are still applied.

.PARAMETER SkipSync
Skip both `pnpm run init` and the incremental `pnpm run sync` step.

.PARAMETER NoPause
Do not wait for Enter before the window closes.

.EXAMPLE
# From an elevated or normal PowerShell prompt:
.\script\build-installer-windows.ps1

.EXAMPLE
# Double-click the companion .cmd launcher instead:
.\script\build-installer-windows.cmd

.EXAMPLE
# Unattended: save to a fixed folder and shut down when finished:
.\script\build-installer-windows.ps1 -InstallerDir D:\builds -ShutdownWhenDone -NoPause
#>

[CmdletBinding()]
param(
  [string]$RootDir = 'C:\brave-build',
  [string]$RepoUrl = 'https://github.com/OracleP5R/brave-core.git',
  [string]$Branch = 'master',
  [ValidateSet('Release', 'Component', 'Static', 'Debug')]
  [string]$BuildConfig = 'Release',
  [string]$InstallerDir = '',
  [switch]$ShutdownWhenDone,
  [switch]$CloseUnneededApps,
  [switch]$NoPrompt,
  [switch]$FullHistory,
  [int]$MinFreeGB = 100,
  [switch]$SkipPrereqs,
  [switch]$SkipSync,
  [switch]$NoPause
)

$ErrorActionPreference = 'Stop'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

# Functions have their own PSBoundParameters; preserve the script arguments
# before an elevation restart so explicit overrides are not lost.
$script:LaunchParameters = @{}
foreach ($entry in $PSBoundParameters.GetEnumerator()) {
  $script:LaunchParameters[$entry.Key] = $entry.Value
}

$script:InstallerDir = $InstallerDir
$script:ShutdownWhenDone = $ShutdownWhenDone
$script:ShutdownChoiceSpecified = $PSBoundParameters.ContainsKey('ShutdownWhenDone')
$script:CloseUnneededApps = $CloseUnneededApps
$script:CloseChoiceSpecified = $PSBoundParameters.ContainsKey('CloseUnneededApps')
$script:ExplorerWasClosed = $false
$script:NoPrompt = $NoPrompt
$script:NoPause = $NoPause
$script:FullHistory = $FullHistory
$script:MinFreeGB = $MinFreeGB
$script:DidScheduleShutdown = $false

function Write-Step([string]$Message) {
  Write-Host "`n==> $Message" -ForegroundColor Cyan
}
function Write-Info([string]$Message) {
  Write-Host "    $Message"
}
function Write-Warn([string]$Message) {
  Write-Host "    WARNING: $Message" -ForegroundColor Yellow
}

function Get-BuildChoices {
  $needsFolderPicker = (-not $script:InstallerDir) -and (-not $script:NoPrompt)
  $needsShutdownPrompt = (-not $script:ShutdownChoiceSpecified) `
    -and (-not $script:NoPrompt)
  $needsCleanupPrompt = (-not $script:CloseChoiceSpecified) `
    -and (-not $script:NoPrompt)
  if ($needsFolderPicker -or $needsShutdownPrompt -or $needsCleanupPrompt) {
    Add-Type -AssemblyName System.Windows.Forms
  }

  if (-not $script:InstallerDir) {
    if ($script:NoPrompt) {
      $script:InstallerDir = Join-Path $RootDir 'installer'
    } else {
      $dialog = New-Object System.Windows.Forms.FolderBrowserDialog
      $dialog.Description = 'Choose the folder where the finished Brave installer should be saved.'
      $dialog.RootFolder = 17  # Environment.SpecialFolder.MyComputer
      $dialog.ShowNewFolderButton = $true
      # AutoUpgradeEnabled only exists on newer Windows Forms; Windows
      # PowerShell 5.1 uses .NET Framework and does not expose it.
      if ($dialog.PSObject.Properties.Name -contains 'AutoUpgradeEnabled') {
        $dialog.AutoUpgradeEnabled = $true
      }
      $initialPath = if (Test-Path -LiteralPath $RootDir) {
        $RootDir
      } else {
        $env:SystemDrive + '\'
      }
      $dialog.SelectedPath = $initialPath
      $result = $dialog.ShowDialog()
      if ($result -ne [System.Windows.Forms.DialogResult]::OK) {
        [void][System.Windows.Forms.MessageBox]::Show(
          'No save location was selected. The build was cancelled.',
          'Brave installer build',
          [System.Windows.Forms.MessageBoxButtons]::OK,
          [System.Windows.Forms.MessageBoxIcon]::Information)
        exit 1
      }
      $script:InstallerDir = $dialog.SelectedPath
    }
  }

  if (-not $script:ShutdownChoiceSpecified) {
    if ($script:NoPrompt) {
      $script:ShutdownWhenDone = $false
    } else {
      $answer = [System.Windows.Forms.MessageBox]::Show(
        "Shut down this computer automatically after the installer has been saved?`n`nAny unsaved work in other applications will be lost.",
        'Brave installer build',
        [System.Windows.Forms.MessageBoxButtons]::YesNo,
        [System.Windows.Forms.MessageBoxIcon]::Question,
        [System.Windows.Forms.MessageBoxDefaultButton]::Button2)
      $script:ShutdownWhenDone = (
        $answer -eq [System.Windows.Forms.DialogResult]::Yes)
    }
  }

  if (-not $script:CloseChoiceSpecified) {
    if ($script:NoPrompt) {
      $script:CloseUnneededApps = $false
    } else {
      $restoreNote = if ($script:ShutdownWhenDone) {
        'Explorer will not be restored because shutdown is selected.'
      } else {
        'Explorer will be restored when the build finishes.'
      }
      $answer = [System.Windows.Forms.MessageBox]::Show(
        "Close non-essential visible apps and Windows Explorer before building to free memory?`n`nUnsaved work in other apps will be lost. The PowerShell window will be maximized. $restoreNote",
        'Brave installer build',
        [System.Windows.Forms.MessageBoxButtons]::YesNo,
        [System.Windows.Forms.MessageBoxIcon]::Question,
        [System.Windows.Forms.MessageBoxDefaultButton]::Button2)
      $script:CloseUnneededApps = (
        $answer -eq [System.Windows.Forms.DialogResult]::Yes)
    }
  }

  $destinationPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath(
    $script:InstallerDir)
  [void][System.IO.Directory]::CreateDirectory($destinationPath)
  Write-Info "Installer destination: $script:InstallerDir"
  if ($script:ShutdownWhenDone) {
    Write-Warn 'Automatic shutdown is enabled; save any other work now.'
  }
}

function Set-ConsoleFullScreen {
  if (-not ('BraveBuilderConsoleWindow' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class BraveBuilderConsoleWindow {
  [DllImport("kernel32.dll")]
  public static extern IntPtr GetConsoleWindow();
  [DllImport("user32.dll")]
  public static extern bool ShowWindow(IntPtr hWnd, int nCmdShow);
  [DllImport("user32.dll")]
  public static extern bool SetForegroundWindow(IntPtr hWnd);
}
'@
  }
  $hwnd = [BraveBuilderConsoleWindow]::GetConsoleWindow()
  if ($hwnd -eq [IntPtr]::Zero) {
    $hwnd = (Get-Process -Id $PID).MainWindowHandle
  }
  if ($hwnd -ne [IntPtr]::Zero) {
    [void][BraveBuilderConsoleWindow]::ShowWindow($hwnd, 3)
    [void][BraveBuilderConsoleWindow]::SetForegroundWindow($hwnd)
  } else {
    Write-Warn 'Could not find the console window to maximize.'
  }
}

function Get-AncestorProcessIds {
  $ids = @($PID)
  $current = $PID
  for ($i = 0; $i -lt 8; $i++) {
    $proc = Get-CimInstance Win32_Process -Filter "ProcessId = $current" `
      -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $proc -or $proc.ParentProcessId -eq 0) { break }
    $ids += [int]$proc.ParentProcessId
    $current = [int]$proc.ParentProcessId
  }
  return $ids
}

function Close-UnneededApps {
  if (-not $script:CloseUnneededApps) { return }

  Write-Step 'Closing non-essential visible apps and Windows Explorer'
  Set-ConsoleFullScreen

  $sessionId = (Get-Process -Id $PID).SessionId
  $userName = [Security.Principal.WindowsIdentity]::GetCurrent().Name
  $ancestorIds = Get-AncestorProcessIds
  $protected = @(
    'explorer', 'powershell', 'pwsh', 'powershell_ise', 'conhost', 'cmd',
    'WindowsTerminal', 'OpenConsole', 'ApplicationFrameHost',
    'ShellExperienceHost', 'StartMenuExperienceHost', 'SearchHost',
    'TextInputHost', 'dwm', 'winlogon', 'csrss', 'smss', 'services',
    'lsass', 'svchost', 'fontdrvhost', 'audiodg', 'MsMpEng',
    'SecurityHealthService', 'SecurityHealthSystray', 'RuntimeBroker',
    'sihost', 'taskhostw', 'ctfmon', 'WUDFHost', 'spoolsv',
    'SearchIndexer', 'consent', 'TrustedInstaller', 'TiWorker',
    'LogonUI', 'LockApp', 'UserOOBEBroker'
  )

  $candidates = @(Get-Process -IncludeUserName -ErrorAction SilentlyContinue |
    Where-Object {
      $_.SessionId -eq $sessionId -and
      $_.MainWindowHandle -ne 0 -and
      $_.Id -notin $ancestorIds -and
      $_.ProcessName -notin $protected -and
      $_.UserName -and
      $_.UserName -ieq $userName
    })
  foreach ($app in $candidates) {
    Write-Info "Closing $($app.ProcessName) (PID $($app.Id))"
    [void]$app.CloseMainWindow()
  }
  Start-Sleep -Seconds 5
  foreach ($app in $candidates) {
    if (-not $app.HasExited) {
      Stop-Process -Id $app.Id -Force -ErrorAction SilentlyContinue
    }
  }

  $explorers = @(Get-Process explorer -ErrorAction SilentlyContinue |
    Where-Object { $_.SessionId -eq $sessionId })
  if ($explorers.Count -gt 0) {
    foreach ($shell in $explorers) {
      Stop-Process -Id $shell.Id -Force -ErrorAction SilentlyContinue
    }
    $script:ExplorerWasClosed = $true
    Write-Info 'Windows Explorer closed; the build console stays maximized.'
  } else {
    Write-Info 'Windows Explorer was not running.'
  }
}

function Restore-Explorer {
  if (-not $script:ExplorerWasClosed) { return }
  if ($script:DidScheduleShutdown) {
    Write-Info 'Skipping Explorer restore because shutdown is scheduled.'
    return
  }
  $sessionId = (Get-Process -Id $PID).SessionId
  $running = @(Get-Process explorer -ErrorAction SilentlyContinue |
    Where-Object { $_.SessionId -eq $sessionId })
  if ($running.Count -eq 0) {
    Start-Process explorer.exe
    Write-Info 'Windows Explorer restored.'
  }
}

function Test-Admin {
  $principal = New-Object Security.Principal.WindowsPrincipal(
    [Security.Principal.WindowsIdentity]::GetCurrent())
  return $principal.IsInRole(
    [Security.Principal.WindowsBuiltInRole]::Administrator)
}

function Restart-Elevated {
  # An encoded command preserves spaces, quotes, and explicit false switches
  # without relying on powershell.exe -File's switch-argument parsing.
  $scriptPath = $PSCommandPath.Replace("'", "''")
  $command = "& '$scriptPath'"
  foreach ($entry in $script:LaunchParameters.GetEnumerator()) {
    if ($entry.Value -is [System.Management.Automation.SwitchParameter]) {
      $value = if ($entry.Value.IsPresent) { '$true' } else { '$false' }
      $command += ' -' + $entry.Key + ':' + $value
    } else {
      $value = ([string]$entry.Value).Replace("'", "''")
      $command += ' -' + $entry.Key + " '$value'"
    }
  }
  $encoded = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($command))
  $argList = @('-Sta', '-NoProfile', '-ExecutionPolicy', 'Bypass',
    '-EncodedCommand', $encoded)
  try {
    $proc = Start-Process -FilePath 'powershell.exe' -Verb RunAs `
      -ArgumentList $argList -Wait -PassThru
    exit $proc.ExitCode
  } catch {
    Write-Host "Elevation was cancelled or failed: $($_.Exception.Message)" `
      -ForegroundColor Red
    exit 1
  }
}

function Download-File([string[]]$Urls, [string]$OutFile, [switch]$Force) {
  if (-not $Force -and (Test-Path -LiteralPath $OutFile)) {
    $cached = Get-Item -LiteralPath $OutFile
    if ($cached.Length -gt 0) {
      Write-Info "Using cached download: $OutFile"
      return
    }
  }
  foreach ($url in $Urls) {
    $tempFile = "$OutFile.tmp"
    Remove-Item -LiteralPath $tempFile -Force -ErrorAction SilentlyContinue
    try {
      Write-Info "Downloading $url"
      Invoke-WebRequest -Uri $url -OutFile $tempFile -UseBasicParsing `
        -ErrorAction Stop
      Move-Item -LiteralPath $tempFile -Destination $OutFile -Force
      return
    } catch {
      Remove-Item -LiteralPath $tempFile -Force -ErrorAction SilentlyContinue
      Write-Warn "Download failed: $($_.Exception.Message)"
    }
  }
  throw "Could not download any of: $($Urls -join ', ')"
}

function Refresh-Path {
  $machine = [Environment]::GetEnvironmentVariable('Path', 'Machine')
  $user = [Environment]::GetEnvironmentVariable('Path', 'User')
  $env:Path = "$machine;$user;$env:APPDATA\npm"
}

function Enable-WindowsBuildPrereqs {
  Write-Step 'Checking Windows Developer Mode and long paths'
  $devModeKey = 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\AppModelUnlock'
  $devMode = (Get-ItemProperty -Path $devModeKey `
    -Name 'AllowDevelopmentWithoutDevLicense' `
    -ErrorAction SilentlyContinue).AllowDevelopmentWithoutDevLicense
  if ($devMode -ne 1) {
    New-Item -Path $devModeKey -Force | Out-Null
    New-ItemProperty -Path $devModeKey `
      -Name 'AllowDevelopmentWithoutDevLicense' -Value 1 `
      -PropertyType DWord -Force | Out-Null
  } else {
    Write-Info 'Developer Mode already enabled'
  }

  $fsKey = 'HKLM:\SYSTEM\CurrentControlSet\Control\FileSystem'
  $longPaths = (Get-ItemProperty -Path $fsKey -Name 'LongPathsEnabled' `
    -ErrorAction SilentlyContinue).LongPathsEnabled
  if ($longPaths -ne 1) {
    New-ItemProperty -Path $fsKey -Name 'LongPathsEnabled' -Value 1 `
      -PropertyType DWord -Force | Out-Null
  } else {
    Write-Info 'Long paths already enabled'
  }

  try {
    $prefs = Get-MpPreference -ErrorAction Stop
    if ($prefs.ExclusionPath -notcontains $RootDir) {
      Add-MpPreference -ExclusionPath $RootDir -ErrorAction Stop
      Write-Info "Added Windows Defender exclusion for $RootDir"
    } else {
      Write-Info 'Windows Defender exclusion already present'
    }
  } catch {
    Write-Warn "Could not check Defender exclusions: $($_.Exception.Message)"
  }
}

function Ensure-Chocolatey {
  if (Get-Command choco -ErrorAction SilentlyContinue) {
    Write-Info 'Chocolatey already installed'
    return
  }
  Write-Step 'Installing Chocolatey'
  $installer = Join-Path $ToolsDir 'install-chocolatey.ps1'
  Download-File @('https://community.chocolatey.org/install.ps1') $installer
  & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $installer | Out-Null
  Refresh-Path
  if (-not (Get-Command choco -ErrorAction SilentlyContinue)) {
    throw 'Chocolatey installation did not put choco.exe on PATH.'
  }
}

function Ensure-Git {
  $git = Get-Command git -ErrorAction SilentlyContinue
  if ($git) {
    $versionText = (& git --version).Trim()
    $versionMatch = [regex]::Match($versionText, '(\d+\.\d+\.\d+)')
    if ($versionMatch.Success) {
      $version = [version]$versionMatch.Groups[1].Value
      if ($version -ge [version]'2.41') {
        Write-Info "Git $version already installed"
        return
      }
      Write-Warn "Git $version is older than 2.41; upgrading."
    } else {
      Write-Warn "Could not parse Git version '$versionText'; upgrading."
    }
    & choco upgrade -y git --no-progress
  } else {
    Write-Step 'Installing Git for Windows'
    & choco install -y git --no-progress
  }
  if ($LASTEXITCODE -ne 0) { throw 'Chocolatey could not install Git.' }
  Refresh-Path
  if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
    throw 'Git installation did not put git.exe on PATH.'
  }
}

function Configure-Git {
  Write-Step 'Configuring Git for a Chromium checkout'
  & git config --global core.autocrlf false
  & git config --global core.filemode false
  & git config --global core.preloadindex true
  & git config --global core.fscache true
  & git config --global branch.autosetuprebase always
  & git config --global core.longpaths true
  if (-not (& git config --global user.name)) {
    & git config --global user.name 'Brave Builder'
  }
  if (-not (& git config --global user.email)) {
    & git config --global user.email 'brave-builder@example.invalid'
  }
}

function Ensure-Node26 {
  $node = Get-Command node -ErrorAction SilentlyContinue
  if ($node) {
    $version = (& node --version).Trim()
    $major = [int](($version -replace '^v', '').Split('.')[0])
    if ($major -ge 26) {
      Write-Info "Node.js $version already installed"
      return
    }
  }

  Write-Step 'Installing Node.js 26 (or newer 26.x)'
  $index = Invoke-WebRequest -Uri 'https://nodejs.org/dist/latest-v26.x/' `
    -UseBasicParsing -ErrorAction Stop
  $match = [regex]::Match(
    $index.Content, 'href="(node-v26\.\d+\.\d+-x64\.msi)"')
  if (-not $match.Success) {
    throw 'Could not find a Node.js 26 x64 MSI on nodejs.org.'
  }
  $msiName = $match.Groups[1].Value
  $url = 'https://nodejs.org/dist/latest-v26.x/' + $msiName
  $msi = Join-Path $ToolsDir $msiName
  Download-File @($url) $msi

  $proc = Start-Process -FilePath 'msiexec.exe' -Wait -PassThru `
    -ArgumentList @('/i', ('"' + $msi + '"'), '/quiet', '/norestart')
  if ($proc.ExitCode -ne 0) {
    throw "Node.js installer exited with $($proc.ExitCode)."
  }
  Refresh-Path
  if (-not (Get-Command node -ErrorAction SilentlyContinue)) {
    throw 'Node.js installation did not put node.exe on PATH.'
  }
}

function Ensure-Python {
  if (Get-Command python -ErrorAction SilentlyContinue) {
    Write-Info 'Python already installed'
    return
  }
  Write-Step 'Installing Python 3'
  & choco install -y python3 --no-progress
  if ($LASTEXITCODE -ne 0) { throw 'Chocolatey could not install Python 3.' }
  Refresh-Path
  if (-not (Get-Command python -ErrorAction SilentlyContinue)) {
    throw 'Python installation did not put python.exe on PATH.'
  }
}

function Ensure-Pnpm {
  $pnpm = Get-Command pnpm -ErrorAction SilentlyContinue
  if ($pnpm) {
    $versionText = (& pnpm --version).Trim()
    $versionMatch = [regex]::Match($versionText, '(\d+\.\d+\.\d+)')
    if ($versionMatch.Success) {
      $version = [version]$versionMatch.Groups[1].Value
      if ($version -ge [version]'11.28.11') {
        Write-Info "pnpm $version already installed"
        return
      }
      Write-Warn "pnpm $version is older than 11.28.11; upgrading."
    }
  }
  Write-Step 'Installing/upgrading pnpm'
  & npm install -g pnpm@latest
  if ($LASTEXITCODE -ne 0) { throw 'npm could not install pnpm.' }
  Refresh-Path
  if (-not (Get-Command pnpm -ErrorAction SilentlyContinue)) {
    throw 'pnpm installation did not put pnpm on PATH.'
  }
}

function Get-VS2026InstallPath {
  $vswhere = 'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe'
  if (-not (Test-Path $vswhere)) {
    return $null
  }
  return (& $vswhere -version '[18.0,19.0)' -products '*' `
    -requires Microsoft.VisualStudio.Workload.NativeDesktop `
      Microsoft.VisualStudio.Component.VC.ATLMFC `
    -property installationPath | Select-Object -First 1)
}

function Ensure-VisualStudio {
  $vsPath = Get-VS2026InstallPath
  if ($vsPath) {
    Write-Info "Visual Studio 2026 with required C++ components already installed: $vsPath"
    return
  }

  Write-Step 'Installing Visual Studio 2026 Community with C++ workloads'
  $bootstrapper = Join-Path $ToolsDir 'vs_community_2026.exe'
  Download-File @(
    'https://aka.ms/vs/18/stable/vs_community.exe',
    'https://aka.ms/vs/stable/vs_community.exe'
  ) $bootstrapper

  $vsArgs = @(
    '--passive', '--wait', '--norestart',
    '--locale', 'en-US',
    '--includeRecommended',
    '--add', 'Microsoft.VisualStudio.Workload.NativeDesktop',
    '--add', 'Microsoft.VisualStudio.Component.VC.ATLMFC'
  )
  $proc = Start-Process -FilePath $bootstrapper -ArgumentList $vsArgs `
    -Wait -PassThru
  if ($proc.ExitCode -ne 0 -and $proc.ExitCode -ne 3010) {
    throw "Visual Studio installer exited with $($proc.ExitCode)."
  }
  if (-not (Get-VS2026InstallPath)) {
    Write-Warn 'VS 2026 with required components was not detected; a reboot may be required.'
  }
}

function Ensure-WindowsSdk {
  $installedRoots = 'HKLM:\SOFTWARE\Microsoft\Windows Kits\Installed Roots'
  $kitsRoot = (Get-ItemProperty -Path $installedRoots `
    -ErrorAction SilentlyContinue).KitsRoot10
  if ($kitsRoot -and
      (Test-Path (Join-Path $kitsRoot 'Include\10.0.28000.0')) -and
      (Test-Path (Join-Path $kitsRoot 'Debuggers\x64\dbghelp.dll'))) {
    Write-Info 'Windows SDK 10.0.28000 and Debugging Tools already installed'
    return
  }

  Write-Step 'Installing Windows SDK 10.0.28000.2270'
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
}

function Set-VsEnvironment {
  Write-Step 'Configuring the local (non-hermetic) Windows toolchain'
  if ($env:DEPOT_TOOLS_WIN_TOOLCHAIN -ne '0') {
    [Environment]::SetEnvironmentVariable(
      'DEPOT_TOOLS_WIN_TOOLCHAIN', '0', 'User')
  }
  $env:DEPOT_TOOLS_WIN_TOOLCHAIN = '0'

  $vs2026 = Get-VS2026InstallPath
  if (-not $vs2026) {
    throw 'Visual Studio 2026 with NativeDesktop and VC.ATLMFC was not found.'
  }
  $env:vs2026_install = $vs2026
  Write-Info "vs2026_install=$vs2026"
}

function Ensure-Workspace {
  Write-Step "Preparing workspace at $RootDir"
  $srcDir = Join-Path $RootDir 'src'
  $braveDir = Join-Path $srcDir 'brave'

  if (Test-Path (Join-Path $braveDir '.git')) {
    Write-Info 'Existing brave-core checkout found; updating it'
    & git -C $braveDir fetch --prune origin | ForEach-Object { Write-Host $_ }
    if ($LASTEXITCODE -ne 0) { throw 'git fetch failed.' }
    & git -C $braveDir checkout $Branch | ForEach-Object { Write-Host $_ }
    if ($LASTEXITCODE -ne 0) { throw "git checkout $Branch failed." }
    & git -C $braveDir symbolic-ref -q HEAD | Out-Null
    if ($LASTEXITCODE -eq 0) {
      & git -C $braveDir pull --ff-only | ForEach-Object { Write-Host $_ }
      if ($LASTEXITCODE -ne 0) { throw 'git pull --ff-only failed.' }
    }
  } else {
    New-Item -ItemType Directory -Force -Path $srcDir | Out-Null
    & git clone $RepoUrl $braveDir | ForEach-Object { Write-Host $_ }
    if ($LASTEXITCODE -ne 0) { throw 'git clone failed.' }
    & git -C $braveDir checkout $Branch | ForEach-Object { Write-Host $_ }
    if ($LASTEXITCODE -ne 0) { throw "git checkout $Branch failed." }
  }
  return $braveDir
}

function Ensure-DotEnv([string]$BraveDir) {
  Write-Step 'Writing local .env with dummy official-build keys'
  # Release builds set is_official_build=true, which asserts these GN args are
  # non-empty. These are deliberately fake: the installer is for local testing.
  $defaults = [ordered]@{
    'is_brave_release_build' = '0'
    'brave_google_api_key' = 'not-a-real-key'
    'brave_safebrowsing_api_key' = 'not-a-real-key'
    'brave_services_key' = 'not-a-real-key'
    'brave_stats_api_key' = 'not-a-real-key'
    'brave_sync_endpoint' = 'https://sync-v2.brave.com/v2'
    'google_default_client_id' = 'not-a-real-id'
    'google_default_client_secret' = 'not-a-real-secret'
    'service_key_aichat' = 'not-a-real-key'
    'service_key_search' = 'not-a-real-key'
    'service_key_stt' = 'not-a-real-key'
  }

  $envFile = Join-Path $BraveDir '.env'
  if (-not (Test-Path $envFile)) {
    $lines = @(
      '# Created by script/build-installer-windows.ps1.',
      '# Dummy values for local, unsigned installer builds only.'
    )
    foreach ($key in $defaults.Keys) {
      $lines += "$key=$($defaults[$key])"
    }
    Set-Content -Path $envFile -Value $lines
    return
  }

  $existing = Get-Content -Path $envFile -Raw
  foreach ($key in $defaults.Keys) {
    if ($existing -notmatch "(?m)^$([regex]::Escape($key))=") {
      Add-Content -Path $envFile -Value "$key=$($defaults[$key])"
    }
  }
}

function Test-WorkspaceInitialized {
  $syncMarker = Join-Path $RootDir '.brave_latest_successful_sync.json'
  $chromiumVersion = Join-Path (Join-Path $RootDir 'src') 'chrome\VERSION'
  return ((Test-Path -LiteralPath $syncMarker) -and
    (Test-Path -LiteralPath $chromiumVersion))
}

function Repair-InvalidLastChange([string]$BraveDir) {
  $lastChange = Join-Path $RootDir 'src\build\util\LASTCHANGE'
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

  $head = @(& git -C $BraveDir log -1 '--format=%H %ct' HEAD)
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
  Write-Warn 'LASTCHANGE has no valid version commit; using the actual Brave HEAD revision and commit time for this local test build.'
  [IO.File]::WriteAllText($lastChange, "LASTCHANGE=$hash`nLASTCHANGE_YEAR=$year`n", [Text.Encoding]::ASCII)
  [IO.File]::WriteAllText($timeFile, $timestamp.ToString(), [Text.Encoding]::ASCII)
}

function Invoke-Build([string]$BraveDir) {
  Push-Location $BraveDir
  try {
    if (-not $SkipSync) {
      $historyArgs = @()
      if (-not $script:FullHistory) {
        $historyArgs += '--no-history'
      }
      if (Test-WorkspaceInitialized) {
        Write-Step 'Existing Chromium checkout found; running incremental sync'
        & pnpm run sync @historyArgs
        if ($LASTEXITCODE -ne 0) { throw 'pnpm run sync failed.' }
      } else {
        Write-Step 'First run: syncing Chromium and dependencies (this can take hours)'
        & pnpm run init @historyArgs
        if ($LASTEXITCODE -ne 0) { throw 'pnpm run init failed.' }
      }
    }

    Repair-InvalidLastChange $BraveDir
    Write-Step "Building the $BuildConfig installer (this can take hours)"
    & pnpm run create_dist $BuildConfig --skip_signing
    if ($LASTEXITCODE -ne 0) { throw 'pnpm run create_dist failed.' }
  } finally {
    Pop-Location
  }
}

function Find-Installer {
  $outDir = Join-Path (Join-Path $RootDir 'src') "out\$BuildConfig"
  $candidates = @()
  $candidates += @(Get-ChildItem -Path $outDir -Filter 'brave_installer*.exe' `
    -ErrorAction SilentlyContinue)
  $candidates += @(Get-ChildItem -Path $outDir -Filter 'Brave*Setup*.exe' `
    -ErrorAction SilentlyContinue)
  $candidates += @(Get-ChildItem -Path $outDir -Filter 'mini_installer.exe' `
    -ErrorAction SilentlyContinue)

  $installer = $candidates | Select-Object -First 1
  if (-not $installer) {
    throw "No installer found under $outDir. Check the build log above."
  }

  $destDir = $script:InstallerDir
  $destinationPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath(
    $destDir)
  [void][System.IO.Directory]::CreateDirectory($destinationPath)
  Copy-Item -LiteralPath $installer.FullName -Destination $destDir -Force
  return (Join-Path $destDir $installer.Name)
}

# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------

if (-not (Test-Admin)) {
  Write-Host 'Requesting administrator privileges...' -ForegroundColor Yellow
  Restart-Elevated
  exit
}

$stopwatch = [System.Diagnostics.Stopwatch]::StartNew()
$ToolsDir = Join-Path $RootDir '_tools'

try {
  Write-Step 'Checking host requirements'
  $os = Get-CimInstance Win32_OperatingSystem
  if ([version]$os.Version -lt [version]'10.0') {
    throw 'Windows 10 or newer is required.'
  }
  if (-not [Environment]::Is64BitOperatingSystem) {
    throw 'A 64-bit (x86-64) Windows installation is required.'
  }
  if ($RootDir -match '\s') {
    throw 'RootDir must not contain spaces; Brave/Chromium builds require it.'
  }
  if ($RootDir -notmatch '^[A-Za-z]:\\') {
    throw 'RootDir must be a local path such as C:\brave-build, not a UNC path.'
  }
  if ([int]$os.BuildNumber -le 18363) {
    Write-Warn 'Windows 10 version 1909 or older may need an updated UCRT with SDK 10.0.28000.'
  }

  New-Item -ItemType Directory -Force -Path $RootDir, $ToolsDir | Out-Null
  $driveLetter = $RootDir.Substring(0, 1)
  $volume = Get-Volume -DriveLetter $driveLetter -ErrorAction SilentlyContinue
  if ($volume -and $volume.FileSystem -ne 'NTFS') {
    throw "Drive ${driveLetter}: is $($volume.FileSystem); Chromium requires NTFS."
  }
  $oneGB = 1073741824
  $freeGB = [math]::Round((Get-PSDrive -Name $driveLetter).Free / $oneGB, 1)
  $ramGB = [math]::Round(
    (Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory / $oneGB, 1)
  Write-Info "Free disk: ${freeGB} GB; RAM: ${ramGB} GB"
  Write-Info "Minimum free-space check: $($script:MinFreeGB) GB on ${driveLetter}:"
  if ($freeGB -lt $script:MinFreeGB) {
    throw "Need at least $($script:MinFreeGB) GB free on ${driveLetter}:, found ${freeGB} GB."
  }
  if ($ramGB -lt 8) {
    Write-Warn 'Chromium recommends at least 8 GB of RAM (16 GB+ preferred).'
  }

  Write-Step 'Choosing build options'
  Get-BuildChoices
  Close-UnneededApps

  Enable-WindowsBuildPrereqs
  Configure-Git
  if (-not $SkipPrereqs) {
    Ensure-Chocolatey
    Ensure-Git
    Ensure-Node26
    Ensure-Python
    Ensure-Pnpm
    Ensure-VisualStudio
    Ensure-WindowsSdk
  }

  Set-VsEnvironment
  $BraveDir = Ensure-Workspace
  Ensure-DotEnv $BraveDir
  Invoke-Build $BraveDir
  $Installer = Find-Installer

  $stopwatch.Stop()
  Write-Host "`nSUCCESS: unsigned installer copied to:`n  $Installer" `
    -ForegroundColor Green
  Write-Host "Elapsed time: $($stopwatch.Elapsed)"
  Write-Host 'This build uses dummy API keys and is not signed. Do not distribute it.' -ForegroundColor Yellow

  if ($script:ShutdownWhenDone) {
    Write-Step 'Scheduling automatic shutdown'
    $script:DidScheduleShutdown = $true
    & shutdown.exe /s /t 0 /f
    if ($LASTEXITCODE -ne 0) {
      $script:DidScheduleShutdown = $false
      throw 'shutdown.exe could not schedule the shutdown.'
    }
    Write-Info 'The computer will shut down now.'
  }
} catch {
  Write-Host "`nFAILED: $($_.Exception.Message)" -ForegroundColor Red
  Write-Host $_.ScriptStackTrace -ForegroundColor DarkGray
  exit 1
} finally {
  Restore-Explorer
  if (-not $script:NoPause -and -not $script:DidScheduleShutdown) {
    Write-Host "`nPress Enter to exit..."
    Read-Host | Out-Null
  }
}
