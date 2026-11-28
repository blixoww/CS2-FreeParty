@echo off
rem Installe CS2 Free Party : copie xinput9_1_0.dll (et le .ini s'il n'existe pas encore)
rem dans "<dossier du jeu>\bin\Win32". Aucun fichier du jeu n'est modifie.
rem Usage : install.bat ["chemin du jeu"]
setlocal
cd /d "%~dp0"
set "GAME=%~1"
if "%GAME%"=="" set "GAME=C:\Program Files (x86)\Steam\steamapps\common\Trails of Cold Steel II"
if not exist "%GAME%\bin\Win32\ed8_2_PC_US.exe" (
  echo Jeu introuvable dans : %GAME%
  set /p "GAME=Chemin du dossier 'Trails of Cold Steel II' : "
)
set "DEST=%GAME%\bin\Win32"
if not exist "%DEST%\ed8_2_PC_US.exe" (
  echo ed8_2_PC_US.exe introuvable dans "%DEST%". Installation annulee.
  exit /b 1
)
if exist "%DEST%\xinput9_1_0.dll" (
  findstr /m /c:"CS2FreeParty-mod-marker" "%DEST%\xinput9_1_0.dll" >nul || (
    echo Un autre xinput9_1_0.dll est deja present dans "%DEST%" : il appartient a un autre mod.
    echo Installation annulee pour ne rien ecraser.
    exit /b 1
  )
)
copy /y xinput9_1_0.dll "%DEST%\xinput9_1_0.dll" >nul || exit /b 1
if not exist "%DEST%\CS2FreeParty.ini" copy CS2FreeParty.ini "%DEST%\CS2FreeParty.ini" >nul
echo Installe dans "%DEST%".
echo En jeu : touche F8 pour ouvrir la fenetre CS2 Free Party.
