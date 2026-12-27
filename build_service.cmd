@echo off
setlocal
cd /d "%~dp0"
if not exist build mkdir build
if not exist .venv\Scripts\python.exe py -3.11 -m venv .venv || exit /b 1
.venv\Scripts\python.exe -c "import PyInstaller; assert PyInstaller.__version__=='6.22.3'" 2>nul || .venv\Scripts\python.exe -m pip install pyinstaller==6.22.3 || exit /b 1
.venv\Scripts\python.exe -m PyInstaller --clean --noconfirm --onedir --console --name SyncMP --distpath build/dist --workpath build/pyinst --specpath build --paths service service/syncmp.py || exit /b 1
