@echo off
setlocal
cd /d "%~dp0"
if not exist ref mkdir ref
if not exist ref\sdk\.git (
    git init -q ref\sdk || exit /b 1
    git -C ref\sdk remote add origin https://github.com/DK22Pac/plugin-sdk.git || exit /b 1
    git -C ref\sdk sparse-checkout init --cone || exit /b 1
    git -C ref\sdk sparse-checkout set injector shared hooking safetyhook plugin_sa/game_sa/rw || exit /b 1
    git -C ref\sdk fetch -q --depth 1 --filter=blob:none origin 15f15b60bbf74c106e1b496ff92c98764abf4605 || exit /b 1
    git -C ref\sdk checkout -q --detach FETCH_HEAD || exit /b 1
)
if not exist ref\SAMP-API\.git (
    git init -q ref\SAMP-API || exit /b 1
    git -C ref\SAMP-API remote add origin https://github.com/BlastHackNet/SAMP-API.git || exit /b 1
    git -C ref\SAMP-API fetch -q --depth 1 origin 6d4db99ab41f19d1a6a7c6cd48f5878bd1e14b62 || exit /b 1
    git -C ref\SAMP-API checkout -q --detach FETCH_HEAD || exit /b 1
)
git -C ref\sdk rev-parse HEAD
git -C ref\SAMP-API rev-parse HEAD
