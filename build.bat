@echo off
setlocal

if not exist build mkdir build

echo [1/3] Compiling Windows resource manifest and icon...
windres res/app.rc -O coff -o build/app.res
if errorlevel 1 exit /b 1

echo [2/3] Building SpendWise Liquid Glass Desktop GUI (SpendWise.exe)...
gcc -std=c11 -O2 -Wall -Wextra -Iinclude ^
    src/main_gui.c src/d2d_glass.c src/spendwise_core.c src/analytics.c src/storage.c build/app.res ^
    -o SpendWise.exe -mwindows -ld2d1 -ldwrite -ldwmapi -lole32 -luuid
if errorlevel 1 exit /b 1

echo [3/3] Building SpendWise Console Edition (SpendWise_CLI.exe)...
gcc -std=c11 -O2 -Wall -Wextra -Iinclude ^
    src/main_cli.c src/spendwise_core.c src/analytics.c src/storage.c ^
    -o SpendWise_CLI.exe
if errorlevel 1 exit /b 1

echo Build succeeded!
echo - Desktop App : SpendWise.exe
echo - Console App : SpendWise_CLI.exe
