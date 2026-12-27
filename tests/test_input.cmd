@echo off
setlocal
cd /d "%~dp0.."
call env.cmd || exit /b 1
if not exist build\input-test mkdir build\input-test
cl %FLAGS% /Fo:build\input-test\\ tests\native_keys.cpp src\chatlog.cpp %REF%\sdk\shared\DynAddress.cpp vendor\imgui\imgui.cpp vendor\imgui\imgui_widgets.cpp vendor\imgui\imgui_draw.cpp vendor\imgui\imgui_tables.cpp vendor\imgui\backends\imgui_impl_win32.cpp vendor\imgui\backends\imgui_impl_dx9.cpp /link /OUT:build\input-test\native_keys.exe d3d9.lib user32.lib gdi32.lib dwmapi.lib comctl32.lib imm32.lib || exit /b 1
build\input-test\native_keys.exe || exit /b 1
