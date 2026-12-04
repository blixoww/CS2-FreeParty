@echo off
rem Builds the mod DLL, then the one-file installer that embeds it:
rem   dist\CS2FreeParty-Setup.exe   <- the only file a player needs
setlocal
cd /d "%~dp0"
set "BIN=tools\llvm-mingw\bin"
set "CXX=%BIN%\i686-w64-mingw32-clang++.exe"
set "RC=%BIN%\i686-w64-mingw32-windres.exe"
if not exist "%CXX%" (
  echo Toolchain introuvable : %CXX%
  echo Decompresse llvm-mingw ^(ucrt, x86_64^) dans tools\llvm-mingw. Voir README.md.
  exit /b 1
)
if not exist build mkdir build
if not exist dist mkdir dist
set "FLAGS=-std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0601 -static -s"

rem Sources du mod (sans dllmain.cpp, le point d'entree de la DLL), aussi liees aux tests.
set "MOD_SRC=src\core.cpp src\game.cpp src\equipment.cpp src\tables.cpp src\fieldcombat.cpp src\hook.cpp src\patch.cpp src\anifile.cpp src\fieldattack.cpp src\links.cpp src\climb.cpp src\rules.cpp src\config.cpp src\ui.cpp src\log.cpp"

echo [0/3] Tests (tests\tests.cpp, sans lancer le jeu)
"%CXX%" %FLAGS% -DWIN32_LEAN_AND_MEAN tests\tests.cpp %MOD_SRC% installer\pack.cpp installer\portraits.cpp ^
  -o build\tests.exe -luser32 -lgdi32 -lkernel32 -lmsimg32
if errorlevel 1 exit /b 1
build\tests.exe
if errorlevel 1 (
  echo ECHEC des tests : rien n'est compile.
  exit /b 1
)

echo [1/3] Mod (xinput9_1_0.dll)
"%CXX%" %FLAGS% -DWIN32_LEAN_AND_MEAN -shared -Wl,--kill-at ^
  src\dllmain.cpp %MOD_SRC% ^
  -o build\xinput9_1_0.dll -luser32 -lgdi32 -lkernel32
if errorlevel 1 exit /b 1

echo [2/3] Ressources de l'installateur
rem Icone : assets\custom.ico si elle existe (locale, non versionnee), sinon l'embleme du projet.
set "THEME="
if exist assets\custom.ico (
  set "THEME=-DTHEME_AZURE"
  echo IDI_APP ICON "assets/custom.ico"> build\icon.rc
  echo       icone personnalisee : assets\custom.ico
) else (
  echo IDI_APP ICON "assets/logo.ico"> build\icon.rc
)
rem Donnees : assets\CS2FreeParty.pak si il existe (local, non versionne ; installer /makepack).
if exist assets\CS2FreeParty.pak (
  echo IDR_MOD_PAK RCDATA "assets/CS2FreeParty.pak"> build\pak.rc
  echo       donnees du mod : assets\CS2FreeParty.pak
) else (
  type nul > build\pak.rc
)
"%RC%" -I installer -I build -i installer\installer.rc -o build\installer_res.o
if errorlevel 1 exit /b 1

echo [3/3] Installateur (CS2FreeParty-Setup.exe)
"%CXX%" %FLAGS% %THEME% -municode -mwindows installer\installer.cpp installer\portraits.cpp installer\pack.cpp build\installer_res.o ^
  -o dist\CS2FreeParty-Setup.exe -lole32 -lshell32 -lcomctl32 -ladvapi32 -luuid -lgdi32 -lmsimg32 -ldwmapi
if errorlevel 1 exit /b 1

echo OK : dist\CS2FreeParty-Setup.exe
