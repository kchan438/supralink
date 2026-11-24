@echo off
setlocal
set "cpu=%PROCESSOR_ARCHITECTURE%"
if defined PROCESSOR_ARCHITEW6432 set "cpu=%PROCESSOR_ARCHITEW6432%"
if /i "%cpu%"=="ARM64" (
  "%~dp0arm64\SupraLinkInstaller.exe"
  exit /b
)
if /i "%cpu%"=="AMD64" (
  "%~dp0x64\SupraLinkInstaller.exe"
  exit /b
)
echo SupraLink Installer requires Windows x64 or ARM64.
pause
exit /b 1
