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
set "BLOOM_RUNTIME=build-runtime-phase1.3-uzbloom"
if not exist "%BLOOM_RUNTIME%\uzbloom.exe" (
  echo Falta el runtime %BLOOM_RUNTIME%.
  pause
  exit /b 1
)
set "BLOOM_LAYOUT=-proclevel -procrooms 10 -procvertical 1 -procdetail 2"
if /i "%~2"=="obsidian-native" set "BLOOM_LAYOUT=-obsidian-native -procspacing 2 -procdetail 2 -skill 3"
if /i "%~2"=="obsidian-global" set "BLOOM_LAYOUT=-obsidian-native -procglobalgrower -procspacing 2 -procdetail 2 -skill 3"
if /i "%~2"=="obsidian-v20" set "BLOOM_LAYOUT=-obsidian-v20 -skill 3"
if /i "%~2"=="combat" set "BLOOM_LAYOUT=-proccombat -skill 3"
if /i "%~2"=="combat-low" set "BLOOM_LAYOUT=-proccombat -proccombatprofile 0 -skill 2"
if /i "%~2"=="combat-high" set "BLOOM_LAYOUT=-proccombat -proccombatprofile 2 -skill 4"
set "BLOOM_EXPORT="
if /i "%~2"=="director" set "BLOOM_LAYOUT=-procdirector"
if /i "%~2"=="quest" set "BLOOM_LAYOUT=-procprogression"
if /i "%~2"=="switches" set "BLOOM_LAYOUT=-procprogression -prockeys 0"
if /i "%~2"=="keys" set "BLOOM_LAYOUT=-procprogression -prockeys 3 -procobjectives 3"
if /i "%~2"=="none" set "BLOOM_LAYOUT=-proclevel -procrooms 10 -procvertical 1"
if /i "%~2"=="light" set "BLOOM_LAYOUT=-proclevel -procrooms 10 -procvertical 1 -procdetail 1"
if /i "%~2"=="detail-intense" set "BLOOM_LAYOUT=-proclevel -procrooms 10 -procvertical 1 -procdetail 3"
if /i "%~2"=="flat" set "BLOOM_LAYOUT=-proclevel -procrooms 10"
if /i "%~2"=="intense" set "BLOOM_LAYOUT=-proclevel -procrooms 10 -procvertical 2"
if /i "%~2"=="small" set "BLOOM_LAYOUT=-proclevel -procrooms 5"
if /i "%~2"=="large" set "BLOOM_LAYOUT=-proclevel -procrooms 20"
if /i "%~2"=="shapes" set "BLOOM_LAYOUT=-procshapes"
if /i "%~2"=="root" set "BLOOM_LAYOUT=-procgrammar"
if /i "%~2"=="rectangle" set "BLOOM_LAYOUT="
if /i "%~2"=="-procexport" set "BLOOM_EXPORT=-procexport"
if /i "%~3"=="-procexport" set "BLOOM_EXPORT=-procexport"
"%BLOOM_RUNTIME%\uzbloom.exe" -iwad "wads\Doom2.wad" -noautoload -noautoexec -config "%BLOOM_RUNTIME%\config\procedural.ini" -savedir "%BLOOM_RUNTIME%\saves" -procedural -seed "%BLOOM_SEED%" %BLOOM_LAYOUT% %BLOOM_EXPORT%
endlocal
