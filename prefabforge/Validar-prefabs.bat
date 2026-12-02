@echo off
rem Valida un WAD de prefabs con el validador de UZBloom (las mismas reglas que el motor).
rem Uso: arrastra el WAD exportado sobre este archivo, o: Validar-prefabs.bat prefabs.wad
setlocal
set "TOOL=%~dp0uzb_prefab.exe"
if not exist "%TOOL%" set "TOOL=%~dp0..\build-phase15-tests\Release\uzb_prefab.exe"
if not exist "%TOOL%" (
	echo No encuentro uzb_prefab.exe: copialo junto a este archivo.
	pause
	exit /b 2
)
if "%~1"=="" (
	echo Arrastra un WAD de prefabs sobre este archivo.
	pause
	exit /b 2
)
"%TOOL%" check %*
echo.
if errorlevel 1 (echo Hay prefabs con errores: no entraran en el catalogo.) else (echo Todos los prefabs son validos.)
pause
