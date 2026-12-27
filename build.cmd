@echo off
setlocal
cd /d "%~dp0"
if not exist build mkdir build
call env.cmd || exit /b 1
rc /nologo /fo build\defaults.res src\defaults.rc || exit /b 1
if not exist build\0.3.DL-1\CEntity.obj (call build_api.cmd || exit /b 1)
if not exist build\0.3.DL-1\CTextDrawSelection.obj (call build_api.cmd || exit /b 1)
if not exist build\0.3.DL-1\CRect.obj (cl %FLAGS% /c /Fo:build\0.3.DL-1\\ %SAMP%\CPoint.cpp %SAMP%\CRect.cpp || exit /b 1)
if not exist build\imgui_widgets.obj (
 cl %FLAGS% /c /Fo:build\\ vendor\imgui\imgui.cpp vendor\imgui\imgui_widgets.cpp vendor\imgui\imgui_draw.cpp vendor\imgui\imgui_tables.cpp vendor\imgui\backends\imgui_impl_win32.cpp vendor\imgui\backends\imgui_impl_dx9.cpp || exit /b 1
)
cl %FLAGS% /c /Fo:build\\ src\main.cpp src\actors.cpp src\client.cpp src\menu.cpp src\capture.cpp src\chatui.cpp src\gameplay.cpp src\roleplay.cpp src\copyanim.cpp src\packs.cpp src\updates.cpp src\compat.cpp || exit /b 1
cl /nologo /O2 /MT /c /Fo:build\miniz_tinfl.obj vendor\miniz\miniz_tinfl.c || exit /b 1
link /nologo /DLL /MACHINE:X86 /OPT:REF /OPT:ICF /OUT:build\SyncMP.asi build\defaults.res build\main.obj build\menu.obj build\capture.obj build\chatui.obj build\gameplay.obj build\roleplay.obj build\copyanim.obj build\packs.obj build\updates.obj winhttp.lib build\compat.obj build\miniz_tinfl.obj bcrypt.lib build\actors.obj build\client.obj build\DynAddress.obj build\sampapi.obj build\CVector.obj build\imgui*.obj build\0.3.DL-1\*.obj build\0.3.7-R1\*.obj build\0.3.7-R3-1\*.obj build\0.3.7-R5-1\*.obj shell32.lib user32.lib gdi32.lib d3d9.lib windowscodecs.lib ole32.lib dwmapi.lib comctl32.lib imm32.lib || exit /b 1
dumpbin /headers /dependents build\SyncMP.asi >build\headers.txt
