@echo off
rem Builds two engines with the Visual Studio C++ compiler:
rem   chess-engine.exe        - fastest, needs a CPU with AVX2 (2015 or newer)
rem   chess-engine-compat.exe - runs on any 64-bit Windows PC
cd /d "%~dp0"
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if not exist ..\dist mkdir ..\dist
cl /nologo /O2 /Oi /Ot /GL /std:c++20 /EHsc /arch:AVX2 /DNDEBUG engine.cpp /Fe:..\dist\chess-engine.exe /link /LTCG /STACK:16777216 || goto :fail
cl /nologo /O2 /Oi /Ot /GL /std:c++20 /EHsc /DNDEBUG engine.cpp /Fe:..\dist\chess-engine-compat.exe /link /LTCG /STACK:16777216 || goto :fail
del /q *.obj 2>nul
echo.
echo Done: %~dp0..\dist\chess-engine.exe
exit /b 0
:fail
echo BUILD FAILED
exit /b 1
