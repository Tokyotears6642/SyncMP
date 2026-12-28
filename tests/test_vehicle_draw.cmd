@echo off
setlocal
cd /d "%~dp0.."
call env.cmd || exit /b 1
if not exist build\vehicle-test mkdir build\vehicle-test
cl %FLAGS% /Fo:build\vehicle-test\\ tests\vehicle_draw.cpp /link /OUT:build\vehicle-test\vehicle_draw.exe || exit /b 1
build\vehicle-test\vehicle_draw.exe || exit /b 1
cl %FLAGS% /Fo:build\vehicle-test\\ tests\vehicle_lighting.cpp /link /OUT:build\vehicle-test\vehicle_lighting.exe || exit /b 1
build\vehicle-test\vehicle_lighting.exe || exit /b 1
