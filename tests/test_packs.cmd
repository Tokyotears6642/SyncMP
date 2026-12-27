@echo off
cd /d "%~dp0.."
call env.cmd || exit /b 1
if not exist build\packs-test mkdir build\packs-test
py -3.11 tests\packs_fixtures.py build\packs-test\fixtures || exit /b 1
cl %FLAGS% /c /Fo:build\packs-test\\ src\packs.cpp vendor\miniz\miniz_tinfl.c || exit /b 1
cl %FLAGS% /Fo:build\packs-test\\ tests\packs_test.cpp build\packs-test\packs.obj build\packs-test\miniz_tinfl.obj /link /OUT:build\packs-test\packs_test.exe bcrypt.lib || exit /b 1
build\packs-test\packs_test.exe build\packs-test\fixtures
