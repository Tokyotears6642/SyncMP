@echo off
setlocal
cd /d "%~dp0.."
call env.cmd || exit /b 1
if not exist build\local-test mkdir build\local-test
cl %FLAGS% /Fo:build\local-test\\ tests\copyanim_test.cpp /link /OUT:build\local-test\copyanim_test.exe || exit /b 1
build\local-test\copyanim_test.exe || exit /b 1
cl %FLAGS% /Fo:build\local-test\\ tests\anim_preview_test.cpp /link /OUT:build\local-test\anim_preview_test.exe || exit /b 1
build\local-test\anim_preview_test.exe || exit /b 1
cl %FLAGS% /Fo:build\local-test\\ tests\local_library.cpp /link /OUT:build\local-test\local_library.exe || exit /b 1
build\local-test\local_library.exe || exit /b 1
set "SYNCMP_TEST_EXE="
py -3.11 -m unittest discover -s service -p test_syncmp.py || exit /b 1
call tests\test_packs.cmd || exit /b 1
call tests\test_updates.cmd || exit /b 1
call tests\test_input.cmd || exit /b 1
call tests\test_showroom_vehicle.cmd || exit /b 1
call tests\test_vehicle_draw.cmd || exit /b 1
