@echo off
rem Builds dist\xinput9_1_0.dll (32-bit) with the llvm-mingw toolchain in tools\llvm-mingw.
setlocal
cd /d "%~dp0"
set "CXX=tools\llvm-mingw\bin\i686-w64-mingw32-clang++.exe"
if not exist "%CXX%" (
  echo Toolchain introuvable : %CXX%
  echo Decompresse llvm-mingw ^(ucrt, x86_64^) dans tools\llvm-mingw. Voir README.md.
  exit /b 1
)
if not exist dist mkdir dist
"%CXX%" -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers ^
  -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -D_WIN32_WINNT=0x0601 ^
  -shared -static -s -Wl,--kill-at ^
  src\dllmain.cpp src\core.cpp src\game.cpp src\config.cpp src\ui.cpp src\log.cpp ^
  -o dist\xinput9_1_0.dll -luser32 -lgdi32 -lkernel32
if errorlevel 1 exit /b 1
copy /y CS2FreeParty.ini dist\CS2FreeParty.ini >nul
copy /y install.bat dist\install.bat >nul
copy /y uninstall.bat dist\uninstall.bat >nul
echo OK : dist\xinput9_1_0.dll
