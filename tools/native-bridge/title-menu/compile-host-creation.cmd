@echo off
call "%TEMP%\stonks-msvc-buildtools\VC\Auxiliary\Build\vcvars64.bat" >nul
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /DWIN32_LEAN_AND_MEAN /DNOMINMAX /I"%~dp0..\vendor" /c "%~dp0host-creation.cpp" /Fo"%~dp0host-creation.obj"
if errorlevel 1 exit /b %errorlevel%
cl.exe /nologo /std:c++20 /EHsc /MD /O2 /W4 /DWIN32_LEAN_AND_MEAN /DNOMINMAX /I"%~dp0..\vendor" /c "%~dp0host-creation-hooks.cpp" /Fo"%~dp0host-creation-hooks.obj"
exit /b %errorlevel%
