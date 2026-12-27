@echo off
setlocal
cd /d "%~dp0.."
call env.cmd || exit /b 1
if not exist build\local-test mkdir build\local-test
cl %FLAGS% /Fo:build\local-test\\ tests\updates_test.cpp src\updates.cpp /link /MANIFEST:EMBED /OUT:build\local-test\version_test.exe winhttp.lib || exit /b 1
build\local-test\version_test.exe || exit /b 1
if /i "%~1"=="--online" build\local-test\version_test.exe --online || exit /b 1
exit /b 0
