@echo off
setlocal
powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0resume.ps1"
set "resume_status=%ERRORLEVEL%"
if not "%resume_status%"=="0" pause
exit /b %resume_status%
