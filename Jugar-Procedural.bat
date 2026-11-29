@echo off
setlocal
cd /d "%~dp0"
set "BLOOM_SEED=%~1"
if not defined BLOOM_SEED set "BLOOM_SEED=12345"
if not exist "wads\Doom2.wad" (
  echo Falta wads\Doom2.wad. Se necesita un IWAD valido de Doom II.
  pause
  exit /b 1
)
if not exist "build-runtime-phase1.2.3\uzdoom.exe" (
  echo Falta el runtime build-runtime-phase1.2.3.
  pause
  exit /b 1
)
set "BLOOM_LAYOUT=-proclevel -procrooms 10 -procvertical 1"
set "BLOOM_EXPORT="
if /i "%~2"=="flat" set "BLOOM_LAYOUT=-proclevel -procrooms 10"
if /i "%~2"=="intense" set "BLOOM_LAYOUT=-proclevel -procrooms 10 -procvertical 2"
if /i "%~2"=="small" set "BLOOM_LAYOUT=-proclevel -procrooms 5"
if /i "%~2"=="large" set "BLOOM_LAYOUT=-proclevel -procrooms 20"
if /i "%~2"=="shapes" set "BLOOM_LAYOUT=-procshapes"
if /i "%~2"=="root" set "BLOOM_LAYOUT=-procgrammar"
if /i "%~2"=="rectangle" set "BLOOM_LAYOUT="
if /i "%~2"=="-procexport" set "BLOOM_EXPORT=-procexport"
if /i "%~3"=="-procexport" set "BLOOM_EXPORT=-procexport"
"build-runtime-phase1.2.3\uzdoom.exe" -iwad "wads\Doom2.wad" -noautoload -noautoexec -config "build-runtime-phase1.2.3\config\procedural.ini" -savedir "build-runtime-phase1.2.3\saves" -procedural -seed "%BLOOM_SEED%" %BLOOM_LAYOUT% %BLOOM_EXPORT%
endlocal
