@echo off
rem Copyright (c) 2026 The Brave Authors. All rights reserved.
rem This Source Code Form is subject to the terms of the Mozilla Public
rem License, v. 2.0. If a copy of the MPL was not distributed with this file,
rem You can obtain one at https://mozilla.org/MPL/2.0/.

rem One-click launcher. The PowerShell script self-elevates, asks where to save
rem the installer, whether to shut down when done, and whether to close
rem non-essential apps/Explorer; then it installs all prerequisites before
rem building an unsigned Windows installer.
powershell.exe -Sta -NoProfile -ExecutionPolicy Bypass -File "%~dp0build-installer-windows.ps1" %*
if errorlevel 1 (
  echo.
  echo The installer build failed or was cancelled. See the output above.
  pause
)
