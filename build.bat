@echo off
rem Builds EyeBreak.exe with GCC (MinGW-w64).
rem   build.bat            the app
rem   build.bat pictures   redraw docs\*.png and src\app.ico
setlocal
cd /d "%~dp0"

if exist C:\msys64\ucrt64\bin\gcc.exe set "PATH=C:\msys64\ucrt64\bin;%PATH%"
where gcc >nul 2>nul || (
    echo GCC was not found. See "How to build" in README.md.
    exit /b 1
)

if /i "%~1"=="pictures" goto pictures

windres src/app.rc -I src -o app.o || exit /b 1
gcc -std=gnu11 -Wall -Wextra -Os -s -static-libgcc -mwindows -DUNICODE -D_UNICODE ^
    -ffunction-sections -fdata-sections -Wl,--gc-sections ^
    -o EyeBreak.exe src\eyebreak.c src\overlay.c src\companion.c src\art.c src\reminders.c src\gfx.c app.o ^
    -lgdi32 -ldwmapi -lwtsapi32 -ladvapi32 || exit /b 1
del app.o
echo Done: EyeBreak.exe
exit /b 0

:pictures
gcc -std=gnu11 -Wall -Wextra -O1 -o tools\pictures.exe tools\pictures.c src\gfx.c -lgdi32 || exit /b 1
tools\pictures.exe
