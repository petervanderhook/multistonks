@echo off
call "%TEMP%\stonks-msvc-buildtools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /Fo"%~dp0trace-policy-check.obj" /Fe"%~dp0trace-policy-check.exe" "%~dp0trace-policy-check.cpp"
if errorlevel 1 exit /b %errorlevel%
"%~dp0trace-policy-check.exe" > "%~dp0trace-policy-check-results.json"
exit /b %errorlevel%
