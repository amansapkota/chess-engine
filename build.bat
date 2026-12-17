@echo off
cd /d "%~dp0"
python -m PyInstaller --onefile --console --noconfirm --name chess-engine engine.py --distpath dist --workpath build --specpath build
rmdir /s /q build
echo.
echo Done: %~dp0dist\chess-engine.exe
pause
