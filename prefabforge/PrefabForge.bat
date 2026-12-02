@echo off
rem Prefab Forge con el validador de UZBloom.
rem Arranca el validador en una ventana minimizada (cierrala para pararlo) y abre la herramienta en el navegador.
rem Asi cada prefab se comprueba con las reglas del motor mientras lo editas, y la vista 3D tiene las texturas reales.
rem Si el validador ya estaba abierto, solo abre el navegador.
setlocal

rem Recursos para las texturas de la vista 3D, en orden de carga: primero el IWAD, luego el mod.
rem Cambia estas rutas si tienes los archivos en otro sitio.
set "IWAD=%~dp0..\wads\Doom2.wad"
set "MOD=%~dp0..\wads\bloom.pk3"

set "TOOL=%~dp0uzb_prefab.exe"
if not exist "%TOOL%" set "TOOL=%~dp0..\build-phase15-tests\Release\uzb_prefab.exe"
if not exist "%TOOL%" (
	echo No encuentro uzb_prefab.exe: copialo junto a este archivo.
	pause
	exit /b 2
)
set RES=
if exist "%IWAD%" set RES=--resource "%IWAD%"
if exist "%MOD%" set RES=%RES% --resource "%MOD%"
start "Validador UZBloom - cierra esta ventana para pararlo" /min "%TOOL%" serve --port 8765 --root "%~dp0." %RES%
ping -n 2 127.0.0.1 >nul
start "" "http://127.0.0.1:8765/"
