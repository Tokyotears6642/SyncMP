@echo off
setlocal
cd /d "%~dp0.."
call env.cmd || exit /b 1
if not exist build\showroom-test mkdir build\showroom-test
cl %FLAGS% /Fo:build\showroom-test\\ tests\showroom_vehicle.cpp /link /OUT:build\showroom-test\showroom_vehicle.exe || exit /b 1
build\showroom-test\showroom_vehicle.exe || exit /b 1
