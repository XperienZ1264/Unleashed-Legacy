@echo off
rem Extract the original textures of your own game, as PNGs, to "_Originals".
setlocal
set "GAME=%~dp0..\runtime\wii-recomp.exe"
set "DISC=%~dp0..\game"
if not exist "%GAME%" goto missing
if not exist "%DISC%\files" goto missing
pushd "%~dp0..\runtime"
.\wii-recomp.exe --extract-textures "..\game" "..\Textures\_Originals" en
popd
echo.
pause
exit /b
:missing
echo No se encuentra el juego: este archivo tiene que estar en la carpeta "Textures" del juego instalado.
echo The game isn't there: this file has to be in the installed game's "Textures" folder.
pause
