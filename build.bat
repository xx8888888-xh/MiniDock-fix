@echo off
setlocal EnableExtensions
cd /d "%~dp0"

rem MiniDock 2.7.5 x64 source build
rem Preferred toolchain: ..\_toolchain\mingw64; PATH fallback is supported.
set "TC=%~dp0..\_toolchain\mingw64"
if exist "%TC%\bin\gcc.exe" set "PATH=%TC%\bin;%PATH%"

where gcc >nul 2>nul
if errorlevel 1 (
  echo [ERROR] MinGW-w64 x86_64 GCC not found.
  echo Install it or place it in ..\_toolchain\mingw64\bin.
  exit /b 1
)
where windres >nul 2>nul
if errorlevel 1 (
  echo [ERROR] windres not found. Install the MinGW-w64 resource compiler.
  exit /b 1
)

echo [1/2] compiling Windows resources...
windres -O coff -Ires res\app.rc -o build_res.o
if errorlevel 1 goto fail

echo [2/2] compiling and linking MiniDock 2.7.5 x64...
gcc -Oz -flto -ffunction-sections -fdata-sections -fno-ident ^
    -fno-unwind-tables -fno-asynchronous-unwind-tables ^
    -fmerge-all-constants -fno-math-errno -mno-stack-arg-probe ^
    -mwindows -s -static-libgcc ^
    -Wl,--gc-sections,--strip-all,--file-alignment=512 ^
    -Wl,--major-os-version=6,--minor-os-version=1 ^
    -Wl,--major-subsystem-version=6,--minor-subsystem-version=1 ^
    -o MiniDock.exe minidock.c modules\battery_health\battery_health.c build_res.o ^
    -lgdiplus -lole32 -loleaut32 -lshell32 -lshlwapi -luser32 -lgdi32 ^
    -lcomctl32 -lcomdlg32 -luuid -lwbemuuid -lurlmon -lversion -ldwmapi -ladvapi32 ^
    -lpsapi -luxtheme -liphlpapi -lwlanapi -lbthprops -limm32 -lwtsapi32 -lpowrprof -lmsimg32 ^
    -lwinmm -luiautomationcore
if errorlevel 1 goto fail

del /q build_res.o >nul 2>nul
echo.
echo [OK] MiniDock.exe created in this source folder.
for %%I in (MiniDock.exe) do echo [INFO] EXE size: %%~zI bytes
exit /b 0

:fail
del /q build_res.o >nul 2>nul
if exist MiniDock.exe del /q MiniDock.exe >nul 2>nul
echo [ERROR] Build failed. Review the compiler output above.
exit /b 1
