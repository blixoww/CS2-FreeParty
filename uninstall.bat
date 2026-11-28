@echo off
rem Desinstalle CS2 Free Party. Garde le .ini (tes presets) sauf si tu passes /all.
rem Usage : uninstall.bat ["chemin du jeu"] [/all]
setlocal
set "GAME=%~1"
if "%GAME%"=="" set "GAME=C:\Program Files (x86)\Steam\steamapps\common\Trails of Cold Steel II"
if not exist "%GAME%\bin\Win32\ed8_2_PC_US.exe" set /p "GAME=Chemin du dossier 'Trails of Cold Steel II' : "
set "DEST=%GAME%\bin\Win32"
if exist "%DEST%\xinput9_1_0.dll" (
  findstr /m /c:"CS2FreeParty-mod-marker" "%DEST%\xinput9_1_0.dll" >nul && del "%DEST%\xinput9_1_0.dll"
)
del "%DEST%\CS2FreeParty.log" "%DEST%\CS2FreeParty.running" 2>nul
if /i "%~2"=="/all" del "%DEST%\CS2FreeParty.ini" 2>nul
echo Desinstalle. Le jeu est revenu a son etat d'origine.
echo Note : une sauvegarde faite avec ta formation garde cette equipe ; ouvre le menu
echo formation ou laisse l'histoire la changer.
