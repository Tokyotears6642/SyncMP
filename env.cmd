@echo off
for /f "usebackq tokens=*" %%A in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%A"
if not defined VS set "VS=%ProgramFiles(x86)%\Microsoft Visual Studio\18\BuildTools"
if not defined VSCMD_VER call "%VS%\VC\Auxiliary\Build\vcvars32.bat" >nul || exit /b 1
if not defined REF set "REF=ref"
if not exist "%REF%\sdk\shared\Events.h" exit /b 1
set "SAMP=%REF%\SAMP-API\src\sampapi"
set "FLAGS=/nologo /std:c++latest /permissive /EHsc /O2 /MT /Gy /utf-8 /DGTASA /DNOMINMAX /DWIN32_LEAN_AND_MEAN /D_CRT_SECURE_NO_WARNINGS /I%REF%\sdk\shared /I%REF%\sdk\plugin_sa\game_sa\rw /I%REF%\sdk\plugin_sa\game_sa /I%REF%\SAMP-API\include /Ivendor\imgui /Isrc /MP4"

