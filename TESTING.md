# Evidencias y procedimiento de pruebas

## Alcance y referencia

Las observaciones de esta sección se distinguen del plan futuro. La revisión documental del 2026-11-29 no volvió a compilar ni inició juegos.

| Dato | Valor comprobado |
|---|---|
| Commit de código compilado | `b93aef4576743643c474387dee085ad5a8ef10d8` |
| HEAD auditado/documentado | `e0ea0db5f07193642d761697fc257cfafa11eac0`, rama `trunk` |
| Diferencia | Solo `.gitignore`: adición de `/wads` |
| Versión del ejecutable | `5.1.0-pre.355+b93aef4` |
| Referencia | `build-phase0-x64/RelWithDebInfo/uzdoom.exe` |
| Copia runtime | `build-runtime-phase0.1/uzdoom.exe` |
| SHA-256 de ambos ejecutables | `AB66458174FAF20387F9279F5FDA312CFBFD49135E6A422C92D49E21107048C3` |

Se conservan en la referencia los cinco PK3, `soundfonts`, `fm_banks` y `uzdoom.pdb`. No recompilar cambios sobre esa carpeta: usar un nuevo directorio de build. Comprobar hashes antes/después de futuras pruebas; la identidad del ejecutable no demuestra por sí sola la integridad de todos los datos.

## Herramientas registradas en FASE 0

Visual Studio Community 2026 18.11.1; MSVC x64 19.51.36260, toolset 14.51.36231; MSBuild 18.11.1.51303; CMake 4.3.1-msvc1; Ninja 1.13.2; Python x64 3.14.7; Windows SDK 10.0.26100.0; Git 2.55.0.windows.5. Estas versiones son observaciones de la preparación, no mínimos universales ni una nueva comprobación de instalación.

## Compilación reproducible

Comandos de referencia, desde la raíz en PowerShell. Para una futura compilación modificada se propone el directorio nuevo `build-bloom-dev`; no se ha creado ni ejecutado en FASE 0.3.

```powershell
git status --short --branch
git rev-parse HEAD
$cmake = 'C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
& $cmake -S . -B build-bloom-dev -G 'Visual Studio 18 2026' -A x64 -DCMAKE_BUILD_TYPE=RelWithDebInfo -DPK3_QUIET_ZIPDIR=ON
# Comprobar $LASTEXITCODE antes de continuar.
& $cmake --build build-bloom-dev --config RelWithDebInfo --parallel 4
# Comprobar $LASTEXITCODE antes de continuar.
```

MSBuild necesitó ejecución fuera del aislamiento de la herramienta durante FASE 0. No confundir ese fallo inicial con ausencia del compilador. CMake descargó GCEM en el build y verificó el SHA-256 esperado. Una primera compilación mostró avisos por `gitinfo.h` aún ausente para los PK3; una segunda pasada incremental los regeneró y terminó con código 0. Las otras advertencias de dependencias no se corrigieron en las fuentes.

Conservar configuración, salida estándar, errores y códigos de salida. Evitar sobrescribir logs de referencia. El copiado del runtime debe incluir, además de EXE/PK3, `soundfonts` y `fm_banks` del build.

## Biblioteca local y lanzadores

`/wads` en `.gitignore` excluye la carpeta y sus descendientes. En FASE 0.3 se verificaron los 15 archivos actuales y `git ls-files wads` no devolvió entradas. Comprobar nuevamente si se añaden recursos; una regla ignore no desversiona archivos que ya estuvieran registrados.

```powershell
git check-ignore -v wads
git ls-files wads
Get-ChildItem wads -File -Recurse | ForEach-Object { git check-ignore -- $_.FullName }
```

Inventario local observado: `DOOM.WAD`, `Doom1.wad`, `Doom2.wad`, `DOOM2_steam_ver.WAD`, `Doom3.wad`, `freedoom.wad`, `HERETIC.WAD`, `HEXDD.WAD`, `HEXEN.WAD`, `NERVE.WAD`, `Plutonia.wad`, `SIGIL.wad`, `STRIFE1.WAD`, `Tnt.wad` y `bloom.pk3`.

Los nombres no certifican versión o función. `NERVE.WAD` y `SIGIL.wad` son contenido adicional; `HEXDD.WAD` requiere Hexen. `STRIFE1.WAD` presenta cabecera PWAD en el archivo local y requiere identificación por contenido. No tratar `Doom3.wad` como el juego Doom 3 por su nombre. La batería individual completa sigue pendiente, y no hay un BAT verificado para cada archivo.

Los BAT existentes del runtime son `Jugar-Doom-II.bat`, `Jugar-BlooM.bat` y `paths.local.bat`; este último apunta a `..\wads\Doom2.wad` y `..\wads\bloom.pk3` relativos al runtime. Mantener INI y partidas separados. No montar la biblioteca entera.

Desde `build-runtime-phase0.1`, comandos equivalentes para reproducción manual:

```bat
uzdoom.exe -iwad "..\wads\Doom2.wad" -noautoload -config "config\doom2.ini" -savedir "saves\doom2" +logfile doom2
uzdoom.exe -iwad "..\wads\Doom2.wad" -file "..\wads\bloom.pk3" -noautoload -config "config\bloom.ini" -savedir "saves\bloom" +logfile bloom
```

BlooM original es un mod PK3; esos comandos no lo tratan como IWAD. Eternal seguirá inicialmente el mismo modelo. El futuro ensayo procedural básico debe funcionar omitiendo BlooM y cualquier mod no requerido.

En este commit `+logfile doom2` produce `log-doom2.txt` en el directorio de trabajo: `execLogfile` construye y sanea un nombre. No darle una ruta completa esperando que sea una ruta de salida literal.

## Pruebas ya observadas

| Prueba | Evidencia/resultado | Límite |
|---|---|---|
| Compilación original x64 | Configuración y compilación código 0; PE32+; PK3 con CRC correcto en FASE 0 | No demuestra compatibilidad de todos los mods |
| `-version` | Versión correcta, código de proceso 0 | No carga una partida |
| Doom II `-norun` | Código 1337; carga de scripts y OpenAL | 1337 es la salida especial prevista; no prueba un mapa jugable |
| Doom II MAP01 | `Init complete`, Vulkan, MAP01, cierre 0 | No se inspeccionó visualmente esa prueba mediante captura automática |
| BlooM con Doom II `-norun` | Código 1337; scripts cargados; aviso `bumplight` | No equivale a una partida completa |
| BlooM con Doom II MAP01 | Carga, captura visual de la partida y cierre 0 | No es el mapa inicial de su campaña |
| BlooM BLM01 | Log `BLM01 - Entryway To Grave`, cierre 0; el usuario confirmó que pudo jugar BlooM | No se probaron todos los mapas ni cooperativo |

Logs locales: `build-runtime-phase0.1/logs/version.stdout.log`, `doom2-norun.stdout.log`, `doom2-final.stdout.log`, `bloom-norun.stdout.log`, `bloom-functional.stdout.log`, `bloom-blm01.stdout.log` y sus stderr. Las salidas de proceso se observaron en la sesión de prueba, no todas están incorporadas al texto del log. El control visual se detuvo al recibir Escape del usuario; no atribuirle inspecciones posteriores.

Se cargaron `soft_oal.dll` 1.23.1 y `sndfile.dll` 1.2.2 desde el runtime, copiadas de una instalación local. OpenAL abrió el dispositivo Realtek; Vulkan identificó la RTX 5070 Laptop GPU. No se verificó por audición la calidad del audio. La ausencia inicial de `soundfonts/uzdoom.sf2` causó fallback de FluidSynth; tras copiar los bancos desapareció ese aviso.

## FASE 1.0 — Prototipo verificado

Compilación Windows x64 `RelWithDebInfo` en `build-bloom-phase1`, MSVC 19.51 y SDK 10.0.26100.0. El primer binario falló al iniciar ZWidget. La configuración se había reintentado sobre una caché que perdió `WIN32` y `_WINDOWS` tras fallar la detección del compilador en el entorno aislado. Se ejecutó CMake con `--fresh` fuera del aislamiento y se reutilizó la dependencia local GCEM mediante `-DGCEM_INCLUDE_DIR`. La compilación corregida terminó con código 0. Registros `build-phase1-configure-fresh.log` y `build-phase1-compile-fresh.log`. El SHA-256 de la referencia sigue siendo el indicado arriba.

```powershell
cmake --fresh -S . -B build-bloom-phase1 -G 'Visual Studio 18 2026' -A x64 -DCMAKE_BUILD_TYPE=RelWithDebInfo -DPK3_QUIET_ZIPDIR=ON
cmake --build build-bloom-phase1 --config RelWithDebInfo --parallel 4
cmake -S src/procedural/tests -B build-procedural-tests -G 'Visual Studio 18 2026' -A x64
cmake --build build-procedural-tests --config Release
ctest --test-dir build-procedural-tests -C Release --output-on-failure
```

Para reproducir la compilación sin descargar GCEM, añadir `-DGCEM_INCLUDE_DIR=<ruta al include local de GCEM>` al primer comando. El runtime `build-runtime-phase1/` contiene EXE, PK3, DLL y bancos de sonido. El usuario puede abrir `Jugar-Procedural.bat` desde la raíz o ejecutar `Jugar-Procedural.bat 12346` para elegir otra semilla. Desde el centro, acercarse a la pared que tiene el interruptor, pulsar **Usar** y avanzar la intermisión con un clic.

| Verificación | Resultado |
|---|---|
| Pruebas C++ | CTest 1/1. Rechazo de semillas inválidas, índices rotos, vértices coincidentes, espacio insuficiente y salida inválida |
| Exportaciones independientes | Dos procesos C++ con semilla 12345 y el motor produjeron el mismo PWAD de 1152 bytes. SHA-256 `944FEB637AA644AF81864284B9DB5093551248FB99F725D806E36D21AB4A9553`. El BAT cargó BPR001 con la semilla predeterminada 12345. Con 12346 cargó el mismo mapa de prueba y produjo un WAD con hash distinto |
| Inicio y renderizado | UZDoom cargó BPR001 con Doom II y recursos propios. Inicio `(256,256,0)`, orientación 90°, luz 208. Captura `build-runtime-phase1/start.png` con paredes, suelo y techo texturizados |
| Movimiento y colisión | Norte `y=495.976`, sur `y=16.024`, oeste `x=16.023`, este `x=495.977`. Continuar avanzando al norte mantuvo la misma posición. Registro `proc-collisions.stdout.log` |
| Interruptor | `+use` junto a la pared abrió la intermisión. Un clic la avanzó y el registro `proc-map02.stdout.log` confirmó la carga de `MAP02 - Salones subterráneos` |
| Ultimate Doom Builder R4333 | Abrió el WAD real con `UZDoom: Doom 2 (UDMF)`, suelo texturizado, inicio central, cuatro vértices, cuatro linedefs, cuatro sidedefs, un sector y un thing. El usuario completó el selector de recursos. El editor mostró un indicador de aviso cuyo detalle no se inspeccionó |
| Doom II y BlooM original | Procedural desactivado. Doom II `MAP01` y `bloom.pk3` sobre Doom II `BLM01` registraron posición válida del jugador y cierre 0. La captura de BlooM corresponde a su introducción. Se verificó carga, con cobertura limitada a estos mapas |

Los registros de ejecución están en `build-runtime-phase1/logs/`. Los WAD se guardan en `build-procedural-generated/`; Git ignora ambas carpetas. Para inspeccionar el mapa en UDB, abrir `room-v1-12345.wad`, elegir `UZDoom: Doom 2 (UDMF)` y añadir los recursos locales `wads/Doom2.wad` y `build-runtime-phase1/uzdoom.pk3`.

## FASE 1.1 — Proveedor en memoria

Compilación incremental Windows x64, `RelWithDebInfo`. Se reutiliza `build-bloom-phase1` como carpeta de desarrollo. El runtime se prepara en `build-runtime-phase1.1` con el EXE y PK3 de esa compilación y las DLL y bancos locales. La compilación de referencia permanece en `build-phase0-x64`.

```powershell
cmake --build build-bloom-phase1 --config RelWithDebInfo --parallel 6
cmake --build build-procedural-tests --config Release
ctest --test-dir build-procedural-tests -C Release --output-on-failure
.\Jugar-Procedural.bat
.\Jugar-Procedural.bat 12345 -procexport
```

El lanzador inicia BPR001. El interruptor de la pared norte genera y abre BPR002 en la misma partida. La salida de BPR002 lleva a MAP02. Con `-procexport` se exporta cada mapa al generarlo. Los mapas exportados se pueden abrir como PWAD. Para probar la primera salida en modo tradicional se necesitan los dos PWAD.

| Prueba automatizada | Resultado |
|---|---|
| CTest | 1/1. Búsqueda repetida y sin distinción de mayúsculas, ausencia de BPR002 antes de publicarlo, identidad independiente, reproducibilidad y liberación de los bytes tras soltar la última referencia |
| Motor sin exportación | BPR001 y BPR002 cargados en un solo proceso, con posición del jugador válida en ambos. La segunda salida cargó MAP02. Código 0 y ningún WAD en el directorio de trabajo aislado |
| RNG | Comparación del estado serializado antes y después de cada publicación. Coinciden `rngseed` y los flujos de simulación con nombre en ambos mapas |
| Exportación reproducible | Dos ejecuciones con semilla procedural 12345 y semillas de simulación 7654 y 9999. Los PWAD homólogos tuvieron el mismo SHA-256 |
| Protecciones | La consola rechazó guardar, cargar y reproducir una demo en sesión procedural. No se creó archivo de guardado en la carpeta de prueba |
| Regresión tradicional | Doom II MAP01 y BlooM original BLM01 cargaron con posición válida y cierre 0. El registro no contiene activación procedural |

SHA-256 del PWAD de BPR001: `462FF710F40B03ECD0CDFA73E42E941868377B4DD01421E42B18D28B21F16C77`. BPR002: `B577F3B6CC6FFE3147445E2C62F4D6E66BABD2D6CC4A2E05F8D8A3CA513547EC`. Registros en `build-runtime-phase1.1/logs/` y secuencia de consola en `build-runtime-phase1.1/test-procedural.cfg`. Las comprobaciones visuales y jugables de esta fase quedan para el usuario.

## FASE 1.2.1 — Gramática arquitectónica

Compilación incremental MSVC Windows x64 `RelWithDebInfo` en `build-bloom-phase1`, runtime en `build-runtime-phase1.2.1`. CTest ejecutó 256 semillas arquitectónicas y obtuvo 202 plantas distintas después de descontar traducción, giro y reflejo, con cobertura de las siete familias. La suite comprobó proporciones, conexiones, el camino frontal al interruptor, reproducibilidad por semilla y rechazo atómico de solapamientos, contactos de esquina, huecos e islas.

La prueba en UZDoom usó Doom II sin BlooM, semilla 12345 y `-procshapes`. Confirmó BPR001 → BPR002 → MAP02, conservación del RNG de simulación durante ambas publicaciones y un directorio de ejecución sin WAD. El BAT usa esa modalidad por defecto y admite `root`, `rectangle` y la exportación explícita. Registros locales en `build-runtime-phase1.2.1/logs/`.

Dos procesos con la misma semilla procedural y distinto `-rngseed` produjeron los mismos hashes de exportación para ambos mapas. Los PWAD de ROOT_L1 coincidieron con los de la Fase 1.2.0. El modo rectangular completó sus transiciones. Doom II MAP01 y BlooM original BLM01 cargaron con procedural desactivado y cerraron con código 0. La compilación original de referencia conserva su SHA-256.

## FASE 1.2.2 — Grafo, pasillos y mapa multisector

Compilación incremental x64 `RelWithDebInfo` en `build-bloom-phase1`. Runtime local en `build-runtime-phase1.2.2`. CTest pasó 256 semillas por perfil con variación de tamaño, ancho, separación, ramas y bucles. Verificó una cadena sin ramas ni ciclos, los tres tipos de enlace, la correspondencia de portales y grafo, el rechazo de un grafo incorrecto y de anchos insuficientes, y bytes reproducibles en muestras de cada tamaño.

| Habitaciones | Semillas | Media CTest por semilla | Máximo de sectores | Máximo de linedefs |
|---|---:|---:|---:|---:|
| 5 | 256 | 3,49 ms | 10 | 1.141 |
| 10 | 256 | 7,38 ms | 22 | 2.566 |
| 20 | 256 | 17,05 ms | 51 | 5.542 |

Las medias incluyen validación y las repeticiones de serialización de la suite. Todas las generaciones del corpus aceptaron la primera colocación. Los límites de 12 realizaciones y 24 candidatos por ruta siguen activos.

Con la semilla 12345, los tres tamaños ejecutaron BPR001 → BPR002 → MAP02 en el mismo proceso. El ensayo posicionó al jugador con `warp` antes de accionar cada interruptor. Una prueba aparte cruzó físicamente una abertura de 96 unidades del sector 5 al 13 con movimiento normal. La ejecución normal dejó el directorio de trabajo sin PWAD. Los snapshots del RNG de simulación coincidieron antes y después de la generación.

| Perfil | Sectores BPR001 / BPR002 | Líneas | Enlaces | Publicación |
|---|---:|---:|---:|---:|
| 5 habitaciones | 8 / 8 | 575 / 650 | 4 / 4 | 3,21 / 3,37 ms |
| 10 habitaciones | 19 / 20 | 1.608 / 1.486 | 10 / 11 | 8,13 / 7,81 ms |
| 20 habitaciones | 40 / 41 | 3.474 / 3.138 | 21 / 22 | 17,82 / 14,95 ms |

Dos exportaciones del perfil mediano con semillas de simulación distintas dieron el mismo SHA-256 para cada mapa. BPR001: `8A028F2AB8B21AC2AB13F541FEFA61E34056F72279642A1CFEF49BA2AAA0100A`. BPR002: `6D26CE82C526F0A6A27B35CEDE7DEABE88FFAC67DC8C24E38AF5A27C3A2367EB`. Se cargó el PWAD como archivo en UZDoom. Ultimate Doom Builder R4333 abrió BPR001 con el perfil UZDoom Doom II UDMF y mostró 19 sectores y 1.608 linedefs.

Arrancaron y cerraron con código 0 los tres prototipos (rectángulo, ROOT_L1 y formas), Doom II MAP01 y BlooM BLM01. La referencia conserva el hash de FASE 0. Registros en `build-runtime-phase1.2.2/logs/final-suite.log` y `portal-final.stdout.log`. Los BAT y opciones se describen en [PROCEDURAL_SPEC.md](PROCEDURAL_SPEC.md).

## FASE 1.2.3 — Navegación vertical

Compilación incremental Windows x64 `RelWithDebInfo` en `build-bloom-phase1`. CTest aprobó 256 semillas por combinación de tamaño (5, 10 y 20) y perfil (plano, moderado e intenso), 2.304 generaciones. El corpus vertical varió los anchos, cotas, altura de paso y dimensiones de las transiciones. Incluyó comprobaciones de subida y retorno por el grafo, límites de peldaño, activación y vecinos de cada plataforma, rechazo de un portal bloqueado y bytes reproducibles.

| Habitaciones | Moderado, ms/semilla | Intenso, ms/semilla | Sectores máximos moderado / intenso |
|---|---:|---:|---:|
| 5 | 2,94 | 3,08 | 30 / 44 |
| 10 | 6,95 | 7,14 | 71 / 109 |
| 20 | 15,27 | 15,76 | 140 / 230 |

El mapa mediano plano de la fase anterior tenía 1.608 líneas porque cada arista expuesta de 48 unidades se emitía por separado. La simplificación se aplica al modo vertical y conserva las aberturas, las acciones y los cambios de sector. En BPR001 intenso con semilla 12345, UZDoom registró 54 sectores, 7 rutas de escalera y 3 ascensores. La preparación tomó 5,60 ms y redujo los vértices de 1.616 a 273 y las líneas de 1.670 a 327. BPR002 registró 59 sectores, 8 rutas de escalera y 3 ascensores, 1.696 → 313 vértices y 1.756 → 373 líneas en 5,88 ms.

- **Escaleras en UZDoom:** el jugador subió y bajó caminando, con alturas registradas 0 → 64 → 0. La prueba fijó la posición inicial con `warp` y usó movimiento normal desde allí.
- **Ascensor en UZDoom:** la prueba llamó la plataforma, subió y salió por el rellano de la cota 64 y regresó a cota 0. Las muestras fueron 0 → 64 → 64 → 0 → 0. Una prueba adicional desde el rellano alto verificó que la misma plataforma (sector 18) bajó a 0. Las pruebas no usaron salto ni agachado ni implican un recorrido completo humano.
- **Transiciones:** las seis combinaciones de tamaño y perfil vertical completaron BPR001 → BPR002 → MAP02 desde memoria, usando `warp` solo para posicionarse ante los interruptores. No se crearon WAD en la carpeta de ejecución normal. Los snapshots del RNG de simulación coincidieron en las publicaciones.
- **Exportación:** dos procesos con semillas de simulación distintas obtuvieron los mismos hashes para ambos mapas. BPR001 intenso: `1D7CC57361B48A01FFBB1D81F491383DA051D545D39C2381E6D4D86D8DD5B622`. BPR002: `76409DDA63DA6319566055D4103EB1B0FD6ED3E74841D2BAF8AD4CDE45A60826`. El archivo abrió en UZDoom como PWAD externo y Ultimate Doom Builder R4333 abrió BPR001 con 54 sectores y 327 líneas.
- **Regresión:** los hashes de BPR001 con semilla 12345 coinciden para el plano, formas, ROOT_L1 y rectángulo. Doom II MAP01 y BlooM BLM01 cargaron y cerraron con código 0. El ejecutable de referencia conserva su hash.

Registros: `build-phase1.2.3-ctest.log` y `build-runtime-phase1.2.3/logs/`. El BAT abre el perfil moderado. Véanse argumentos y comportamiento de los ascensores en [PROCEDURAL_SPEC.md](PROCEDURAL_SPEC.md).

## FASE 1.2.4 — Detalle arquitectónico y exteriores

Compilación incremental Windows x64 `RelWithDebInfo` en `build-bloom-phase1`. CTest 1/1 en `build-procedural-tests`, con 256 semillas para cada perfil de detalle, 1.024 casos en total. Cada perfil incluye 5, 10 y 20 habitaciones y las tres intensidades verticales. La suite comprueba geometría, navegación, ventanas, presupuestos, opciones deshabilitadas y reproducibilidad. Los perfiles activos ejercitaron las doce familias de detalle.

| Detalle | ms/semilla | Sectores medios | Vértices medios | Linedefs medios antes → después | Elementos totales | Ventanas entre salas |
|---|---:|---:|---:|---:|---:|---:|
| Desactivado | 7,06 | 48 | 844 | 2.015 → 894 | 0 | 0 |
| Ligero | 12,92 | 75 | 464 | 2.176 → 532 | 10.394 | 92 |
| Moderado | 12,13 | 95 | 588 | 2.292 → 666 | 16.950 | 143 |
| Intenso | 12,85 | 118 | 729 | 2.433 → 813 | 23.358 | 208 |

El perfil desactivado conserva sus recetas anteriores, incluido el mapa plano sin simplificar. Los tiempos son los del corpus en la máquina de prueba, con regeneraciones adicionales para comprobaciones de igualdad. Los recuentos de las doce familias están en `build-phase1.2.4-ctest.log`.

Desde la raíz del repositorio, con CMake y CTest de Visual Studio, el runtime de FASE 1.2.4 preparado y los IWAD/PK3 de prueba en `wads/`:

```powershell
cmake --build build-bloom-phase1 --config RelWithDebInfo --parallel 6
cmake --build build-procedural-tests --config Release --parallel 3
ctest --test-dir build-procedural-tests -C Release -V
.\src\procedural\tests\smoke_detail.ps1
```

La prueba física coloca al jugador con `warp` y después usa movimiento normal. Una ventana entre sectores a igual cota lo detuvo a 16,023 unidades de la línea. Cruzó del pasillo al patio, donde el nivel de luz pasó de 176 a 224, y subió una plataforma de 0 a 16. Con el detalle intenso, la escalera registró 0 → 64 → 0 y el ascensor 0 → 64 → 64 → 0 → 0. Son recorridos dirigidos de prueba.

Los tres tamaños de muestra completaron BPR001 → BPR002 → MAP02 en memoria. Las publicaciones verificaron el estado intacto del RNG de simulación y la carpeta de ejecución en memoria quedó sin WAD. Doom II MAP01 y BlooM BLM01 arrancaron en modo clásico y cerraron con código 0. Los hashes anteriores de rectángulo, ROOT_L1, formas, multisector plano y vertical intenso coincidieron. También coincidió el hash del ejecutable de referencia de FASE 0.

El runtime está en `build-runtime-phase1.2.4/`. Las tres muestras de la semilla 12345 están en `build-runtime-phase1.2.4/examples/build-procedural-generated/` con nombres que incluyen `detail-v1`. Los resultados de motor, tiempos y medidas por mapa están en `build-runtime-phase1.2.4/logs/suite.log`. Las opciones del BAT y los presupuestos se describen en [PROCEDURAL_SPEC.md](PROCEDURAL_SPEC.md).

| Muestra BPR001 | Sectores | Vértices | Linedefs | Elementos |
|---|---:|---:|---:|---:|
| 5 habitaciones, plano, ligero | 20 | 153 | 168 | 18 |
| 10 habitaciones, vertical moderado, detalle moderado | 84 | 502 | 571 | 56 |
| 20 habitaciones, vertical intenso, detalle intenso | 237 | 1.386 | 1.563 | 155 |

Dos procesos con `-rngseed 7654` y `-rngseed 9999` exportaron los mismos bytes con el perfil moderado. SHA-256 de BPR001: `1302ABD511EF31B052049FAC1D57F8B7BC066151B554AC9F82B16837FC642F48`. SHA-256 de BPR002: `ED049D92FACB8C95DF110615D347FA0FCDF2875B5074C1BE4ED79C03645ED754`. BPR001 también cargó en UZDoom como PWAD externo.

Ultimate Doom Builder R4345 abrió BPR001 moderado como UZDoom Doom 2 (UDMF) con 84 sectores, 502 vértices y 571 líneas. La primera exportación produjo un aviso de cielo ausente en MAPINFO. La exportación final declara `sky1 = "SKY1"` y el editor mostró cero avisos.

## FASE 1.2.4a — Consolidación tras auditoría

Base `bdcb2487f9d23a8b63d4b3757e396588616da08a`. La ejecución inicial de `bloom_proc_tests.exe --audit` registró 160 unidades en el portal con mínimo solicitado 192. También reprodujo comienzo fuera de cobertura, sobre pared o con falta de radio, solapamiento anidado, cruce de aristas y costura sin soldar. La batería original ya rechazaba referencias inválidas y degeneraciones básicas. La ejecución corregida registró un mínimo de 192 y rechazó todos los casos antes de serializar.

CTest ejecuta 4.352 combinaciones multisector (768 planas, 1.536 verticales y 2.048 distribuidas entre los cuatro perfiles de detalle), además de las gramáticas y los casos dirigidos. Compara bytes en semillas muestreadas, fuerza una publicación rechazada, comprueba el perfil sintético, las restricciones de planificación, la independencia de iluminación y densidad, y enfrenta dos escritores concurrentes a un mismo destino. El flujo de CI `.github/workflows/procedural_tests.yml` compila con datos sintéticos y sin IWAD. Su ejecución remota queda pendiente.

Compilación completa Windows x64 en el directorio nuevo `build-bloom-phase124a`, con CMake 4.3.1-msvc1, MSVC 19.51.36260.0, SDK 10.0.26100.0 y configuración `RelWithDebInfo`. La configuración reutiliza las cabeceras locales de GCEM mediante la caché de la compilación anterior:

```powershell
$gcem = (Select-String '^GCEM_INCLUDE_DIR:PATH=' build-bloom-phase1/CMakeCache.txt).Line.Split('=',2)[1]
cmake -S . -B build-bloom-phase124a -G 'Visual Studio 18 2026' -A x64 "-DGCEM_INCLUDE_DIR=$gcem"
cmake --build build-bloom-phase124a --config RelWithDebInfo --parallel 10
cmake -S src/procedural/tests -B build-procedural-tests -G 'Visual Studio 18 2026' -A x64
cmake --build build-procedural-tests --config Release --parallel 4
ctest --test-dir build-procedural-tests -C Release -V
.\src\procedural\tests\smoke_detail.ps1 -SkipClassic
.\src\procedural\tests\smoke_detail.ps1 -ClassicOnly
```

La integración usa `build-runtime-phase1.2.4a`, con EXE, PK3 y bancos de la compilación nueva y las DLL locales de la fase anterior. Los logs de auditoría, configuración, compilación y CTest se guardan en `build-phase124a-*.log`. Los de integración se guardan en `build-runtime-phase1.2.4a/logs/`.

CTest final aprobó 1/1 en 50,47 s. El promedio de la generación con detalle ligero, moderado e intenso fue de 11,55, 12,48 y 13,59 ms por semilla para ese corpus. El ejecutable final es PE x64 (máquina `8664`) y su SHA-256 es `EA53EEAE5154951DB982E5227AA1A7C0D729C9DC2467900BCE21EB3C7BA8521F`. El ejecutable de referencia conserva `AB66458174FAF20387F9279F5FDA312CFBFD49135E6A422C92D49E21107048C3`.

La primera pasada de compilación alcanzó fuentes cuyos contratos seguían en edición. La pasada siguiente en el mismo directorio completó todos los objetivos. Una prueba de exportación reveló que el directorio temporal prolongaba una ruta por encima de 260 caracteres en Windows. El ejecutable final usa rutas extendidas para la publicación y CTest incluye una prueba con ese caso.

La receta v2 cambia deliberadamente los hashes del detalle de 1.2.4. Con la raíz 12345, diez habitaciones, verticalidad y detalle moderados, los procesos con `-rngseed 7654` y `-rngseed 9999` obtuvieron los mismos artefactos:

| Mapa | Semilla efectiva | SHA-256 |
|---|---:|---|
| BPR001 | 6176694782970956236 | `AACD6C45B1E7291172B56A1DC7C031CB4CE189BDB7E4F1D99E238BC56828729E` |
| BPR002 | 2454886589211414944 | `52E55CE88CEE253C0BC54EFE61B5732B09555D3C42EEC946F537DBCEB482E728` |

El inventario clásico incluyó `DOOM.WAD`, `Doom1.wad`, `Doom2.wad`, `DOOM2_steam_ver.WAD`, `Doom3.wad`, `freedoom.wad`, `HERETIC.WAD`, `HEXEN.WAD`, `STRIFE1.WAD`, `Plutonia.wad` y `Tnt.wad`. El motor reconoció Strife pese a la firma PWAD de ese archivo. `HEXDD.WAD` cargó MAP33 junto a `HEXEN.WAD`. NERVE y SIGIL quedaron fuera de la matriz de IWAD por ser PWAD.

La batería de integración completó BPR001 → BPR002 → MAP02 en los tres tamaños desde memoria y en el ejemplo moderado abriendo los dos PWAD exportados como recursos externos. Las publicaciones conservaron el RNG de simulación y la carpeta de ejecución normal quedó sin WAD. Una ventana detuvo al jugador a 16,023 unidades, el patio fue transitable y la plataforma se subió de 0 a 16. La escalera registró −64 → 0 → −64 y el ascensor −64 → 0 → 0 → −64 → −64. Las muestras se encuentran en `build-runtime-phase1.2.4a/examples/build-procedural-generated/`.

La última compilación volvió a ejecutar la transición moderada en memoria y con exportación, los cinco prototipos históricos y Doom II MAP01 y BlooM BLM01. Los cinco hashes históricos coincidieron y ambos arranques clásicos cerraron con código 0. El registro es `build-runtime-phase1.2.4a/logs/final-suite.log`. La automatización conserva una sola definición de `Check-Floors`.

## FASE 1.2.4b — Level Design Director

Compilación incremental Windows x64 `RelWithDebInfo` en `build-bloom-phase124a`. El runtime nuevo y los registros están en `build-runtime-phase1.2.4b/`. Desde la raíz del repositorio con CMake y CTest de Visual Studio y el runtime preparado:

```powershell
cmake --build build-bloom-phase124a --config RelWithDebInfo --parallel 8
cmake --build build-procedural-tests --config Release --parallel 5
ctest --test-dir build-procedural-tests -C Release -V
.\src\procedural\tests\smoke_director.ps1
.\src\procedural\tests\smoke_detail.ps1 -SkipClassic -RuntimeDirectory build-runtime-phase1.2.4b
```

El corpus dirigido realiza 48 niveles distintos para 6, 10 y 20 salas. Seis incluyen una vista independiente sellada. Se repiten semillas para comparar bytes y se mutan el interruptor, el plan y las reservas para comprobar el rechazo de diseños. Las pruebas de intención recorren las celdas del mapa usando los límites UDMF emitidos. Las pruebas físicas usan `warp` para fijar el punto de partida, movimiento normal para cruzar los umbrales y **Usar** para activar los interruptores.

| Semilla base 12345 | Retorno inicial | Retorno por atajo |
|---|---:|---:|
| BPR001 | 13.152 unidades | 5.280 unidades |
| BPR002 | 13.632 unidades | 6.528 unidades |

En BPR001 ambas puertas detuvieron al jugador aproximadamente a 16 unidades del umbral. Tras activar el objetivo, se superaron físicamente ambos umbrales. El modo de prueba personal está en `Jugar-Procedural.bat 12345 director`.

CTest aprobó 1/1 en 52,91 s con el corpus anterior y el Director, incluido el perfil plano sin detalle. El ejecutable final tiene SHA-256 `F6FE173762F68D903675BAED81645742EDE0901CA3EFB33CFDA494CFB06BE170`. La comprobación de entrada deshabilita el ratón únicamente en los perfiles de prueba, después de observar que el movimiento del ratón alteraba el rumbo durante una regresión automatizada.

La integración del Director completó BPR001 → BPR002 → MAP02 en memoria y cargando los dos PWAD. El modo plano sin detalle arrancó en UZDoom. En el recorrido normal se mantuvo el RNG de simulación y la carpeta de ejecución quedó sin WAD. BPR001 y BPR002 tienen 54 sectores cada uno. La prueba en memoria midió 62,36 y 55,12 ms respectivamente en una ejecución. El ejecutable final repitió la cadena en `logs/director-final.stdout.log`.

La regresión secuencial completó los casos de 5, 10 y 20 habitaciones, conservó los cinco hashes históricos y los dos hashes detallados de FASE 1.2.4a, y confirmó el movimiento por la escalera y el ascensor. Doom II MAP01 y BlooM BLM01 arrancaron y cerraron con código 0. Tras un fallo al lanzar dos instancias de prueba en paralelo, se completó la regresión usando una sola instancia. Los registros están en `logs/director-suite.log` y `logs/regression-suite.log` del runtime.

Los WAD del Director para la semilla 12345 se guardan en `build-runtime-phase1.2.4b/director-export-a/build-procedural-generated/`. Estos hashes coinciden con la segunda ejecución que usó otra semilla de simulación:

| Mapa | SHA-256 |
|---|---|
| BPR001 | `7E22D52B6309A703B0BAB53AA177557EFEBE229BB2337079CCFF9F84223E8E5B` |
| BPR002 | `E57B2966276234ABC190393601663D8C482FCFDCA38245280A68F3AEDB77CBBD` |

## FASE 1.2.5 — Progresión y transformación

### Compilación y corpus finales

Base `7d75a8571d80961123c8faed3d82b41dfced2d8c` en `trunk`, con los cambios de la fase en el árbol de trabajo. Motor MSVC Windows x64 `RelWithDebInfo` y núcleo `Release`. CTest **1/1** (51,94 s), incluido el corpus histórico del núcleo, cuatro perfiles de llaves y casos mutados para rechazar una llave encerrada tras su propia cerradura y una salida prematura. La compilación de referencia se mantuvo en su carpeta separada.

SHA-256 de `build-runtime-phase1.2.5/uzdoom.exe`: `7E8F7272EDE282F75817B412B0831E47718DB5BB7BD76A67565639312A035FD7`. La referencia de FASE 0 conserva `AB66458174FAF20387F9279F5FDA312CFBFD49135E6A422C92D49E21107048C3`.

| Corpus | Mapas válidos | Candidatos evaluados | Candidatos rechazados tras sus reintentos | Fallos definitivos por mapa | Media por semilla y perfil |
|---|---:|---:|---:|---:|---:|
| Director, 5 perfiles de 256 semillas | 1.280/1.280 | 3.840 | 0 | 0 | 33,9–133,0 ms |
| Progresión, 4 perfiles de 256 semillas | 1.024/1.024 | 3.072 | 0 | 0 | 55,2–57,4 ms |

Cada receta evaluó tres candidatos. El realizador necesitó hasta tres intentos de colocación dentro de un candidato en Director y hasta dos en progresión. Ningún candidato necesitó reintentar una vista opcional. Las medias corresponden a los nueve procesos concurrentes del corpus. Detalle por perfil y máximos de geometría en `build-phase125-corpus-final/`.

El primer barrido dio 1.278/1.280 y 854/1.024. Los dos fallos del Director correspondían a la misma semilla con patios pedidos que carecían de superficie o quedaban contiguos. El realizador agranda la huella cuando hace falta y acepta la relación pedida entre patios. El corpus de progresión solicitaba cuatro secretos en 170 casos, fuera del máximo admitido de tres. Se corrigió la receta del corpus. El controlador de partida también pasó a guardar el punto de ruta de ZScript antes de acceder a su componente.

### Motor y muestras

Tres partidas de la semilla 12345 completaron BPR001 y llegaron a BPR002 desde el inicio, con movimiento y **Usar**: Director, progresión sin secretos y progresión con todos los secretos. Los contadores nativos a la salida fueron 0/0, 0/2 y 2/2. La progresión recibió el mensaje de llave azul necesaria al probar la cerradura sin inventario, recogió las tarjetas azul y roja y cruzó los sectores del atajo y de la barrera tras accionar los mecanismos. El controlador solo mueve y orienta al jugador. Las pruebas no emplearon `warp`.

El validador comprueba sobre la geometría realizada que la salida permanece inaccesible al suprimir cualquiera de los objetivos obligatorios y que todas las caídas permiten retornar con los mecanismos cerrados. CTest verifica que los casos mutados se rechazan. Los recorridos físicos comprueban que la ruta de aceptación termina con y sin secretos.

Las ejecuciones en memoria publicaron BPR001 y BPR002 sin crear WAD. El motor comparó el estado del RNG de simulación inmediatamente antes y después de cada publicación. Con `-procexport` y semillas de simulación 7654 y 9999 se crearon los mismos dos archivos por ejecución, con un SHA-256 idéntico por mapa.

Las muestras de Ultimate Doom Builder están en `build-runtime-phase1.2.5/udb-samples/`. Usa la configuración Doom II/UDMF con el IWAD local `wads/Doom2.wad`. Se comprobó la cabecera PWAD y la presencia de `TEXTMAP`, `ENDMAP` y `MAPINFO` en ambos mapas.

| Muestra | Tamaño | SHA-256 |
|---|---:|---|
| `BPR001-quest-12345.wad` | 86.799 bytes | `484E9D9EE32E2BFB31EA80A217FB7C6F4B15F0DEB05E39D6416CDB6B09251BBC` |
| `BPR002-quest-12345.wad` | 99.673 bytes | `F3CD7606E1E52D8D11546FEB9A3C66B51F1A3C65654DFC58A04EEC8D0B34ADAE` |

La regresión histórica conservó los hashes de la habitación, ROOT_L1, formas, multisector plano y vertical intenso, y ambos mapas de detalle y Director registrados arriba. Pasaron las sondas de colisión de ventana, entrada al patio, subida a plataforma, escaleras y ascensor. Doom II `MAP01` y BlooM original `BLM01` arrancaron con la generación desactivada y cerraron con código 0. Las dos puertas del Director bloquearon el movimiento antes del interruptor y se pudieron cruzar después.

El aviso histórico `Key already bound to "bumplight"` también apareció con Doom II sin mods y en las cargas de PWAD. Los casos terminaron con código 0.

UZDoom cargó ambos PWAD como archivos externos con `-file`, `+map BPR001` y `+map BPR002`, sin activar el proveedor. En cada mapa se comprobó la posición del jugador y el cierre con código 0. La apertura en la interfaz de Ultimate Doom Builder queda como comprobación de editor. [Registros de UZDoom](build-runtime-phase1.2.5/logs/final-quest-external.log)

La ejecución continua de progresión en memoria completó BPR001 → BPR002 → MAP02 desde el inicio y sin `warp`. En BPR002 se comprobó además el rechazo de la cerradura roja con inventario vacío. El jugador cruzó el atajo y la barrera en ambos mapas y salió de los dos con el contador 0/2. La llegada a MAP02 se verificó en el primer tick del jugador. [Registro de la partida](build-runtime-phase1.2.5/walk-quest-memory-12345-7654/stdout.log)

### Comandos y CI

```powershell
cmake --build build-bloom-phase124a --config RelWithDebInfo --parallel 12
cmake --build build-procedural-tests --config Release --parallel 7
ctest --test-dir build-procedural-tests -C Release --output-on-failure
.\src\procedural\tests\run_progression_corpus.ps1
.\src\procedural\tests\smoke_quest_walk.ps1 -Mode quest -Export -SimulationSeed 7654
.\src\procedural\tests\smoke_quest_walk.ps1 -Mode secrets
.\src\procedural\tests\smoke_quest_walk.ps1 -Mode director
.\src\procedural\tests\smoke_quest_walk.ps1 -Mode quest -Export -SimulationSeed 9999
.\src\procedural\tests\smoke_detail.ps1 -SkipClassic -RuntimeDirectory build-runtime-phase1.2.5
.\src\procedural\tests\smoke_director.ps1 -RuntimeDirectory build-runtime-phase1.2.5
.\build-runtime-phase1.2.5\check-pwads.ps1
.\src\procedural\tests\smoke_quest_walk.ps1 -Mode quest -Both
```

Registros en `build-phase125-final-ctest.log`, `build-phase125-final-corpus.log` y `build-runtime-phase1.2.5/logs/final-*.log`. En GitHub, el núcleo procedural pasó para el commit base. La CI general de ese commit falló en Windows Debug con `C2664` por una colisión de la lambda `free` con la macro de diagnóstico del CRT. El símbolo se renombró a `availableSlot`. La fuente local se compiló específicamente en Debug. La CI remota solo cubre el commit base. [Núcleo procedural](https://github.com/Drugod/BlooM-Engine/actions/runs/46322526234) · [Windows Debug](https://github.com/Drugod/BlooM-Engine/actions/runs/46322526219/job/141541116147)

## FASE 1.2.6 — Combat Director

Base `e61c3b37d21108cfd523d70f5146a866d6fd9af2` en `trunk`. Motor Windows x64 `RelWithDebInfo` y núcleo `Release`. CTest **1/1** en 48,91 s, incluido el caso que elimina el destino de una activación y exige el rechazo del mapa. El ejecutable local tiene SHA-256 `AFF21B74BBEE0D00D78CACEC03AA0C763D077867FC5033B1E0CB67DA8785FD91`.

| Perfil | Semillas válidas | Candidatos rechazados | Posiciones descartadas | Grupos de activación diferida | Máximo de Things | Media |
|---|---:|---:|---:|---:|---:|---:|
| Bajo | 256/256 | 0 | 470.537 | 675 | 63 | 49,1 ms |
| Normal | 256/256 | 0 | 473.258 | 675 | 63 | 49,3 ms |
| Alto | 256/256 | 0 | 581.850 | 675 | 74 | 54,7 ms |

Los perfiles alternan 8, 12 y 20 habitaciones y los tres niveles de verticalidad. Los descartes son posiciones intermedias por holgura, separación o distancia a rutas, sin fallos definitivos. En cuatro semillas por perfil se compararon los bytes al repetir la receta. Esas mismas semillas mantuvieron las celdas de arquitectura al cambiar solo `-procpopseed`. El corpus eligió las diez familias previstas.

La matriz de motor con la semilla 12345 contó **4, 8 y 12 monstruos** para los perfiles bajo, normal y alto en las dificultades nativas respectivas. En cada arranque en memoria se comprobó el RNG de simulación y el directorio de trabajo quedó sin WAD. Dos exportaciones de BPR001 con semillas de simulación 7654 y 9999 produjeron el mismo SHA-256, `3D6FC8C57DB309B6B647D71FB15B238023E0963BB81E1D203073F9676748FA33`. El PWAD externo abrió BPR001 con el mismo recuento de ocho monstruos y cerró con código 0.

La partida final de la semilla 12345 completó `BPR001 → BPR002 → MAP02` sin `warp`, `god`, `noclip` ni comandos de eliminación. Se jugaron los mapas con `-skill 2`. Se probaron las cerraduras antes de conseguir las llaves, se activaron grupos dormidos en ambos mapas y se recogieron la escopeta, munición, botiquines y armadura. BPR001 terminó con 4/4 bajas, salud 39 y secretos 0/2. BPR002 terminó con 3/4 bajas, salud 85 y secretos 0/2. [Registro de la partida](build-runtime-phase1.2.6/walk-combat-export-12345-7654/stdout.log)

El recorrido de recompensas completó BPR001 en memoria con las dos recogidas de Berserk, 2/2 secretos, 4/4 bajas y salud 100. Publicó BPR002 sin WAD. [Registro de recompensas](build-runtime-phase1.2.6/walk-combat-secrets-memory-12345-7654/stdout.log)

Los corpus históricos también pasaron 1.280/1.280 mapas del Director y 1.024/1.024 de progresión. La compilación de referencia de FASE 0 conserva el SHA-256 `AB66458174FAF20387F9279F5FDA312CFBFD49135E6A422C92D49E21107048C3`.

La regresión del motor conservó los hashes de habitación, ROOT_L1, formas, multisector plano, vertical intenso, detalle, Director y ambos PWAD del modo progresión de la FASE 1.2.5. Pasaron las sondas de ventana, patio, plataforma, escaleras y ascensor. Doom II `MAP01` y BlooM original `BLM01` arrancaron y cerraron con código 0 con procedural desactivado.

Las muestras para Ultimate Doom Builder están en `build-runtime-phase1.2.6/udb-samples/`. Se verificaron la cabecera PWAD y los lumps del mapa UDMF. BPR002 también abrió sin proveedor procedural y registró la posición del jugador. La apertura en la interfaz del editor queda por comprobar con el IWAD local de Doom II.

| Muestra | Bytes | SHA-256 |
|---|---:|---|
| `BPR001-combat-12345.wad` | 95.282 | `3D6FC8C57DB309B6B647D71FB15B238023E0963BB81E1D203073F9676748FA33` |
| `BPR002-combat-12345.wad` | 90.170 | `5480921190A7B080493333A000D5750FD30E4D42047DF875DCD05AE56AE3A9C8` |

En el mapa de 20 salas con semilla 12345, UZDoom cargó una patrulla y enumeró los dos nodos `PatrolPoint` esperados. [Registro](build-runtime-phase1.2.6/patrol-probe/12345.stdout.log)

Los casos nativos usan un controlador de pruebas que orienta al jugador y emite movimiento, disparo y uso. La progresión, las colisiones, las armas, las recogidas y la IA siguen en el motor. Los corpus no simulan una partida para cada semilla. La economía solo estima consumo y daño. Las patrullas requieren un recorrido libre y la activación diferida requiere un umbral nativo disponible.

```powershell
cmake --build build-bloom-phase124a --config RelWithDebInfo --parallel 10
cmake --build build-procedural-tests --config Release --parallel 5
ctest --test-dir build-procedural-tests -C Release --output-on-failure
0..2 | ForEach-Object { .\build-procedural-tests\Release\bloom_proc_tests.exe --combat-corpus $_ 256 }
.\src\procedural\tests\run_progression_corpus.ps1 -OutputDirectory build-phase126-historical-final
.\src\procedural\tests\smoke_combat.ps1
.\src\procedural\tests\smoke_quest_walk.ps1 -Mode combat -Both -Export -RuntimeDirectory build-runtime-phase1.2.6
.\src\procedural\tests\smoke_quest_walk.ps1 -Mode combat-secrets -RuntimeDirectory build-runtime-phase1.2.6
.\src\procedural\tests\smoke_detail.ps1 -SkipClassic -RuntimeDirectory build-runtime-phase1.2.6
.\src\procedural\tests\smoke_director.ps1 -RuntimeDirectory build-runtime-phase1.2.6
.\src\procedural\tests\smoke_quest_walk.ps1 -Mode quest -Export -RuntimeDirectory build-runtime-phase1.2.6
```

Registros en `build-phase126-combat-final/`, `build-phase126-historical-final/`, `build-phase126-ctest-final.log` y `build-runtime-phase1.2.6/logs/`.

El workflow del núcleo procedural pasó en GitHub para el commit base. La CI general de ese commit pasó Windows Release, macOS y Linux. En la última consulta, MinGW seguía en ejecución. Los cambios de esta fase se probaron localmente. [Núcleo procedural](https://github.com/Drugod/BlooM-Engine/actions/runs/46373338729) · [CI general](https://github.com/Drugod/BlooM-Engine/actions/runs/46373338791)

## FASE 1.2.7 — Primera integración arquitectónica de Obsidian

Base `efc7e926146f97328a84ba1b865e9a183b4c18d9` en `trunk`. Compilación incremental Windows x64 `RelWithDebInfo` y núcleo `Release`. CTest **1/1** en 47,09 s. El ejecutable de la prueba tiene SHA-256 `950073AF2DECEEE72B6CDB86887C5372015DA4CF06116449F0AAB1765CA4FC1E`.

El corpus final pasó **256/256** con 8, 12 y 20 habitaciones, verticalidad 0–2 y detalle moderado. Aplicó 10.325 reglas en mapas realizados. La prueba local de crecimiento recorrió 70 reglas distintas. El corpus contabilizó 6.320 áreas de gramática, 1.936 sectores de área realizados, 3.720 paredes diagonales y 201 cavidades. Hubo cero candidatos descartados y cero mapas fallidos. Cada 16 semillas se compararon bytes al repetir la receta y se comprobó que cambiar la semilla de población conserva celdas y cortes diagonales.

La primera tabla de reglas se rechazó por filas vacías bajo MSVC. Las filas quedaron como texto estático y el preprocesador las separa de forma explícita. Se restringió la importación a `SHAPES.OBSIDIAN`, respetando la última definición en duplicados de la tabla original. Una segunda conversión produjo el mismo archivo de reglas.

En UZDoom, la partida `BPR001 → BPR002 → MAP02` terminó con combate nativo, **4/4 bajas y 0/2 secretos en cada mapa**. Se verificaron cerraduras, recogidas, activación de enemigos, atajos y barreras. El motor publicaba ambos mapas en memoria, comprobaba su RNG y no escribía WAD durante la partida. [Registro de la partida](build-runtime-phase1.2.7/walk-obsidian-memory-12345-7654/stdout.log)

### Comparación con el generador original

Obsidian v20 portátil, distribución oficial con SHA-256 comprobado, generó un mapa de referencia Doom II con semilla 12345 y tema tecnológico. El generador original usó su tamaño pequeño y una sola misión. BlooM usó un mapa de ocho habitaciones, detalle moderado y dificultad nativa 3 en la sesión de comparación. Los perfiles de tamaño y población tienen unidades distintas. [Distribución oficial](https://github.com/obsidian-level-maker/Obsidian/releases/tag/Obsidian-v20-20250522)

| Mapa | Vértices | Linedefs | Diagonales | Dos caras | Sectores | Cotas de suelo | Texturas de pared | Texturas de suelo |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Obsidian v20 `MAP01` | 12.792 | 15.603 | 4.652 | 10.023 | 2.979 | 80 | 126 | 56 |
| BlooM `BPR001` | 515 | 569 | 8 | 287 | 65 | 6 | 10 | 2 |

Los planos SVG se obtuvieron leyendo los dos PWAD reales. Obsidian presenta mucha más subdivisión, diagonales internas, variedad de cotas y materiales. BlooM sigue concentrando los detalles en recintos separados por el enrutador actual. Los recuentos no verifican la calidad jugable ni establecen paridad visual. La fase sigue abierta. [Plano de Obsidian](build-runtime-phase1.2.7/comparison-final/plans/Obsidian-v20-doom2-tech-small.svg) · [Plano de BlooM](build-runtime-phase1.2.7/comparison-final/plans/BPR001-obsidian-native-12345.svg)

La exportación de BPR001 produjo el mismo SHA-256 con semillas de simulación 7654 y 9999, `A340A3382A13FE94E16C1E207017EA015AC63BD9F70B6EEC7B6BD6509B711606`. El PWAD abrió por separado. Las pruebas en memoria no produjeron WAD. Pasaron los **3.072 mapas de regresión** de Director, progresión y combate. Doom II `MAP01` y BlooM original `BLM01` arrancaron y cerraron con código 0.

La primera orden de captura interpretaba los separadores de Windows como escapes. Con rutas de barras normales y la captura en el orden correcto se obtuvieron imágenes de la sala inicial y el automapa nativos. [PWAD nativo](build-runtime-phase1.2.7/udb-samples/BPR001-obsidian-native-12345.wad) · [Sala inicial](build-runtime-phase1.2.7/comparison-final/bloom-native/01-spawn.png) · [Automapa](build-runtime-phase1.2.7/comparison-final/bloom-native/02-automap.png)

La muestra original de v20 anunció `MAP01` en UZDoom, pero no llegó a la comprobación de posición ni a una captura. El tiempo de espera se agotó al cargar el PK3, el PWAD extraído, al cambiar el renderizador y al usar la compilación de FASE 1.2.6. También se reprodujo con los monstruos desactivados. Los planos comparativos están disponibles. La inspección visual dentro del juego de la muestra original queda pendiente. [PWAD de referencia](build-phase127-reference/Obsidian-v20-doom2-tech-small.wad) · [Registro con OpenGL](build-runtime-phase1.2.7/comparison-final/obsidian-v20/stdout.log)

```powershell
cmake --build build-bloom-phase124a --config RelWithDebInfo --parallel 8
cmake --build build-procedural-tests --config Release --parallel 5
ctest --test-dir build-procedural-tests -C Release --output-on-failure
.\build-procedural-tests\Release\bloom_proc_tests.exe --obsidian-corpus 256
.\src\procedural\tests\run_progression_corpus.ps1 -OutputDirectory build-phase127-historical
.\src\procedural\tests\smoke_quest_walk.ps1 -Mode obsidian -Both -RuntimeDirectory build-runtime-phase1.2.7
.\src\procedural\tests\smoke_obsidian_native.ps1 -Reference build-phase127-reference/Obsidian-v20-doom2-tech-small.wad
```

## FASE 1.2.8 — Grower global

Base `efc7e926146f97328a84ba1b865e9a183b4c18d9` más el trabajo de 1.2.7 presente al comenzar. Compilación incremental Windows x64 `RelWithDebInfo` y núcleo `Release`. CTest **1/1** en 58,04 s. El SHA-256 del ejecutable preparado es `B00536ED4A8D0ECF3C9C08643AFA6C4CEC70082B419529FDE0E3747C1D5CA28A`.

| Corpus | Válidos | Candidatos descartados | Fallos definitivos |
|---|---:|---:|---:|
| Grower global, 8, 12 y 20 habitaciones | 256/256 | 16 | 0 |
| Obsidian Native de 1.2.7 | 256/256 | 0 | 0 |
| Director histórico | 1.280/1.280 | 0 | 0 |
| Progresión histórica | 1.024/1.024 | 0 | 0 |
| Combate histórico | 768/768 | 0 | 0 |

El modo global produjo 191 grafos distintos, 696 ciclos independientes, 963 conexiones con giros y 183 uniones directas por gramática. Confirmó 3.152 brotes y descartó 228.741 posiciones intermedias. Realizó 1.938 sectores de área, 3.679 paredes diagonales y 194 cuevas. Los 16 candidatos descartados se cuentan después de agotar intentos internos y se distinguen de las posiciones intermedias y de los mapas definitivos. La media fue 97,5 ms por mapa durante el corpus concurrente. Cada 16 semillas se repitió la generación y se comprobó que cambiar el RNG de población conserva celdas y diagonales.

La prueba nativa verificó publicación en memoria sin WAD, arranque del PWAD como archivo externo y el mismo SHA-256 al exportar la semilla 12345 con RNG de simulación 7654 y 9999. El hash fue `1906DB3E5AC438F9DF46382CCE793E078D5E67EF99B9B93BC08BB3E6635BC494`. Doom II `MAP01` y BlooM original `BLM01` arrancaron y cerraron con código 0. El PWAD de referencia del modo 1.2.7 conservó su SHA-256 `A340A3382A13FE94E16C1E207017EA015AC63BD9F70B6EEC7B6BD6509B711606`.

La partida de semilla 12345 pasó de BPR001 a BPR002 y MAP02 con entradas nativas de movimiento, disparo y uso, sin trucos. En BPR001 registró 4/4 bajas, salud 62 y 0/2 secretos. En BPR002 registró 4/4 bajas, salud 83 y 0/2 secretos. Se comprobaron llaves, rechazos de cerraduras, activaciones de enemigos, atajos y barreras. No se escribieron WAD. [Registro de la partida](build-runtime-phase1.2.8/walk-obsidian-global-memory-12345-7654/stdout.log)

### Comparación con Obsidian v20

Se usaron Doom II, las mismas semillas, tema tecnológico y objetivo de dificultad normal. Obsidian v20 usó un nivel, tamaño 36 y salida Boom. En BlooM se igualó el recuento por zonas de cada referencia, con detalle moderado y verticalidad 1. Los presets de monstruos, los materiales incluidos y los límites físicos tienen parametrizaciones distintas. La semilla 48371 se conserva en los registros como caso original de un solo recinto tras agotar brotes de emergencia y queda fuera de la comparación emparejada.

| Semilla | Recintos por pareja | Conexiones y ciclos de BlooM | Sectores v20 / BlooM | Diagonales v20 / BlooM | Cotas de suelo v20 / BlooM | Tiempo v20 / BlooM |
|---|---:|---:|---:|---:|---:|---:|
| 12345 | 14 | 16 / 3 | 1.777 / 109 | 3.005 / 14 | 89 / 12 | 17,985 s / 142,09 ms |
| 19287 | 9 | 9 / 1 | 1.408 / 66 | 2.164 / 10 | 130 / 7 | 2,547 s / 36,18 ms |
| 42 | 11 | 11 / 1 | 1.375 / 82 | 2.191 / 10 | 101 / 8 | 2,641 s / 45,15 ms |

El tiempo de v20 incluye la generación y escritura reportadas por la aplicación. BlooM registra la publicación en memoria con exportación activada. La métrica `SectorCycles` de los PWAD cuenta ciclos de adyacencia entre sectores e incluye límites no transitables. La accesibilidad, los cortes de progreso y las rutas alternativas de BlooM se comprobaron sobre el estado de juego y la geometría.

Los planos muestran que BlooM concentra el detalle en recintos y conserva pasillos rectos y codos largos. En la vista inicial de la semilla 12345, v20 enmarca la escopeta con un vano y una peana iluminada. BlooM muestra una plataforma y paños más largos del mismo material. El jugador de BlooM recibió daño en el inicio de esa captura con dificultad nativa 3. La referencia Boom sí produjo capturas en UZDoom. Quedan diferencias importantes de composición, verticalidad dentro de los recintos, y variedad y colocación de prefabs. [Métricas y archivos de las tres comparaciones](build-runtime-phase1.2.8/comparison/metrics.json)

La extensión física en unidades de mapa fue 8.824 × 9.648 frente a 7.152 × 8.304 en 12345, 8.400 × 9.136 frente a 5.328 × 7.872 en 19287 y 5.016 × 5.712 frente a 5.376 × 8.160 en 42. Los planos de la muestra inicial muestran ese cambio de proporciones y el espacio que deja cada realizador entre recintos. [Plano v20](build-runtime-phase1.2.8/comparison/12345/plans/obsidian-v20-12345.svg) · [Plano BlooM](build-runtime-phase1.2.8/comparison/12345/plans/BPR001-obsidian-global-12345.svg)

Para medir el grafo exacto se generó una segunda serie con una copia portátil de v20 que registra recintos y enlaces después de `Connect_finalize`. La segunda generación dio PWAD diferentes con las mismas opciones nominales. Los datos de grafo de esta tabla corresponden exclusivamente a los archivos de esa segunda serie. Se verificó que se alcanzan todos los recintos en cada grafo original.

| Semilla | Recintos por pareja | Enlaces / ciclos v20 | Joiners v20 | Enlaces / ciclos BlooM |
|---|---:|---:|---:|---:|
| 12345 | 11 | 10 / 0 | 6 | 12 / 2 |
| 19287 | 16 | 15 / 0 | 12 | 17 / 2 |
| 42 | 8 | 7 / 0 | 4 | 8 / 1 |

Ambas series produjeron 24 PNG entre capturas iniciales y automapas. El contraste entre los grafos de habitación y sus ciclos entre sectores muestra cuánto detalle hay dentro de cada recinto de v20. Tener retornos entre salas en BlooM no sustituye las subdivisiones ni los joiners originales. [Métricas de la serie trazada](build-runtime-phase1.2.8/comparison-traced/metrics.json) · [Captura v20](build-runtime-phase1.2.8/comparison/12345/obsidian-v20/spawn.png) · [Captura BlooM](build-runtime-phase1.2.8/comparison/12345/bloom/spawn.png)

```powershell
cmake --build build-bloom-phase124a --config RelWithDebInfo --parallel 8
cmake --build build-procedural-tests --config Release --parallel 5
ctest --test-dir build-procedural-tests -C Release --output-on-failure
.\build-procedural-tests\Release\bloom_proc_tests.exe --obsidian-global-corpus 256
.\build-procedural-tests\Release\bloom_proc_tests.exe --obsidian-corpus 256
.\src\procedural\tests\run_progression_corpus.ps1 -OutputDirectory build-phase128-history
0..2 | ForEach-Object { .\build-procedural-tests\Release\bloom_proc_tests.exe --combat-corpus $_ 256 }
.\src\procedural\tests\smoke_obsidian_global.ps1
.\src\procedural\tests\smoke_obsidian_global.ps1 -TraceReferences
.\src\procedural\tests\smoke_quest_walk.ps1 -Mode obsidian-global -Both -RuntimeDirectory build-runtime-phase1.2.8
```

## FASE 1.2.9 · Base diferencial y regresiones

Se compiló Windows x64 en `build-bloom-phase124a` con `RelWithDebInfo`. CTest Release pasó 2/2, con cuatro semillas de RNG y 1.024 secuencias mixtas por semilla comparadas con los C++ originales. El portable oficial sirvió como oráculo de 112 puntos de ajuste, cinco transformaciones, ocho reglas de pasillo, siete raíces y cuatro brotes directos. En C++ se probaron las ocho orientaciones de cada regla, la conservación de cruces al podar y el bloqueo de aperturas ocupadas. Las pruebas del CSG cubren subdivisión de brushes con entidades, unión de lados solapados, intersecciones en T, propagación por volúmenes, líquidos, propiedades de sector y pisos adicionales. [Registros de compilación y corpus](build-phase129-corpora) · [Salida del oráculo](build-phase129-reference/fit-comparison/obsidian.log) · [Salida nativa](build-phase129-reference/fit-comparison/native.log)

| Corpus | Resultado |
|---|---|
| Director | 1.280/1.280 |
| Progresión | 1.024/1.024 |
| Combate | 768/768 |
| `obsidian-native` | 256/256 |
| `obsidian-global` | 256/256, 16 candidatos rechazados y cero fallos definitivos |

En las semillas 12345, 19287 y 42 se capturaron automapas y vistas jugables de ambos motores. Se verificó el mismo SHA-256 que la muestra 1.2.8 en los tres PWAD de BlooM. La semilla 12345 cargó desde memoria, exportó y cargó el PWAD de forma independiente. Se comprobó que no cambió el RNG de simulación y que la carga desde memoria no escribió un WAD. Doom II y BlooM original arrancaron y cerraron con código 0. [Métricas y muestras](build-runtime-phase1.2.9/comparison-traced) · [Plano v20](build-runtime-phase1.2.9/comparison-traced/12345/plans/trace-12345.svg) · [Captura BlooM](build-runtime-phase1.2.9/comparison-traced/12345/bloom/spawn.png)

La partida de regresión en memoria recorrió `BPR001 → BPR002 → MAP02` con movimiento, disparo y uso de llaves. Registró 4/4 bajas en los dos mapas y salud 62 y 83 al salir. Los dos mapas publicaron el marcador de RNG de simulación intacto. [Registro de la partida](build-runtime-phase1.2.9/walk-obsidian-global-memory-12345-7654/stdout.log)

El binario de esta iteración tiene SHA-256 `E8365062E1CCB5489394D70E11394A45D5FDA77BA0EFE7B91A7A5FD9110B42E9`. El binario de referencia en `build-phase0-x64` conserva `AB66458174FAF20387F9279F5FDA312CFBFD49135E6A422C92D49E21107048C3`. [Última compilación](build-phase129-corpora/build-hall-pass.log)

Las tres muestras cuantifican divergencias que siguen abiertas. Los enlaces del grafo de habitaciones v20/BlooM fueron 10/12, 15/17 y 7/8. Los sectores fueron 3.532/88, 2.046/132 y 1.287/60. El emparejamiento usa el mismo número de habitaciones y semilla de entrada. Los perfiles conservan los parámetros propios de ambos generadores. Los tiempos del log de v20 y de BlooM miden tramos distintos. [Datos y configuraciones](build-runtime-phase1.2.9/comparison-traced/metrics.json)

```powershell
cmake --build build-bloom-phase124a --config RelWithDebInfo --target zdoom --parallel 4
cmake -S src/procedural/tests -B build-procedural-tests -DOBSIDIAN_V20_SOURCE="$PWD/build-phase129-reference/source"
cmake --build build-procedural-tests --config Release --parallel 4
ctest --test-dir build-procedural-tests -C Release --output-on-failure
.\src\procedural\tests\compare_obsidian_v20_primitives.ps1
.\src\procedural\tests\run_progression_corpus.ps1 -OutputDirectory build-phase129-history
0..2 | ForEach-Object { .\build-procedural-tests\Release\bloom_proc_tests.exe --combat-corpus $_ 256 }
.\build-procedural-tests\Release\bloom_proc_tests.exe --obsidian-corpus 256
.\build-procedural-tests\Release\bloom_proc_tests.exe --obsidian-global-corpus 256
.\src\procedural\tests\smoke_obsidian_global.ps1 -RuntimeDirectory build-runtime-phase1.2.9 -TraceReferences
.\src\procedural\tests\smoke_quest_walk.ps1 -Mode obsidian-global -Both -RuntimeDirectory build-runtime-phase1.2.9
```

La fase sigue abierta. El corpus de 4.096 mapas equivalentes requiere que las pasadas del Grower, los prefabs y el CSG produzcan sus propios mapas v20 dentro de BlooM. [Estado por componente](OBSIDIAN_COVERAGE.md)

### Catálogo, crecimiento de áreas y trazas de v20

Se extrajeron 728 reglas de `OBSIDIAN` y 114 de `BOXES_OF_DEATH` desde la versión oficial, con plantillas y metadatos expandidos. Las dos extracciones comparadas produjeron SHA-256 `243649F10BECFC70905887D855709EE6CFF0648AF4A8F73AAF55DF2EF4A95620`. El preprocesado C++ reprodujo los puntos focales, recuentos de crecimiento y rectángulos de las 842 reglas. Las pruebas de instalación cubren suelo recto, triángulos, colisiones con otra habitación y creación de una nueva área con conexión y cota preliminar heredada. La ponderación se comprobó con 64 semillas para omisiones, estilos y sesgos. La compilación Windows x64 y las pruebas pasaron. [Compilación actual](build-phase129-corpora/build-area-growth.log)

Dos ejecuciones de Obsidian v20 con el perfil Doom II/Boom y semilla 12345 produjeron la misma traza, SHA-256 `48DC4C63DFA77E7B43369EDEC256D3835CD0A7A9474985DF847C66A14BC3C0DB`. Hubo 473 selecciones, con 152 aplicaciones, 319 rechazos y dos selecciones de `STOP`. La comprobación empareja cada selección con su resultado y registra anclajes y transformaciones de las aplicaciones. [Traza](build-phase129-reference/grammar/grower-12345.log) · [Repetición](build-phase129-reference/grammar/grower-12345-repeat.log)

Los PWAD de esas dos ejecuciones produjeron hashes distintos. Una comparación de líneas que resuelve los índices a coordenadas y contenido de sidedefs, y conserva flags, especiales y tags, dio 7.185 frente a 7.183 registros y 72 entradas en la diferencia simétrica. Esa prueba conserva la orientación y los offsets. La primera variación observada entre esas ejecuciones está después de la traza del Grower. Queda por medir en qué punto aparece entre la realización, el CSG y la escritura del mapa.

```powershell
.\src\procedural\tests\compare_obsidian_v20_primitives.ps1 -GrammarOutput src/procedural/obsidian/catalog_v20.inc -OutputDirectory build-phase129-reference/grammar
.\src\procedural\tests\compare_obsidian_v20_primitives.ps1 -GrowerTraceOutput build-phase129-reference/grammar/grower-12345.log -OutputDirectory build-phase129-reference/grammar
ctest --test-dir build-procedural-tests -C Release -R obsidian_v20 -V
```

### Chunks y selección de escaleras

Las pruebas de `ApplyRoomRule` instalaron `START_CLOSET_4x2`, `SPROUT_JOINER_3x2`, el joiner con apertura explícita `SPROUT_JOINER_1` de `BOXES_OF_DEATH` y `GROW_STAIRPAIR_4B`. Verificaron propiedad de seeds, enlaces, apertura reflejada, cota y giro de escaleras, reutilización del primer prefab y número de tiradas. El fixture de escaleras comprueba ambas direcciones verticales.

Dos extracciones de las 87 definiciones Doom II/Boom produjeron SHA-256 `1241154574D07963214D871F50F4AC0EEF1B204BD9A739DCD99653988ED7C0FA`. El selector C++ coincidió con `Fab_find_matches` de v20 en 14 consultas con 287 candidatos acumulados. Se comprobaron pesos, elección al usar el orden de la referencia, preferencia de escalera consistente y restauración de rangos al iniciar otra habitación. El test toma los pesos efectivos del oráculo. [Datos del oráculo](build-phase129-reference/grammar/stair-matches.log) · [Compilación Windows x64](build-phase129-corpora/build-stair-selection.log)

```powershell
.\src\procedural\tests\compare_obsidian_v20_primitives.ps1 -StairPrefabOutput build-phase129-reference/grammar/stairs-repeat.inc -StairMatchOutput build-phase129-reference/grammar/stair-matches.log -OutputDirectory build-phase129-reference/grammar
.\build-procedural-tests\Release\obsidian_v20_tests.exe --stair-oracle build-phase129-reference/grammar/stair-matches.log
ctest --test-dir build-procedural-tests -C Release --output-on-failure
```

### Estado de datos v20 en C++

`export_obsidian_v20_data.ps1` inyecta una sonda en una copia del portable oficial (SHA-256 `1465F924…`) al final de `ob_build_setup`, con la configuración `build-phase128-reference/12345/settings.cfg`. Vuelca 11.560 tablas (2.139.554 bytes) y los cuatro módulos activos. Dos ejecuciones dieron el mismo SHA-256 `4B9934CE3FBE8107868786E775B6931FC327ED8AF3389289BD29DFBF665EE900`. El volcado se convierte en `src/procedural/obsidian/data_doom2_boom_v20.inc`. `v20_data.cpp` lo carga sin Lua.

La primera comprobación de ida y vuelta falló en el byte 1.578.141, porque rapidjson redondeaba un `double` sin `kParseFullPrecisionFlag`. Con ese indicador, el almacén nativo se vuelve a serializar byte a byte igual que el volcado. La carga completa más la nueva serialización tardó 218 ms en Release. Compilación MSVC Release de `obsidian_v20_tests` con código 0 y batería completa superada.

La sonda ampliada (`-Stage setup|build`) también vuelca, a la entrada de `Level_build_it`, `LEVEL`, `SEEDS`, todas las tablas globales en mayúsculas, los escalares globales y tres muestras de `gui.random_int()`. Son 154.868 tablas y 12,9 MB. `obsidian_v20_tests --build-fixture` carga la captura y busca el paso de xoshiro256+ que reproduce las muestras desde la semilla 12345. Dos ejecuciones dieron 1.651.833 y 992.955 pasos. La comparación sin orden (`canon.py`, del espacio temporal de la sesión) mostró 157 diferencias, todas en `GAME.FACTORY`, la descripción del episodio, `monster_level` y `weapon_quota`. Las dos exportaciones `setup` con la sonda ampliada difirieron solo en `GAME.FACTORY`. Detalle en [OBSIDIAN_COVERAGE.md](OBSIDIAN_COVERAGE.md).

```powershell
.\src\procedural\tests\export_obsidian_v20_data.ps1 -Stage build
.\build-procedural-tests\Release\obsidian_v20_tests.exe --build-fixture build-phase129-reference/data-export/v20-build.jsonl
.\src\procedural\tests\export_obsidian_v20_data.ps1 -IncludeOutput src/procedural/obsidian/data_doom2_boom_v20.inc
cmake --build build-procedural-tests --config Release --target obsidian_v20_tests --parallel 4
.\build-procedural-tests\Release\obsidian_v20_tests.exe --data-export build-phase129-reference/data-export/v20-data.jsonl  # volcado de la primera sonda, origen del .inc
.\build-procedural-tests\Release\obsidian_v20_tests.exe
```

### Validación por etapas: `Level_init`

`export_obsidian_v20_data.ps1 -Stage build -StopAfter 'Level_init(LEVEL)'` vuelca, en una sola ejecución de v20, el estado a la entrada de `Level_build_it` y las muestras del RNG. Después registra cada `pairs()` en `v20-pairs.log`, con la línea original y el orden de las claves, y vuelca el estado y otras tres muestras tras `Level_init`. `obsidian_v20_tests --stage Level_init` carga la entrada en un `Context` y sitúa el RNG en la posición localizada. Ejecuta el port C++ (`v20_level.cpp`) reproduciendo el registro y compara todas las tablas alcanzables con la salida, emparejando su identidad. Por último comprueba que las tres muestras siguientes del RNG coinciden.

Cinco ejecuciones independientes de v20, con 176, 192 y 208 de `sky_light` y modos de transformación `linear` y `random`, pasaron sin diferencias de estado ni de RNG. En las cinco, v20 registró `Liquid: skipped for level (by style)`, así que la rama de `rand.key_by_probs` no se ha ejercitado todavía en esta etapa. `Level_choose_skybox` lanza `NotPorted` fuera de `zdoom_skybox = disable`, el valor del perfil de referencia.

```powershell
.\src\procedural\tests\export_obsidian_v20_data.ps1 -Stage build -StopAfter 'Level_init(LEVEL)' -OutputDirectory build-phase129-reference/stage-level-init/run1
.\build-procedural-tests\Release\obsidian_v20_tests.exe --stage Level_init build-phase129-reference/stage-level-init/run1/v20-build.jsonl build-phase129-reference/stage-level-init/run1/v20-exit.jsonl build-phase129-reference/stage-level-init/run1/v20-pairs.log
```

### Validación por etapas: Grower hasta `Grower_decide_extents`

`-StopFile grower.lua -StopAfter 'Grower_decide_extents(LEVEL)'` corta dentro de `Grower_create_rooms`. El port C++ ejecuta `Level_init` y `Area_create_rooms` (elección de gramática) hasta ese corte, con `Grower_setup_caves`, `Grower_calc_rule_probs` (incluido el absurdificador) y `ob_match_game`/`ob_match_port`. La prueba pasó sin diferencias de estado ni de RNG y reprodujo 377 `pairs()`: uno en `util.lua:775` (`rand.key_by_probs` al elegir líquido), uno sobre las 728 reglas en `grower.lua:869` y 375 sobre estilos de regla en `grower.lua:802`. Es la primera verificación que ejercita el registro y la repetición de orden.

```powershell
.\src\procedural\tests\export_obsidian_v20_data.ps1 -Stage build -StopAfter 'Grower_decide_extents(LEVEL)' -StopFile grower.lua -OutputDirectory build-phase129-reference/stage-grower/run1
.\build-procedural-tests\Release\obsidian_v20_tests.exe --stage 'Area_create_rooms@Grower_decide_extents(LEVEL)' build-phase129-reference/stage-grower/run1/v20-build.jsonl build-phase129-reference/stage-grower/run1/v20-exit.jsonl build-phase129-reference/stage-grower/run1/v20-pairs.log
```

### Validación por etapas: primera habitación (`Grower_begin_trunks`)

El corte `Grower_begin_trunks(LEVEL, SEEDS)` ejercita el pase gramatical completo portado (`v20_grower_pass.cpp`, `grower.lua:1624-3757`). Incluye selección de reglas, transformaciones, emparejamiento e instalación de patrones, diagonales, simetrías, chunks, escaleras con `Fab_pick`, agrupaciones de formas y reglas auxiliares. Ejercita también las funciones de habitación, crecimiento, ramificación, poda y troncos (`v20_grower_rooms.cpp`).

La primera ejecución divergió en `util.lua:491`: el original copia la transformación `T` con `table.copy`, y el port la representa como estructura C++. `SkipPairs` consume ese registro sin cambiar el comportamiento de producción. Tras la corrección pasaron 6 de 6 ejecuciones independientes de v20, sin diferencias de estado ni de RNG, con 2.417, 5.678 y 20.616 `pairs()` repetidos según la ejecución.

```powershell
.\src\procedural\tests\export_obsidian_v20_data.ps1 -Stage build -StopAfter 'Grower_begin_trunks(LEVEL, SEEDS)' -StopFile grower.lua -OutputDirectory build-phase129-reference/stage-trunks/run1
.\build-procedural-tests\Release\obsidian_v20_tests.exe --stage 'Area_create_rooms@Grower_begin_trunks(LEVEL, SEEDS)' build-phase129-reference/stage-trunks/run1/v20-build.jsonl build-phase129-reference/stage-trunks/run1/v20-exit.jsonl build-phase129-reference/stage-trunks/run1/v20-pairs.log
```

### Validación por etapas: `Grower_grow_all_rooms` y `Grower_create_rooms` completo

`-TraceGrower` añade a la captura las decisiones del Grower (selección, fallo y aplicación de reglas, creación y eliminación de conexiones preliminares, subhabitaciones) y el port escribe la misma traza (`<exit>.native-grower-trace.log`). Las trazas y la sonda de salida se insertan en la línea de su anclaje para no desplazar los números de línea de los sitios `pairs()`. La primera versión de la sonda añadía líneas y desalineaba los sitios. Una edición dejó retornos de carro sueltos en el script, que rompieron la continuación de `Start-Process` sin error de sintaxis. El archivo se normalizó a LF.

Divergencias encontradas y corregidas:

1. `kill_surplus_rooms` evalúa `R.prelim_conn_num(R, LEVEL)` otra vez y `table.tostr(R, 2)` dentro de un `gui.printf`. Las trazas de decisiones coincidían en 508 líneas y solo difería el número de conexiones.
2. `gui.debugf(... table.tostr(LEVEL.shape_transform_possiblities, 2))` en `grower.lua:4564`: el texto se descarta, pero el argumento recorre tablas. Se portó `table.tostr` (`util.lua:418`).

Resultado: 3 de 3 ejecuciones distintas pasan hasta `Grower_grow_all_rooms`, con 240.334, 268.620 y 516.419 `pairs()` repetidos. 3 de 3 pasan hasta el final de `Grower_create_rooms` (corte en `area.lua`), con 331.220 `pairs()`. Estas tres ejecuciones cayeron en la misma posición del RNG.

```powershell
powershell -NoProfile -File src/procedural/tests/export_obsidian_v20_data.ps1 -Stage build -StopAfter 'Grower_create_rooms(LEVEL, SEEDS)' -StopFile area.lua -OutputDirectory build-phase129-reference/stage-create/run1
.\build-procedural-tests\Release\obsidian_v20_tests.exe --stage 'Area_create_rooms@Grower_create_rooms(LEVEL, SEEDS)' build-phase129-reference/stage-create/run1/v20-build.jsonl build-phase129-reference/stage-create/run1/v20-exit.jsonl build-phase129-reference/stage-create/run1/v20-pairs.log
```

### Validación por etapas: bordes, uniones, esquinas y conexiones

Todas pasaron a la primera, con capturas independientes de v20 cortadas en `area.lua`:

| Corte | Ejecuciones | `pairs()` repetidos |
|---|---|---|
| `Area_divvy_up_borders(LEVEL, SEEDS)` | 3/3 | 287.761, 323.694 y 332.053 |
| `Area_closet_edges(LEVEL, SEEDS)` | 2/2 | 288.399 y 332.707 |
| `Connect_finalize(LEVEL, SEEDS)` | 2/2 | 288.401 y 332.709 |

El corte `Area_create_rooms(LEVEL, SEEDS)` en `level.lua` cubre la primera etapa completa de `Level_build_it`, incluido `Area_locate_chunks`. Pasó 3/3, con 272.995 y 763.578 `pairs()` repetidos.

`majority_func` recorre una tabla indexada por objetos habitación. Su orden en v20 depende de direcciones de memoria y la repetición lo reproduce con el identificador `o<id>` de cada clave.

### Validación por etapas: misiones (inicio y misiones principales)

`Level_build_it@<sentencia>` ejecuta el `Level_build_it` nativo (`v20_level_build.cpp`) hasta una sentencia de cualquier etapa portada. Con `-StopFile quest.lua`, `Quest_create_initial_quest(LEVEL)` pasó 2/2 y `Quest_add_major_quests(LEVEL)` pasó 4/4, con 289.050 a 819.470 `pairs()` repetidos. Las raíces que la sonda de salida no puede resolver en el corte (`SEEDS` dentro de `quest.lua`) se omiten en la comparación.

`-TraceRandom` registra cada valor de `gui.random`/`gui.random_int` con sus dos líneas llamadoras, y el port escribe sus valores en `<exit>.native-random.log`. Como ambos usan el mismo flujo xoshiro, la primera posición distinta indica dónde cambia el número de tiradas. En `Quest_add_major_quests` coincidieron las primeras 20.349 tiradas, y la siguiente de v20 venía de `pick_goal`. La causa fue un error del port: se había incluido como activa la comprobación `rand.odds(LOCK_PROBS[unused])`, que en v20 está comentada (`quest.lua:1055-1060`).

### Validación por etapas: `Quest_make_quests` completo

Cada subetapa se verificó por separado con `-StopFile quest.lua`:

| Corte | Ejecuciones |
|---|---|
| `Quest_find_backtracks` | 3/3 |
| `Quest_big_secrets` | 3/3 |
| `Quest_room_themes` | 3/3 |
| `Quest_nice_items` | 3/3 |

Después se cortó en `level.lua` tras `Quest_make_quests(LEVEL)`, que cubre también `Monster_pacing` y `Monster_assign_bosses`: pasaron 4/4, con 277.913, 320.290 y 778.539 `pairs()` repetidos. Con esto las dos primeras etapas de `Level_build_it` (`Area_create_rooms` y `Quest_make_quests`) reproducen v20 en estado y RNG.

### Validación por etapas: `Room_build_all` (parcial)

Cortes con `-StopFile room.lua` y `Level_build_it@<sentencia>`:

| Corte | Ejecuciones |
|---|---|
| `Area_building_facades(LEVEL)` | 2/2 |
| `Layout_place_all_importants(LEVEL, SEEDS)` | 3/3 |
| `Layout_indoor_lighting` y `Autodetail_get_level_svolume` | 2/2 |
| `Layout_add_traps(LEVEL)` | 4/4 (misma posición RNG; repetir con semillas variadas) |
| `Layout_decorate_rooms(LEVEL, 1, SEEDS)` | 3/3 |
| `Room_prepare_hallways(LEVEL)`, que cubre también `Room_reckon_door_tex`, `Room_prepare_skies` y `Room_reckon_doors` | 3/3 |
| `Room_floor_ceil_heights(LEVEL, SEEDS)` | 4/4 con semilla 12345 (parques en llanura) y 5/5 con las semillas 42, 777, 13699, 19287 y 48371 (con colinas en 777 y 13699) |
| `Room_set_sky_heights(LEVEL)`, con cuevas `Cave_build_a_cave` | 2/2, 4/4 con la semilla 42 y 6/6 con las configuraciones 1001 a 1006 (cuevas en modo walkway con y sin antorchas) |
| `Layout_decorate_rooms(LEVEL, 2, SEEDS)` | 5/5 |
| `Layout_scenic_vistas(LEVEL, SEEDS)` | 6/6 (`simple_fence`, `watery_drop`, `ocean`, `no_vista`) |
| `Room_border_up(LEVEL, SEEDS)` (muros, vallas, barandillas, vigas y ventanas) | 6/6 |
| `Layout_outdoor_shadows(LEVEL, SEEDS)`, que cubre también el autodetalle, `Room_add_cage_rails` y `Layout_handle_corners` | 6/6 |
| `Render_set_all_properties(LEVEL)`, con el hook `level_layout_finished` | 3/3 y 326 llamadas al backend idénticas |
| `Render_all_chunks(LEVEL, SEEDS)`, con `Fabricate`, prefabs WAD (AJ-Polygonator) y `brushlib` | 7/7, con 2.873 a 4.369 llamadas a `gui.add_brush`/`gui.add_entity` idénticas por nivel |
| `Render_all_areas(LEVEL, SEEDS)` (aristas, uniones, esquinas, sumideros, suelos, techos, celdas de cueva, depósitos, skybox y fabs escénicos), con el backend CSG adaptado (`csg/csg_main`) | 9/9, con 10.603 a 21.090 llamadas al backend idénticas |
| `Room_build_all(LEVEL, SEEDS)` completo (corte en `level.lua`), con `Render_triggers`, `Render_determine_spots` (`csg/csg_spots`), el sol y la cámara | 4/4, con 11.961 a 25.095 llamadas al backend idénticas |
| `Monster_make_battles(LEVEL, SEEDS)` completo (corte en `level.lua`): modelo de jugador, paletas, colocación de monstruos, jaulas, trampas, decoración y simulador de combate | 4/4, con 12.144 a 24.869 llamadas al backend idénticas |
| **`Level_build_it` completo** (corte tras `Item_add_pickups(LEVEL)` en `level.lua`), con el reparto de salud y munición | **6/6** (semillas 777, 42, 13699, 1003, 1004, 19287), con 10.039 a 19.871 llamadas al backend idénticas |

Con esto, todo el Lua que v20 ejecuta dentro de `Level_build_it` está portado a C++ y reproduce v20 en estado, RNG y salida hacia el backend. Quedan fuera de esta validación la preparación previa (`ob_build_setup`, `Level_make_all`, nombres, temas y cielo, que hoy llegan por el volcado de entrada) y el backend que convierte los brushes en el mapa Doom.

Para variar los niveles se pasa `-Configuration build-phase128-reference/<semilla>/settings.cfg`. El volcado de entrada incluye los globales de tabla en mayúsculas más `Trans`, porque `Trans.TRANSFORM` forma parte del estado que usan los decorados de parque.

Las configuraciones adicionales `build-phase129-reference/cfg/1001` a `1006` usan los temas `hell`, `urban` y `tech`. El registro de `pairs()` identifica las claves de tabla sin `id`, como los blobs de cueva, por su rectángulo de celdas (`c<cx1>,<cy1>,<cx2>,<cy2>`).

Límites actuales:
- Los ríos de parque con puente se detienen con `NotPorted("Fabricate")` porque falta el renderizador de prefabs.
- Los modos de lago y cascada de `cave.lua` no se portan porque v20 nunca los selecciona.
- Las capturas no han incluido aún cuevas con escalones o líquidos ni ríos de parque.
- La captura registra en `v20-backend.log` cada argumento de `gui.add_brush`/`gui.add_entity` (árbol con claves ordenadas). La prueba compara esas líneas con las del port, que guarda `<exit>.native-backend.log`. `gui.trace_ray` está portado, pero ninguna captura ha ejercitado todavía la iluminación de cuevas con antorchas.

### Validación del backend Doom (`csg_bsp`, `csg_shade`, `csg_doom`, `g_doom`)

El backend de v20 está adaptado en `src/procedural/obsidian/csg/`. El cambio se limita al espacio de nombres, los registros y las aserciones, y la escritura se hace en memoria. Usa `gnu_sort::sort`, que emula el introsort de libstdc++ (GCC 14) con el que se compiló la referencia. Con `-ContinueAfterStop`, la captura deja que v20 termine el WAD (`export.wad`). Si existe ese archivo, la prueba `Level_build_it@Item_add_pickups(LEVEL)` ejecuta `CSG_DOOM_Write` con los brushes y entidades del propio port y lo compara con los lumps del mapa de v20. También escribe el mapa nativo en `native-map.wad`.

```powershell
.\src\procedural\tests\export_obsidian_v20_data.ps1 -Stage build -Configuration build-phase128-reference/777/settings.cfg `
  -StopAfter 'Item_add_pickups(LEVEL)' -StopFile level.lua -ContinueAfterStop -OutputDirectory build-phase129-reference/stage-map/s777
.\build-procedural-tests\Release\obsidian_v20_tests.exe --stage 'Level_build_it@Item_add_pickups(LEVEL)' `
  build-phase129-reference/stage-map/s777/v20-build.jsonl build-phase129-reference/stage-map/s777/v20-exit.jsonl build-phase129-reference/stage-map/s777/v20-pairs.log
```

v20 no produce un mapa único con la misma entrada:

- `csg_bsp.cc::HandleOverlaps` ordena los snags por la dirección de memoria de su partición (`on_node`). `region_c::SortBrushes` desempata por la dirección del brush.
- Se hicieron dos ejecuciones de v20 con `v20-backend.log` idéntico, es decir, con exactamente los mismos brushes y entidades:
  - semilla 777: 10.047 frente a 10.048 linedefs, con 18/19 líneas distintas;
  - semilla 1001: 21/20 líneas distintas, incluidas algunas de dos caras.
- En ambas los sectores y things fueron idénticos.
- Las diferencias consisten en qué textura gana en paredes coincidentes y en dónde quedan partidas líneas colineales.

El port sustituye esas direcciones por el orden de creación (`serial` de brush y de partición), que es uno de los órdenes posibles en v20. Así su salida es reproducible: tres ejecuciones dieron lo mismo; antes del cambio, cada ejecución daba un resultado distinto. Criterio de la prueba:

- `THINGS` idénticos byte a byte y `SECTORS` idénticos, o iguales como conjunto si la numeración cambia (véase la semilla 2010 más abajo);
- `LINEDEFS`/`SIDEDEFS`, comparados como conjuntos geométricos (extremos, flags, especial, tag, texturas, sector y desplazamiento vertical de cada lado), con un máximo del 1 % de líneas distintas.

Para comparar byte a byte haría falta una variante de v20 compilada con el mismo desempate. No hay GCC/MinGW instalado y no se ha autorizado instalarlo.

| Captura (`build-phase129-reference/stage-map/`) | Resultado |
|---|---|
| `s777`, `s777b` (misma semilla, dos ejecuciones) | PASS: 1.709 sectores y 330 things idénticos; 19/17 y 18/17 líneas distintas de 10.049 |
| `s42` | PASS: 1.315 sectores; 22/19 de 8.720 |
| `s13699`, `s13699b` (posición RNG distinta, mapas distintos) | PASS: 2.265 y 1.723 sectores; 5/7 y 31/28 líneas |
| `s19287`, `s19287b` | PASS: 2.359 y 1.866 sectores; 15/15 y 4/3 líneas |
| `s1003` (tema `urban`) | PASS: 2.714 sectores; 7/6 de 14.725 |
| `s1004` | PASS: 2.070 sectores; 29/30 de 12.435 |
| `s1001`, `s1001b` (tema `hell`, misma entrada al backend) | PASS: 2.124 sectores y 701 things; 20/19 y 21/19 de 12.804 |

Resultado: 11/11. En cada captura también se reprodujeron sin diferencias el estado, el RNG y las 11.191–21.640 llamadas al backend. La diferencia máxima fue del 0,33 % de las líneas. `VERTEXES` se compara solo como prefijo, porque v20 añade después los vértices de su constructor de nodos. Quedan pendientes la construcción de nodos, el formato Hexen/UDMF, los hooks `end_level`/`all_done` y los lumps que no son del mapa.

### Validación por etapas: preparación del episodio y del nivel (`Level_make_all`)

Con `-EntryAt make_all`, el volcado de entrada se toma justo antes de `status = Level_make_all()` en `obsidian.lua`, es decir, al final de `ob_build_setup`. Se inserta en la misma línea para no desplazar los sitios de `pairs()`. Las raíces del volcado incluyen ahora `namelib`, porque su caché de nombres se conserva entre niveles. La prueba `--stage 'Level_make_all@<sentencia>'` ejecuta el `Level_make_all` nativo (`v20_prepare.cpp`) hasta una sentencia de `level.lua`. Con `'function Level_build_it(LEVEL, SEEDS)'` llega hasta la entrada del primer `Level_build_it`; con una sentencia de `Level_build_it`, sigue dentro de él.

```powershell
.\src\procedural\tests\export_obsidian_v20_data.ps1 -Stage build -EntryAt make_all -Configuration build-phase128-reference/777/settings.cfg `
  -StopAfter 'Episode_plan_game()' -StopFile level.lua -TraceRandom -OutputDirectory build-phase129-reference/stage-make/s777-plan
.\build-procedural-tests\Release\obsidian_v20_tests.exe --stage 'Level_make_all@Episode_plan_game()' `
  build-phase129-reference/stage-make/s777-plan/v20-build.jsonl build-phase129-reference/stage-make/s777-plan/v20-exit.jsonl build-phase129-reference/stage-make/s777-plan/v20-pairs.log
```

| Corte (`build-phase129-reference/stage-make/s777-*`) | Resultado |
|---|---|
| `ob_invoke_hook("get_levels")` (`DOOM.get_levels`, `MUSIC_SWAP.get_levels`) | PASS, 11 `pairs()` |
| `Level_choose_themes()` | PASS, 18 |
| `ob_invoke_hook("get_levels_after_themes")` (generador de cielos) | PASS, 37 |
| `Episode_plan_game()` (nombres, tamaños, armas, monstruos y jefes) | PASS, 97.910 |
| `Title_generate()` | PASS, 99.238 |
| `function Level_build_it(LEVEL, SEEDS)` (`Level_make_level`: copia de nivel, `Seed_init`, `THEME`, estilos, `Fab_update_skip_prob`, `PREFABS`) | PASS, 207.311 |

Durante la validación se comprobó que el C++ de v20 también consume el xoshiro compartido:

- `tx_forge.cc::TX_SpectralSynth` y `tx_skies.cc` en `gui.fsky_add_clouds/stars/hills`;
- `gui.title_draw_clouds`, que hace una síntesis de 512×512.

Por eso esas rutinas están portadas en `v20_sky.cpp`. El primer intento del cielo coincidía en estado, pero no en la posición del RNG. El parámetro `seed` que reciben no se usa en v20.

### Cadena completa: de `Level_make_all` al mapa Doom

Una sola ejecución nativa recorre la preparación, `Level_build_it` y el backend Doom. Se compara con una captura de v20 que empieza en `Level_make_all`, corta tras `Item_add_pickups(LEVEL)` y deja que v20 termine el WAD:

```powershell
.\src\procedural\tests\export_obsidian_v20_data.ps1 -Stage build -EntryAt make_all -Configuration build-phase128-reference/777/settings.cfg `
  -StopAfter 'Item_add_pickups(LEVEL)' -StopFile level.lua -ContinueAfterStop -OutputDirectory build-phase129-reference/stage-chain/s777
.\build-procedural-tests\Release\obsidian_v20_tests.exe --stage 'Level_make_all@Item_add_pickups(LEVEL)' `
  build-phase129-reference/stage-chain/s777/v20-build.jsonl build-phase129-reference/stage-chain/s777/v20-exit.jsonl build-phase129-reference/stage-chain/s777/v20-pairs.log
```

| Captura (`build-phase129-reference/stage-chain/`) | `pairs()` | Llamadas al backend | Mapa (sectores/things idénticos; linedefs solo nativas/solo v20) |
|---|---|---|---|
| `s777` | 1.128.474 | 17.440 | 1.950 sectores, 288 things; 36/33 de 11.237 |
| `s42` | 807.078 | 13.375 | 1.899, 268; 21/19 de 11.034 |
| `s13699` | 1.555.033 | 21.335 | 1.527, 803; 17/20 de 10.526 |
| `s19287` | 1.498.213 | 23.696 | 4.721, 588; 34/32 de 19.081 |
| `s1003` (`urban`) | 1.167.333 | 23.615 | 2.987, 651; 48/44 de 15.477 |
| `s1004` | 1.816.653 | 22.465 | 2.563, 620; 21/21 de 14.164 |
| `s1001` (`hell`) | 1.298.744 | 21.143 | 3.062, 376; 39/36 de 15.084 |

Resultado: 7/7 PASS en estado, RNG, llamadas al backend y mapa, dentro del criterio de linedefs del backend. Desde el final de `ob_build_setup`, todo lo que v20 ejecuta para producir el primer mapa está portado a C++. El rasterizado de TITLEPIC/INTERPIC, que no consume RNG, se añadió después (véase «Gráficos generados»). Quedan fuera de esta validación:

- `ob_build_setup` (hoy el volcado de entrada aporta los datos y la posición del RNG);
- los hooks `end_level`/`all_done`;
- la construcción de nodos;
- la integración en el motor.

### Partes aleatorias de `ob_build_setup` y generación nativa sin v20

El generador xoshiro256+ empieza en la posición 0 al entrar en `ob_build_setup` (captura `-EntryAt setup`). En la semilla 777, la configuración consume 9.211 valores:

- 8.797 los consume `DOOM.factory_setup`, a través de `DOOM.get_factory_levels` y `scripts/094/planner.lua::std_decide_quests`. Son los planes Oblige v2 de `GAME.FACTORY.all_levels`, que se calculan aunque ese modo esté desactivado.
- 83 los consume el `calc_prob` de `Fab_load_all_definitions`, que fija `use_prob` de los prefabs.
- Con la semilla 777, la posición a la entrada de `Level_make_all` fue 15.774, 8.261 y 12.123 en tres ejecuciones, porque el orden de `pairs()` cambia el número de reintentos del planificador.

Ambas partes están portadas en `v20_factory.cpp`. La prueba siguiente parte del estado posterior a la configuración, rebobina el flujo a la entrada, recalcula los planes y las probabilidades reproduciendo el orden de v20 y compara el estado y la posición final del generador:

```powershell
.\src\procedural\tests\export_obsidian_v20_data.ps1 -Stage build -EntryAt setup -Configuration build-phase128-reference/777/settings.cfg `
  -StopAfter 'gui.property("spot_high_h", PARAM.spot_high_h)' -StopFile obsidian.lua -TraceRandom -OutputDirectory build-phase129-reference/stage-setup/s777-end
.\build-procedural-tests\Release\obsidian_v20_tests.exe --setup-random `
  build-phase129-reference/stage-setup/s777-end/v20-build.jsonl build-phase129-reference/stage-setup/s777-end/v20-exit.jsonl build-phase129-reference/stage-setup/s777-end/v20-pairs.log
```

Resultado: PASS, con 298 `pairs()` reproducidos. Se omitieron 9.091 registros de la parte determinista de la configuración (fusión de módulos, carga de prefabs y gramáticas), cuyo resultado llega como datos.

`obsidian_v20_tests.exe --generate <datos> <semilla> <salida.wad>` genera sin ejecutar v20. Toma como datos el estado de entrada de `Level_make_all` de cualquier captura; de ella solo usa los datos, no el orden registrado ni la posición del generador. Después siembra el flujo desde cero, ejecuta las partes aleatorias de la configuración y `Level_make_all` completo con el orden de tablas del port, incluidos `end_level`, `gui.end_level` (backend CSG) y `all_done`, y escribe un PWAD con los lumps del mapa sin nodos.

| Comprobación | Resultado |
|---|---|
| Semillas 1–20 y 777 (`build-phase129-reference/generated/native-<semilla>.wad`) | 21/21 generadas sin `NotPorted`, en 4–9 s cada una; entre 1.101 y 6.137 sectores y entre 6.527 y 24.472 linedefs por mapa |
| Reproducibilidad | Dos ejecuciones de la semilla 777 dan el mismo PWAD byte a byte (SHA-256 `56D2FBD2…`) |
| Carga en UZDoom de referencia (`build-phase0-x64`, SHA-256 `AB664581…`), Doom II, `+map MAP01` (`smoke_obsidian_v20_port.ps1`) | Semillas 777, 1, 6 y 13: código de salida 0, el mapa arranca, posición del jugador registrada y capturas de vista inicial y automapa |

Con `V20_OPTIONS="length=few;theme=<t>"` (sustituye entradas de `OB_CONFIG`) se generaron partidas de 4 mapas (MAP01–MAP04) con los temas y modos `tech` (semilla 4242), `hell`, `urban`, `jumble`, `epi` y `bit_mixed` (semilla 99), sin `NotPorted`. Así se ejercitan `end_level`, la caché de nombres y el estado de episodio entre niveles. UZDoom cargó MAP01 de `native-few-4242`, `native-hell-99` y `native-urban-99` con código 0 y capturas.

UZDoom construye los nodos al cargar. Las texturas propias de Obsidian que se añaden con `wad_merge_sections` en `all_done` y el parche de cielo generado aún no se escriben en el PWAD; por eso la ventana de la semilla 777 muestra el cielo del IWAD. Estos mapas proceden del port, que es determinista. Su igualdad con v20 está validada por repetición en las etapas anteriores. Sin repetición, el orden de tablas es el del port, que es uno de los órdenes posibles en v20.

### Integración en el motor (`-obsidian-v20`)

El motor enlaza el port (`src/CMakeLists.txt`). `MapProvider::PrepareV20` genera un nivel (`length=single`) con los datos incrustados y una copia nueva de ellos en cada generación. Publica BPR001/BPR002 como PWAD en memoria con los lumps binarios del mapa y un `MAPINFO` con el título generado, el siguiente mapa y `sky1`. Compilación en `build-bloom-phase124a`, objetivo `zdoom`, `RelWithDebInfo`. El runtime está en `build-runtime-phase1.2.9-v20`, con `obsidian/games/doom/fabs` copiado de la instalación portable de referencia; la carpeta está ignorada por git.

```powershell
.\src\procedural\tests\smoke_obsidian_v20_engine.ps1 -Seed 777,1,6,13
.\src\procedural\tests\smoke_obsidian_v20_engine.ps1 -Seed 99 -Config 'theme=hell'
```

| Ejecución | Resultado |
|---|---|
| Semilla 777 | "The Slige Colony": 5.432 sectores y 22.446 linedefs; 8,6 s de generación. Código 0, `simulation RNG unchanged`, capturas. El mapa coincide con el del port aislado |
| Semillas 1, 6, 13 | 1.575, 6.137 y 1.101 sectores (iguales al port aislado), entre 5,1 y 9,7 s; código 0 y capturas |
| Semilla 99, `theme=hell` y `theme=urban` | 2.947 y 3.057 sectores; código 0 y capturas |
| Doom II MAP01 sin modo procedural, mismo ejecutable | Código 0 y posición registrada |

La primera compilación cerraba con código 3 incluso en Doom II MAP01 (`Array expected for 'rngs'` en la reversión de predicción). La causa era una violación ODR: el código procedural incluía rapidjson sin la configuración del serializador del motor (`RAPIDJSON_48BITPOINTER_OPTIMIZATION 0` y otras tres macros). Con LTCG, el enlazador mezclaba las dos variantes. `src/procedural/obsidian/rapidjson_config.h` aplica la misma configuración. Tras el cambio, que también lee los números de los volcados con precisión completa, volvieron a pasar:

- las cadenas `s777`, `s1001` y `s19287`;
- `--setup-random`;
- el PWAD de la semilla 777, idéntico byte a byte.

Recursos de Obsidian: con `-procedural -obsidian-v20`, `BloomProc::SessionResourceFiles()` añade a la lista de `InitMultipleFiles` los seis WAD de datos que `DOOM.all_done` fusiona en v20. Son `doom_falls`, `lift_flat`, `metal_step`, `vine_dude`, `logos` e `invisible_wall`, se leen de `-obsidianres`/`games/doom/data` y se cargan después del IWAD y antes de los PWAD del usuario. Con la semilla 777 desapareció el aviso `Unknown floor texture 'LIFTFLAT'`. Sin modo procedural la lista está vacía: Doom II MAP01 terminó con código 0 y no se cargó ningún recurso de Obsidian. La semilla 643 (río con puente) también se generó y jugó en el motor.

Pendientes:

- (resuelto) Cielo generado: `MapProvider::PrepareV20` convierte el parche del episodio del nivel al formato de imagen de Doom (`Sky::DoomPatch`). `Publish` lo añade en memoria con `FileSystem::AddFromBuffer`, crea la textura con `TexMan.CreateTexture` y la registra con `TexMan.AddAlias("BLMSKY1"/"BLMSKY2")`, porque un lump de búfer no tiene nombre corto. El `MAPINFO` del mapa usa `sky1 = BLMSKY1`. El primer intento, sin alias, mostró el patrón de textura ausente. En la semilla 777 el cielo es de nubes oscuras con montañas negras y en la 1, de nubes anaranjadas con montañas; los parches volcados están en `build-phase129-reference/generated/sky*-RSKY1.png`;
- (resuelto) el rasterizado de TITLEPIC/INTERPIC y los logotipos (véase «Gráficos generados»);
- partidas de varios mapas dentro del motor más allá de BPR001/BPR002.

### Partidas de varios niveles (`length = few`)

`-StopAfterCount N` en el exportador corta en la N-ésima ejecución de `-StopAfter`. En la prueba se escribe `sentencia#N` (`Context::stopAfterCount`). Cortando en `function Level_build_it(LEVEL, SEEDS)` de un nivel posterior, la ejecución nativa genera los niveles anteriores completos, incluidos `end_level` (`DOOM.make_level_gfx`), `gui.end_level` (backend CSG) y la limpieza de `LEVEL`/`SEEDS`. Después compara el estado a la entrada del nivel N con el de v20.

| Captura (`build-phase129-reference/stage-few/`, configuraciones en `cfg-few/`) | Resultado |
|---|---|
| `4242-tech-L2` (entrada del 2.º nivel) | PASS, 803.305 `pairs()` |
| `4242-tech-L4` (entrada del 4.º nivel) | PASS, 2.400.783 |
| `99-hell-L2` | PASS, 896.166 |
| `99-hell-L3` | PASS, 1.537.932 |

### Campaña completa, nivel prediseñado y parámetros

- `Level_handle_prebuilt` (`level.lua:2563`) está portado. Elige una de las variantes de `GAME.PREBUILT_LEVELS` (en Doom II solo MAP30, con cinco WAD de Icon of Sin en `games/doom/data/boss2`) y registra `gui.wad_transfer_map`. `V20::TransferMapWad` copia los lumps de ese mapa.
- `V20_OPTIONS="length=game" --generate embedded 31337` generó los 32 mapas en 3 min 47 s, con 3 episodios y los cielos RSKY1–RSKY3. MAP01–MAP29, MAP31 y MAP32 tienen entre 1.402 y 4.127 sectores; MAP30 es prediseñado. UZDoom de referencia cargó MAP20, MAP30 y MAP31 con código 0 y capturas (`smoke_obsidian_v20_port.ps1 -Map`).
- `-obsidianparam "nombre=valor;..."` en el motor y `V20_PARAMS` en `--generate` sustituyen entradas de `PARAM`; el texto numérico se guarda como número. Con la semilla 777, `float_size=20` dio 529 sectores y `float_size=60`, 7.797. En el motor, `-obsidianparam "float_size=20"` publicó 529 sectores con código 0.
- Transición en el motor: BPR001 → BPR002 en la misma partida con `-obsidian-v20 -seed 777`. La secuencia está en `build-runtime-phase1.2.9-v20/transition-777.cfg`. Sitúa al jugador con `warp -2208 2060` ante el interruptor de salida (linedef tipo 11 de (-2224,2084) a (-2192,2084)), gira con `+right` 29 tics y acciona `+use`. `PrepareTransition` generó y publicó BPR002 (semilla 778, "Administration Repository", 1.726 sectores, 5,2 s) con el RNG de simulación intacto, registró su cielo `BLMSKY2` y el motor cargó BPR002 con la posición del jugador y una captura. El primer intento se quedó en la pantalla de estadísticas, titulada "UNNAMED" porque los parches de nombre (`DOOM.make_level_gfx`) no se rasterizan. Como en las recetas procedurales v2, los mapas v20 llevan ahora `noIntermission` en el descriptor y `nointermission` en su `MAPINFO`.
- `smoke_obsidian_v20_engine.ps1` borra la exportación previa de su carpeta. El motor se niega a sobrescribir una exportación distinta y, en modo ventana, ese error fatal deja abierto un diálogo.

### Dependencias de la compilación (comportamiento indefinido y orden de evaluación)

La primera tanda del corpus (binario `Release` antiguo, 3.097 semillas en `corpus/results-old-binary-partial.txt`) tuvo un fallo de segmentación con la semilla 2719. Para diagnosticarlo:

- `obsidian_v20_tests.exe` instala un filtro de excepciones que imprime la pila simbolizada con DbgHelp;
- el corpus se ejecuta con una compilación `RelWithDebInfo` (`build-procedural-tests-rwdi`), con PDB, desde `corpus/bin`.

Se encontraron y corrigieron dos problemas:

1. **Comportamiento indefinido heredado de v20 en `csg_doom.cc`.** `ProcessLightFX` añade a `sectors` dentro de un `for` de rango sobre `sectors`, y `RoundCorners` añade a `vertices` mientras los recorre. En v20 (libstdc++/MinGW) el final del recorrido queda fijado al empezar y la memoria antigua sigue intacta, así que solo se visitan los elementos iniciales. El port recorre por índice hasta el tamaño inicial: el mismo resultado, sin acceso inválido.
2. **Orden de evaluación.** `v20_player.cpp` (`gen_quantity_set`) tenía `Int(total * Range(c, 0.3, 0.7) + c.Random())`. Lua evalúa de izquierda a derecha, pero C++ no especifica el orden de los operandos de `+`. La compilación `Release` coincidía con v20 y `RelWithDebInfo` no (fallaban las capturas `stage-mon3/s42` y `s13699`). Las dos extracciones se secuencian ahora en variables.

Una búsqueda de sentencias con dos o más llamadas que consumen RNG no encontró más casos sin secuenciar. Una compilación con AddressSanitizer (`build-procedural-tests-asan`, `-fsanitize=address`, runtime de MSVC en el `PATH`) no detectó errores de memoria en `stage-mon3/s42`.

`src/procedural/tests/validate_obsidian_v20.sh <exe>` reúne toda la validación por repetición:

- cadenas completas y capturas de río;
- partidas de varios niveles;
- capturas de mapa y de monstruos;
- los cortes de `Level_make_all`;
- `--setup-random`.

Resultado: `TOTAL: 45 passed, 0 failed` tanto con `RelWithDebInfo` como con `Release` (`build-phase129-validate-rwdi.log` y `build-phase129-validate-release.log`).

### Tema psicodélico

`Mat_prepare_trip` (`brush.lua:520`) está portado en `Level_do_styles`. La función recorre `GAME.MATERIALS`, baraja los materiales elegibles y crea `LEVEL.psycho_map`, que ya consultaban `Mat_lookup_tex/flat`. La captura `stage-chain/s3005-psycho` (`cfg-psycho/3005`, `theme = psycho`) pasa la cadena completa con 1.080.323 `pairs()`: 1.114 sectores y 422 things idénticos, y 18/16 linedefs distintas de 6.472.

### Tamaños `Progressive`, `Episodic` y `Mix It Up`, y alcance del perfil

La rama `Episodic`/`Progressive` de `std_decide_quests` (`094/planner.lua`) está portada. Con 4 mapas (`length=few`) y la semilla 77, el tamaño crece de nivel en nivel:

- `Progressive`: 1.728 → 4.121 → 4.603 → 6.256 sectores;
- `Episodic`: 905 → 6.271;
- `Mix It Up`: tamaños variables.

La captura `stage-few/77-prog-L3` (`cfg-few/77-prog`, `float_size = Progressive`) pasa a la entrada del tercer nivel con 3.597.801 `pairs()`.

Alcance: los datos incrustados corresponden al perfil de referencia. Es decir, Doom II, Boom y los módulos activos `doom2`, `boom`, `music_swapper`, `sky_generator` y los de interfaz (`ui_arch`, `ui_mons`, `ui_pickups`…). Las opciones de esos módulos se pueden cambiar con `-obsidianconfig`/`-obsidianparam`. Quedan fuera los módulos desactivados en ese perfil, porque al activarlos cambian los datos que fusiona `ob_build_setup`:

- `misc`: calles, modos lineal y naturaleza;
- `historical_versions`: Oblige v2;
- `debugger`: fuente del título;
- los módulos solo ZDoom (gotchas, marines, skybox).

Los `NotPorted` restantes corresponden a esos módulos, a Hexen, Strife o Quake, o a código muerto de v20 (lagos de cueva).

### Corpus nativo de 4.096 semillas

`build-phase129-reference/corpus/run_one.sh <semilla>` ejecuta `--generate` y registra una línea por semilla en `results-4096.txt`. Se lanza con `seq 1 4096 | xargs -P 4`. La primera pasada usó un binario anterior. De sus 3.097 semillas fallaron 6. En cinco (643, 770, 1068, 1099 y 2498) el error fue `NotPorted("Fabricate (park river bridge)")`. El puente del río de parque (`cave.lua:3324 add_the_bridge`) ya está portado: elige el prefab, aplica `Trans.spot_transform` y llama a `Fabricate`. Las semillas 643 (1.519 sectores) y 770 (2.868) generan su mapa, y UZDoom cargó la 643 con código 0 y capturas. Se capturaron 12 semillas con `liquids = heaps` y `outdoors = heaps` (`build-phase129-reference/cfg-river/<2001..2012>`, `-EntryAt make_all`, cadena completa con WAD, en `stage-river/`). La semilla 2002 tiene un río con puente en v20 (`has_river`, `is_bridge`). La cadena pasa con estado y RNG idénticos, 22.447 llamadas al backend idénticas, y 1.602 sectores y 510 things idénticos.

La semilla 2010 mostró que la ambigüedad de v20 en líneas superpuestas también puede renumerar sectores. `csg_doom.cc` numera cada sector cuando una linedef lo referencia por primera vez, así que, con contenidos idénticos, los sectores 1190 y 1191 salieron intercambiados. Por eso se ajustó el criterio:

- los sectores deben coincidir en orden o como conjunto (se informa de los renumerados);
- cada lado de una linedef se identifica por el contenido de su sector, no por su índice.

Resultado: 12/12 PASS. Las semillas 2001–2012 tienen entre 1.602 y 4.010 sectores y entre 1.329.736 y 1.985.200 `pairs()`; la diferencia máxima de linedefs es del 0,4 % (2010: 42/50 de 12.246).

**Resultado final (verificado el 2026-12-01).** Se usó el puerto actual: `build-phase129-reference/corpus/bin/obsidian_v20_tests.exe`, copia idéntica (md5 `0314f3cd`) de `build-procedural-tests-rwdi/RelWithDebInfo`, compilado el 2026-12-01 a las 03:10. Se ejecutó `seq 1 4096 | xargs -P 3 -I{} bash build-phase129-reference/corpus/run_one2.sh {}`, con los datos v20 incrustados y la configuración por defecto de v20 (Doom II/Boom, un solo nivel `MAP01`). Los resultados están en `results-4096-v2.txt`:

| Métrica | Valor |
|---|---|
| Semillas | 4.096 OK, 0 FAIL, ninguna traza en `crash/` |
| Tiempo por mapa | mediana 6,7 s; media 6,9 s; mínimo 2,1 s; máximo 15,1 s (semilla 2986); p99 10,8 s |
| Tiempo total | 7,9 h de CPU, unas 2,6 h de reloj con 3 procesos |
| Sectores | media 1.964; mínimo 98 (semilla 2141); máximo 6.262 (semilla 2041) |
| Linedefs y things | media de 11.169 linedefs; things entre 18 y 862, media 339 |

Las 6 semillas que fallaron con el binario anterior generan su mapa con el actual. Las cinco primeras fallaban por `NotPorted("Fabricate (park river bridge)")`, y la 2719 por un segfault en `ProcessLightFX`, un comportamiento indefinido heredado de `csg_doom` que ya está corregido.

Se comprobó también el determinismo. Se generaron dos veces seis semillas (1, 643, 2041, 2141, 2986 y 4096) y el WAD salió idéntico byte a byte (`md5sum`).

Límite: el corpus solo demuestra que el puerto genera todas las semillas sin errores y de forma determinista. La equivalencia con v20 semilla a semilla se valida por repetición sobre las ejecuciones capturadas (`validate_obsidian_v20.sh`, 45/45), porque v20 no es determinista entre procesos (orden de `pairs()` y punteros). Por eso no se comparan los 4.096 WAD con salidas independientes de v20.

### Gráficos generados (logotipos, TITLEPIC, INTERPIC y cielo)

`v20_gfx.cpp` porta de `dm_extra.cc` los escritores de imágenes y planos de Doom (`CreatePatch`, `CreateFlat`), `gui.wad_logo_gfx`, `gui.wad_name_gfx`, el cargador TGA de `lib_tga.cc` y el pintor de títulos (`gui.title_*`: lienzo RGB al triple de resolución, plumas, modos de render, recorte de Cohen-Sutherland, Bresenham, nubes y conversión a paleta). `v20_title.cpp` añade al port de decisiones todo el dibujo de `title_gen.lua`: estrellas, rayos, muro con iluminación, cuevas, túnel, letras con transformaciones, contornos y crédito. Las imágenes TGA se leen de `resourceRoot` (`data/bg`, `data/masks`, `data/logo1.tga`). `Sky::DoomPatch` usa ahora `CreatePatch` y copia los píxeles de relleno de cada columna como v20.

Comprobaciones (2026-12-01, `build-procedural-tests-dev/Release`):

- `obsidian_v20_tests.exe --logo-check <export.wad>` prueba las 720 permutaciones del `rand.shuffle` de `DOOM.make_cool_gfx`. En las 7 exportaciones de `stage-chain` (`s777`, `s42`, `s1001`, `s1003`, `s1004`, `s13699`, `s19287`), una permutación reproduce byte a byte los 9 lumps (`WALL52_1`, `WALL53_1`, `WALL55_1`, `WALL52_2`, `O_PILL`, `O_BOLT`, `O_RELIEF`, `O_CARVE`, `O_BLACK`).
- La prueba de cadena (`Level_make_all@Item_add_pickups(LEVEL)`) compara también INTERPIC, TITLEPIC y los parches de cielo con el WAD que escribió v20 en la misma ejecución. Resultado: INTERPIC, TITLEPIC (66.888 bytes cada uno) y RSKY1 (35.080 bytes) idénticos byte a byte en las 20 capturas con WAD completo (8 de `stage-chain` y 12 de `stage-river`). Los fondos cubiertos son espacio (11), rayos (6), cueva (13699), túnel (2002) y muro con lámparas (2003).
- `validate_obsidian_v20.sh`: 47/47 PASS. La comparación de cielo y de imágenes solo se aplica a capturas cuyo WAD contiene `PP_START`, porque las capturas cortadas antes de terminar no tienen esa sección.
- `--generate` escribe INTERPIC y TITLEPIC antes de los mapas y las secciones `PP_START`/`PP_END` y `FF_START`/`F_END` después, en el orden de `Doom::WriteSections`. La vista `build-phase129-reference/generated/native-2003-TITLEPIC.png` se obtuvo con la paleta del IWAD local, que no se versiona.

v20 llama a los hooks de `ob_invoke_hook_with_table` como `func(mod, LEVEL)`, pero `DOOM.end_level` está declarado como `DOOM.end_level(LEVEL)`. Su `LEVEL` es, por tanto, el módulo del juego, que no tiene `patch` ni `description`, y v20 no escribe parches CWILVxx. Las exportaciones lo confirman. El port reproduce ese comportamiento; `NameGfx` está portado para el caso en que sí se llame.

En el motor, `PrepareV20` desactiva el dibujo de títulos (`GenerateOptions::drawTitles = false`), porque las decisiones se mantienen y el dibujo no consume RNG. `Publish` registra los logotipos del primer mapa de la sesión. Los planos O_* se añaden como texturas `Flat`. Cada parche sustituye las texturas de pared que el `TEXTURE1`/`TEXTURE2` cargado compone con ese único parche en el origen. En Doom II son CEMENT1, CEMENT2, CEMENT4 y CEMENT5. Desde la FASE 1.3 la sustitución es reversible (`proc_textures.cpp`, véase más abajo). Evidencia: `smoke_obsidian_v20_engine.ps1 -Seed 2986,1,777,5` termina con código 0 y el registro `9 generated graphics, 4 textures replaced, 5 added`. La semilla 2986 usa `O_BLACK` en paredes y la 1 usa CEMENT5.

## FASE 1.3 — UZBloom: PROCINFO y partida procedural desde el menú

Compilación: `build-bloom-phase124a`, objetivo `zdoom` (ejecutable `uzbloom.exe`, reconfigurado con `-DZDOOM_EXE_NAME:STRING=uzbloom`) y `uzbloom_pk3`, `RelWithDebInfo`, 2026-12-01. Versión `5.1.0-pre.369+0d73816-m`. Runtime: `build-runtime-phase1.3-uzbloom` (ignorado por Git), con `uzbloom.exe`, `uzbloom.pk3` (24,4 MB; incluye `filter/doom.id.doom2/procinfo.txt`, `zscript/uzbloom/procedural.zs`, el menú `UZBloomModeMenu` y los 820 WAD de prefabs más 6 de datos de Obsidian en `obsidian/`). Pruebas de este apartado con `wads/Doom2.wad` y la semilla 4242.

### Port: modo episodio y recursos en memoria

`obsidian_v20_tests.exe --generate embedded 123456 <wad>` con `V20_EPISODE=7:k` (episodio de 7 mapas, construye el mapa k), `theme=tech`, `float_size=Progressive` entre 20 y 55 y `bool_pistol_starts=0`:

| Mapa | Sectores | Linedefs | Cosas |
|---|---|---|---|
| 1 | 1.109 | 7.171 | 291 |
| 4 | 2.856 | 16.724 | 351 |
| 7 | 2.980 | 17.929 | 482 |

El mapa 4 repetido dio el mismo md5 (`feee8cdd…`), tanto con prefabs leídos del disco como entregados en memoria (`V20_MEMORY_RESOURCES=1`, la ruta que usa el motor con `uzbloom.pk3`). Los cambios del modo episodio solo actúan con `episodeMaps > 0`: `validate_obsidian_v20.sh` con el ejecutable de pruebas recompilado dio **47/47 PASS** (`build-phase129-reference/validate-phase13.txt`).

`obsidian_v20_tests.exe --procinfo wadsrc/static/filter/doom.id.doom2/procinfo.txt` analiza el lump de Doom II: tres episodios de 7 mapas (`PE1M1..PE1M7`, `PE2M*`, `PE3M*`, `levelnum` 9101, 9201 y 9301), opciones combinadas de `defaults` y episodio, y el ZMAPINFO derivado.

### Motor

`src/procedural/tests/smoke_uzbloom_campaign.ps1 -Seed 4242` (todas las ejecuciones con código 0):

| Caso | Comprobación | Resultado |
|---|---|---|
| menu | `menu_game` muestra la elección Procedural / Classic Doom II; `openmenu UZBloomProcedural` muestra el menú de episodios con los tres de `PROCINFO` | OK, capturas `01-mode-menu.png` y `02-procedural-episodes.png` |
| default | `-procgame 3 -seed 4242` con el `PROCINFO` de `uzbloom.pk3` | OK, PE3M1 generado y jugador colocado |
| episode | `PROCINFO` de prueba cargado con `-file` (un episodio de 3 mapas, `intermission = false`): mapa 1, `changemap +` genera el mapa 2 durante la transición, `save` | OK: PE1M1 «Adventure to the Southwest Alleys» (838 sectores, 2,5 s), PE1M2 «Course of Decadence» (1.022 sectores, 3,4 s), «Partida guardada» y autoguardado `auto01.zds` |
| load | Un proceso nuevo carga la partida guardada | OK: «procedural game, seed 4242», PE1M2 regenerado; posición del jugador (−1080, −512, 8) igual a la guardada |
| hub | Mod de muestra (`make_uzbloom_hub_sample.py`): hub `UZBHUB`, `changemap PE1M1`, `changemap +` hasta el jefe y vuelta al hub | OK: 1 Cyberdemon en PE1M2 (jefe del episodio 1), «portal of episode 1 closed» y `UZBloomProc.EpisodeDone(1)` verdadero al volver |
| classic | `+map MAP01` sin partida procedural | OK, ninguna sesión procedural |
| back-to-classic | `-procgame 2` y después `map MAP01` en el mismo proceso | OK: «the procedural game ended; textures restored» |

Regresión del prototipo `-obsidian-v20` con el nuevo ejecutable y los recursos leídos de `uzbloom.pk3` (`smoke_obsidian_v20_engine.ps1 -RuntimeDirectory build-runtime-phase1.3-uzbloom -Seed 777,1`): código 0 y capturas. El PWAD exportado de la semilla 777 es idéntico byte a byte al de la FASE 1.2.9, que leía los prefabs del disco (md5 `e810fae0…`).

Un `PROCINFO` cargado con `-file` y `maps = 99` se rechazó con `procinfo.txt/PROCINFO:2: value out of range (1 to 30)`, y Doom II MAP01 arrancó con código 0.

Errores encontrados y corregidos durante la fase:

- Añadir un lump con `AddFromBuffer` durante `G_ParseMapInfo` corrompía el montón al arrancar (0xC0000374). El MAPINFO derivado de `PROCINFO` se lee ahora desde memoria con `FMapInfoParser::ParseMapInfoText`, sin tocar el sistema de archivos.
- El autoguardado tras una transición fallaba: `PutSaveWads` pasaba un nombre nulo para un mapa en memoria. Ahora anota el IWAD.
- `SourceName` del mapa en memoria apuntaba a un texto temporal; se guarda en `MapData::memorySourceName`.
- La intermisión de un jugador solo avanza con eventos de tecla, que la consola no genera; las pruebas usan `intermission = false`.

### Pantalla de carga

Al generar un mapa de la partida de `PROCINFO` se dibuja una pantalla como la de arranque (fondo negro, `BOOTLOGO`, barra) con el paso actual encima de la barra: «Generating procedural map N of M - <fase>» (fases: planning the episode, growing the layout, placing keys and switches, building rooms, placing monsters, placing items, building the geometry), «Loading saved game: rebuilding map N of M - <fase>» al cargar una partida, y «Loading procedural map: <título>» al terminar. El port informa de la fase con un contador atómico (`GenerateOptions::progress`); el hilo principal dibuja con el 2D del juego y atiende los mensajes de la ventana. La primera versión reutilizaba la textura de `FStartScreen` y fuera del arranque solo producía un fotograma negro o el último del arranque; se sustituyó por el dibujo con texturas registradas.

Capturas de la ventana (`PrintWindow`) en `build-runtime-phase1.3-uzbloom-test/capture-*`, ventana de 1280×800:

| Caso | Texto observado |
|---|---|
| Partida nueva desde el juego (`map PE1M1`) | «Generating procedural map 1 of 7 - building rooms», barra a ~40 % |
| Arranque directo (`-procgame 1`) | «Generating procedural map 1 of 7 - building rooms» |
| Carga de partida guardada (`load procedural.zds`) | «Loading saved game: rebuilding map 2 of 3 - growing the layout» |
| Transición entre mapas (`changemap +`) | «Generating procedural map 2 of 3 - building rooms» |

La batería `smoke_uzbloom_campaign.ps1` repetida con este ejecutable pasó 7/7 (con la misma posición del jugador tras cargar). `validate_obsidian_v20.sh` con el ejecutable de pruebas que incluye el aviso de fases: 47/47 PASS (`build-phase129-reference/validate-phase13b.txt`).

Límites de estas pruebas: la elección en el menú se verificó con capturas y con `openmenu`; el recorrido completo con teclado (elegir dificultad y empezar) no está automatizado. Los portales del hub se probaron con `changemap`, no recorriéndolos. Hubo cierres intermitentes al arrancar con 0xC0000409 y sin ninguna salida: uno en una ejecución de la batería con `uzbloom.exe` (la repetición pasó completa) y dos con el ejecutable de la FASE 1.2.9 (uno de ellos en 12 arranques seguidos; `uzbloom.exe` pasó 12 de 12). Véase [KNOWN_ISSUES.md](KNOWN_ISSUES.md).

### Identidad visual (logotipo, icono y colores)

`python branding/uzbloom/make_assets.py` (Pillow 12.3.0, Python 3.14.7) genera `graphics/bootlogo.png` (680×380), `ui/banner-dark.png` y `ui/banner-light.png` (500×200), `src/win32/icon1.ico` (16 a 256 px, 10 tamaños), `zdoom.icns`, `zdoom.xpm` y el SVG de freedesktop desde `branding/uzbloom/uzbloom-logo-source.png`, copia sin capas de `gfx/uzbloom_logo2.psd` (la diferencia con la imagen entregada es ruido de compresión: media < 0,2 por canal). `ui/theme.txt` usa el negro, el gris (`#808080`) y el rojo (`#fa0101`) del logotipo; la barra de la pantalla de carga procedural toma el acento del tema (`Theme::getAccent`).

Comprobaciones con `uzbloom.exe` compilado tras el cambio (`build-bloom-phase124a`, `RelWithDebInfo`), en la copia `build-runtime-phase1.3-uzbloom-test`:

- Captura de la ventana durante `-procgame 1 -seed 4242`: logotipo nuevo, barra roja, texto «Generating procedural map 1 of 7 - growing the layout» e icono nuevo en la barra de título.
- Captura del lanzador con `-showlauncher`: cabecera negra con el banner nuevo y controles en negro y gris. El banner se ve escalado con la escala de pantalla del equipo de pruebas.
- `smoke_uzbloom_campaign.ps1 -Seed 4242 -RuntimeDirectory build-runtime-phase1.3-uzbloom-test`: 7/7 con código 0; misma posición tras cargar (-1080, -512, 8).
- No verificado: tema claro del lanzador en ejecución (solo vista previa del banner sobre blanco), iconos de macOS y Linux en sus sistemas.

## FASE 1.4 — UZBloom Advanced Level Design Director (primera entrega)

Compilaciones del 2026-12-01: `build-procedural-tests-rwdi` (`obsidian_v20_tests`, `RelWithDebInfo`) y `build-bloom-phase124a` (`uzbloom.exe` 5.1.0-pre.373, `uzbloom.pk3`). Runtime de pruebas `build-runtime-phase1.3-uzbloom-test`. Artefactos en `build-phase14/` (ignorado por Git).

### Herramientas

- `obsidian_v20_tests.exe --generate embedded <semilla> <wad>` con `V20_DIRECTOR=advanced[;circularity=..;pattern=..]` genera con el director e imprime su informe; `V20_DIRECTOR=classic` genera el perfil clásico y solo ejecuta el análisis del mapa. `UZB_NAV_DEBUG=1` vuelca la frontera de lo alcanzable y `UZB_NAV_REACH=<archivo>` escribe un carácter por sector (1 alcanzable).
- `build-phase14/gen.sh <semilla> <mapa> <tema> <wad> [director]` (episodio de 7 mapas, `float_size=Progressive` 20–55), `build-phase14/corpus.sh` (mapas 2, 4 y 6 por semilla, temas tech/urban/hell en turno) y `build-phase14/compare.sh` (PWAD clásico y avanzado del mismo mapa, registro y planta con los cierres marcados).

### Resultados

- **Perfil clásico intacto.** `validate_obsidian_v20.sh` con el ejecutable que incluye el director: 47/47 PASS (`build-phase129-reference/validate-phase14a.txt`) y de nuevo 47/47 con el código final, que incluye puentes, escalones y atajos (`validate-phase14b.txt`). Semilla 123456, mapa 4 de 7, tech: md5 `feee8cdd…`, igual que en la FASE 1.3, con y sin el análisis activado. `smoke_uzbloom_campaign.ps1 -Seed 4242` con el motor nuevo: 7/7, misma posición tras cargar (-1080, -512, 8) que en 1.3.
- **Determinismo del avanzado.** Semilla 4242, mapa 4, urban: tres generaciones con md5 `c3b4209e…`. En el motor, `-procprofile advanced`, PE1M2 guardado y cargado en otro proceso: mismo mapa (1.633 sectores y el mismo informe) y misma posición (-1895, -1056, 8). La misma partida con el perfil clásico se rechaza («this savegame was made with another procedural configuration»).
- **Corpus avanzado** (semillas 1, 777, 4242 y 2002; mapas 2, 4 y 6; 12 mapas, todos generados con código 0): 13 puentes, 42 pares candidatos, 40 conexiones planificadas. Resultado: 10 bucles de ida y vuelta (8 con escalones), 2 bucles con llave, 6 caídas de un sentido, 1 ventana y 21 descartadas; ruta cerrada más larga, 7 habitaciones. Verificación sobre el mapa Doom: 12 bucles y 6 caídas verificados, **0 fallos**. Atajos con interruptor: 0.
- Antes de los puentes, los mismos mapas tenían 1–2 cierres cada uno, casi todos caídas; los mapas pequeños siguen pudiendo quedar sin ninguno (semilla 1, mapa 2; semilla 4242, PE1M1 en el motor).
- Ejemplos para Ultimate Doom Builder en `build-phase14/compare/` (`4242-4-urban`, `2002-4-urban`, `4242-2-tech`, `4242-6-hell`, cada uno `-classic.wad` y `-advanced.wad`, con su planta `.png` y su registro).

### Límites de estas comprobaciones

El analizador no modela pendientes, suelos 3D ni todos los mecanismos de prefabs (véase [KNOWN_ISSUES.md](KNOWN_ISSUES.md)): en algunos mapas, también clásicos, no alcanza todas las llaves o la salida. No hay todavía partidas completas sin trucos ni evaluación visual de los bucles con escalones; ambas forman parte de 1.4.5 y de la evaluación del responsable.

## FASE 1.4 — Entrega final (1.4.1–1.4.5)

Compilaciones del 2026-12-01 (tarde): `build-procedural-tests-rwdi` (`obsidian_v20_tests`, `RelWithDebInfo`) y `build-bloom-phase124a` (`uzbloom.exe`). Runtime de pruebas `build-runtime-phase1.3-uzbloom-test`; el runtime de juego `build-runtime-phase1.3-uzbloom` se actualizó con el mismo ejecutable cuando no estaba en uso. Receta del director: 2.

### Herramientas nuevas

- `build-phase14/corpus2.sh <dir> <advanced|classic> semillas...`: mapas 2, 4 y 6 de un episodio de 7 (`float_size=Progressive` 20–55, tamaños crecientes) por semilla, temas tech/urban/hell en turno, 4 procesos.
- `build-phase14/summary.py <dir-avanzado> <dir-clásico> [salida.md]`: tabla por mapa y medias de los criterios de calidad de ambos perfiles.
- `build-phase14/compare.sh <semilla> <mapa> <tema> [dir]`: PWAD clásico y avanzado para Ultimate Doom Builder, registros y plantas (`build-phase14/tools/draw.py`; en verde lo alcanzable, círculos en las conexiones del director y en los monumentos).
- `UZB_EVAL_DEBUG=1`: vuelca la frontera de lo alcanzable, las llaves no alcanzadas y las regiones de bloqueo.

### Resultados

- **Clásico intacto.** `validate_obsidian_v20.sh`: 47/47 PASS (`build-phase129-reference/validate-phase14c.txt`). Semilla 123456, mapa 4, tech: md5 `feee8cdd…` sin director y con el análisis clásico (`V20_DIRECTOR=classic`). El cambio posterior a esa validación (alternativa de atajo a bucle con llave) solo actúa con el director planificando.
- **Determinismo.** Avanzado, semilla 4242, mapa 4, urban: dos generaciones con md5 `ffe2e63b…`. En el motor (`-procprofile advanced -procgame 1 -seed 4242`), dos procesos generaron PE1M1–PE1M4 con informes idénticos.
- **Guardar y cargar.** PE1M3 guardado con el perfil avanzado y cargado en otro proceso: mismo mapa (2.131 sectores, 13.189 linedefs). Con `-procprofile classic` la carga se rechaza («this savegame was made with another procedural configuration»). La receta 2 cambia el digest: las partidas avanzadas de la receta 1 tampoco se cargan.
- **Corpus comparativo** (semillas 1, 777, 4242, 2002, 31337 y 90210; mapas 2, 4 y 6; 18 mapas por perfil, todos con código 0; `build-phase14/e5a` avanzado, `build-phase14/e3c` clásico, resumen en `build-phase14/e5-summary.md`):

  | | Avanzado | Clásico |
  |---|---|---|
  | Calidad media (0–100) | **57,8** | 25,6 |
  | Bucles significativos | 0,48 | 0 |
  | Reutilización | 0,76 | 0 |
  | Retornos por otra entrada | 0,76 | 0 |
  | Retornos desde otra altura | 0,42 | 0 |
  | Atajos (habitaciones ahorradas) | 0,34 | 0 |
  | Variedad de recorridos | 0,38 | 0 |
  | Anticipación | 0,39 | 0,36 |
  | Landmarks | 0,20 | 0,26 (habitación mayor como referencia) |
  | Contraste lumínico | 0,55 | 0,43 |
  | Contraste espacial | 0,82 | 0,76 |
  | Ritmo | 0,90 | 0,73 |
  | Coherencia constructiva | 0,74 | 0,72 |
  | Riqueza arquitectónica (indicador) | 1,00 | 1,00 |
  | Progresión demostrada por el modelo | 8/18 | 9/18 |
  | Tiempo total de generación (4 procesos) | 390 s | 330 s |

- Construcciones del director en los 18 mapas: 24 puentes, 66 pares candidatos, 61 conexiones planificadas; 16 bucles (11 con escalones), 5 bucles con llave, 1 atajo con interruptor, 5 caídas, 3 ventanas, 31 descartadas. Verificación sobre el mapa: 22 bucles y 4 caídas verificados, **1 fallo** (una caída de 128 unidades sin paso en el modelo). Patrón principal construido en 10 de 18 mapas (los otros 8, «not built» en el informe). Reglas de diseño: 16 monumentos, 77 cambios de presión por rol, 13 recompensas, 36 intenciones de techo, 68 cambios de luz, 1 encuentro al regresar, 5 encuentros en la arena, 15 pistas de secretos (estilo `more`).
- Ajustes hechos con la evidencia del corpus: un bucle con desnivel de 24 resultó de un solo sentido (el prefab de puerta añade su propio escalón) y una caída de 32 no tenía paso; desde entonces una puerta solo une desniveles de hasta 16 (más, escalones) y una caída exige más de 48. Los atajos sin armario libre para el interruptor pasan a bucle con la misma llave.
- **Modelo de navegación**: se corrigieron en esta entrega llaves en pedestal (se cogen tocándolas desde el lado), interruptores al fondo de nichos con línea bloqueante (se pulsan desde fuera), sectores de control a ±16.000, pendientes `Plane_Align`, suelos 3D sólidos y, sobre todo, la fusión de sectores del backend CSG: el grafo trabaja con regiones conexas, no con números de sector (antes podía «unir» un depósito de monstruos con una sala). Regiones de posible bloqueo encontradas: 2 mapas avanzados y 3 clásicos; las del avanzado no están en conexiones del director (fosos y huecos de v20 o límites del modelo).
- **Evaluación**: 0,58 s de media por mapa avanzado en el ejecutable de pruebas (incluye rayos de visión y progresión); en el motor solo se ejecuta con el perfil avanzado.
- **Capturas en el juego** (`build-phase14/screens14`, 16 imágenes y el registro): monumento (`Huge_generator_turbine`) en PE1M2, un bucle de PE1M2, un monumento de terminales en PE1M3. Para situar la cámara se usaron `warp`, `god` y `notarget`: no son partidas. Una de las posiciones de PE1M3 cayó fuera del mapa y muestra el vacío.
- **Comparación para Ultimate Doom Builder**: `build-phase14/compare14` (4242-2-tech, 31337-2-tech, 4242-4-urban, 777-4-urban, 2002-6-hell, 90210-6-hell), cada uno con su PWAD clásico y avanzado, planta y registro.

### Límites

- El modelo no demuestra la progresión en la mitad de los mapas de **ambos** perfiles (agua profunda, suelos 3D no sólidos, mecanismos de prefabs, movimiento real); esos mapas no están demostrados como imposibles, solo no demostrados.
- No se han jugado partidas completas sin trucos: quedan para la evaluación del responsable, junto con la evaluación visual de escalones, monumentos y ritmo.
- Los landmarks se ven desde menos habitaciones que la habitación mayor de los mapas clásicos: el monumento está en el suelo de la sala y se mide a su altura; las rutas hacia el landmark se prefieren, pero las vistas largas dependen de las ventanas que v20 permita.
- Los encuentros al regresar son raros (1 en 18 mapas): requieren una meta en la habitación posterior de una ruta y un armario libre en la anterior.

## Plan de pruebas futuro

| Grupo | Casos y aceptación |
|---|---|
| Tradicional | Comparar referencia/candidato con procedural desactivado: IWAD solo, mods, prioridades y reemplazos, carga/salida, guardados y cooperativo |
| Requisitos | IWAD ausente/incompatible, material/clase faltante: diagnóstico útil; nunca sustituir IWAD por PK3 ni cargar BlooM implícitamente |
| POC | Habitación, suelos/paredes, colisión, inicio válido y salida al destino; reconstrucción BSP y apertura en UDB |
| Determinismo | Repeticiones de misma receta con hashes idénticos; órdenes de enumeración controlados; matriz de compiladores/plataformas antes de prometer equivalencia |
| Robustez | Geometría degenerada, referencias inválidas, solapamientos, límites de coordenadas, presupuestos de memoria/tiempo y reintentos |
| Prefabs | Remapeo de tags/TIDs/IDs, costuras, alturas, puertas y rechazos de ACS/portales no soportados |
| Persistencia | Reinicio del proceso, ida/vuelta a hub, inventario, versión de generador cambiada y recursos distintos |
| Red | Dos o más procesos, contenido desordenado o diferente, hash discrepante, barrera de carga, transición y demo |

Registrar para cada ejecución: commit, versión/hash del ejecutable, configuración, receta/semilla, manifiesto ordenado de recursos, comando relativo, backend, resultado esperado/real, código de proceso, logs y acciones humanas. No versionar los IWAD de prueba; para automatización distribuida utilizar únicamente fixtures propios o contenido redistribuible autorizado.

## FASE 1.4.5 — Segunda iteración: aceptación, prueba masiva y evaluación del responsable

Compilaciones del 2026-12-01/02: `build-procedural-tests-rwdi`, `build-bloom-phase124a`. Herramientas nuevas en `build-phase14/` (ignorado por Git): `mass.sh` (una semilla por mapa, niveles 1–7 y temas en rotación, solo registro y md5), `mass_summary.py`, `diagrun.sh`, `tools/zoom.py` (planta ampliada con alturas y especiales) y variables `UZB_EVAL_DIAG`, `UZB_EVAL_SECTOR`, `UZB_EVAL_REACH`, `UZB_ATTEMPTS`, `V20_FORCE_ATTEMPT`, `UZB_ACCEPT_BUDGET`.

### Prueba masiva con aceptación (1.024 semillas, perfil avanzado, 16 intentos)

`build-phase14/m2a`, código anterior a la elección del landmark por tamaño. Todas las cifras con 14 procesos en paralelo:

- **Aceptación:** 1.024 de 1.024 mapas aceptados. 500 (48,8 %) al primer intento; media de 2,12 intentos y máximo de 14. Se rechazaron 1.143 de 2.167 intentos (52,7 %).
- **Causas de rechazo:** patrón no construido sobre el mapa, 1.068; objetivos no alcanzados, 120; progresión no demostrada, 96; conexión del director no verificada, 68; geometría (límite del formato binario), 22.
- **Mapas aceptados:** el 100 % tiene geometría válida, progresión demostrada, ningún bloqueo, objetivos alcanzables y el patrón construido sobre la geometría.
- **Pasada clásica de referencia** (726 mapas antes de detenerla): progresión demostrada en 694, sin bloqueo en 481.
- **Transformaciones:** 1.290 encuentros instalados, 1.287 verificados sobre el mapa (99,8 %). 600 de 1.024 mapas alcanzan el objetivo de la intensidad.
- **Landmarks:** se ven desde 0,98 habitaciones de media, frente a 1,02 de la habitación mayor del clásico. No lo superaba; después se cambió la elección (véase abajo) y no se repitió la prueba masiva.
- **Tiempos:** 80,7 s de media por mapa avanzado (reintentos y evaluación) y 26,3 s por mapa clásico.

Una primera pasada con el código anterior a las correcciones del verificador (`m0a-before-fixes`) daba 2,43 intentos de media y 43 % al primer intento.

### Correcciones del verificador encontradas en el diagnóstico

Están descritas en [PROCEDURAL_SPEC.md](PROCEDURAL_SPEC.md) (1.4.5, segunda iteración). En la muestra de 24 mapas no demostrados, los que el modelo no podía demostrar pasaron de 24 a 3 tras las correcciones de regiones, ranuras, interruptores en nichos, líneas de disparo y rangos de Boom. Los fosos sin salida se resolvieron con barandillas.

### Jugador automático

En 4 mapas (PE1M1, semillas 4242, 777, 2002 y 31337, dificultad 1) llegó a 16–24 de 24–27 objetivos (contando los reintentos), con 0–1 muertes, sin terminar ninguno dentro de 30 minutos de juego. Se atasca en tramos concretos. **No demuestra que un mapa sea completable**; la prueba es el verificador. Queda como herramienta de diagnóstico.

### Evaluación del responsable (2026-12-02)

Jugó PE1M1 y PE1M2 del perfil avanzado sin trucos. Opinión:
- los mapas se pueden terminar, son algo difíciles y el ritmo de combate es bueno;
- no vio nada raro a nivel visual;
- **no percibió la circularidad** ni diferencias de diseño respecto al sistema anterior;
- el tiempo de carga (hasta un minuto con reintentos, agravado por las pruebas en segundo plano) es inadmisible.

**Decisión:** quitar los reintentos y mantener el perfil avanzado opcional. El clásico sigue siendo el perfil por defecto.

### Estado tras la decisión (un solo intento)

- **Carga en el motor** (semilla 4242, máquina sin carga): clásico 5,0 / 7,1 / 6,5 s; avanzado 5,3 / 6,4 / 8,5 s en PE1M1–PE1M3.
- **Clásico:** md5 `feee8cdd…` (semilla 123456, mapa 4).
- **Determinismo del avanzado:** dos generaciones con md5 `1330c60f…` (semilla 4242, mapa 4, urban).
- **Paridad:** `validate_obsidian_v20.sh` con el código final, 47/47 PASS (`build-phase129-reference/validate-phase14e.txt`).
- Con un solo intento, en torno a la mitad de los mapas avanzados no cumple alguna comprobación obligatoria del evaluador (casi siempre el patrón; a veces la progresión no demostrada por el modelo). Se entregan igualmente y el informe lo indica.

## FASE 1.5 — Ensamblador de prefabs (2026-12-02)

Compilaciones: pruebas en `build-phase15-tests` (Visual Studio 18 2026, Release: `prefab_tests`, `uzb_prefab`, `obsidian_v20_tests`); motor en `build-bloom-phase124a` (RelWithDebInfo, objetivo `zdoom`, `uzbloom.exe`); runtime de la fase en `build-runtime-phase1.5` (el runtime 1.3, donde juega el responsable, no se tocó). Material local en `build-phase15/` (ignorado por Git).

### Pruebas de contrato

`prefab_tests` (CTest `prefab_assembler`) y `obsidian_v20_primitives`: 2/2 PASS.
- **UDMF:** lectura y escritura sin perder campos.
- **Validador:** cada código de error.
- **Ascensor:** hace alcanzable una cornisa.
- **Transformaciones:** flats y planos de pendiente alineados en los 4 giros.
- **Ensamblador:** 450 mapas sintéticos verificados y deterministas.

### Material de prueba

- **Ejemplo genérico** (`make_prefab_sample.py build-phase15 --iwad wads/Doom2.wad`, versionado):
  - 24 prefabs originales con texturas de Doom II, todos válidos;
  - salas con ascensor, escaleras, rampa `Plane_Align`, 3D floor con sector de control y patio con cielo;
  - pasillos, cruces y salidas;
  - 6 grupos de actores y 2 islas de decoración;
  - zonas «tech» y «stone».
- **BlooM recortado** (`cut_prefabs.py wads/bloom.pk3 ...` seguido de `uzb_prefab fix`; local, no distribuible):
  - 270 prefabs de BLM01–09 y 171 utilizables;
  - `PROCINFO` con zonas doom/blood, llaves de BlooM (5→1, 6→2, 13→3), hiedra y raíces (`XTEX018W`, `MTEXT2`, `MTEXT1`, `XTEX0699`) en zonas Doom, y circuitos (`MIXD4`, `MIXX4`, `MIXX1`, `MIXY2`) en zonas Blood.

### Prueba masiva (1.024 semillas × 7 mapas = 7.168 mapas por conjunto; cada mapa generado dos veces)

`uzb_prefab mass --procinfo <procinfo> --seeds 1024 --maps 7 [--attempts 1] <prefabs>`; informes en `build-phase15/mass-*.md`.

| Conjunto | Intentos máx. | Verificados | Al primer intento | Intentos medios | Rechazos y causas | Tiempo medio (máx.) | Determinismo |
|---|---|---|---|---|---|---|---|
| Ejemplo genérico | 16 | 7.168 (100 %) | 99,94 % | 1,0006 | 4 de 7.172: pocas salas | 1,92 ms (8,8) | 7.168 iguales |
| Ejemplo genérico | 1 | 7.168 (100 %) | 100 % | 1 | 0 | 1,91 ms (7,1) | 7.168 iguales |
| BlooM recortado | 16 | 7.168 (100 %) | 89,3 % | 1,12 | 878 de 8.046 (10,9 %): pocas salas | 9,8 ms (31) | 7.168 iguales |
| BlooM recortado | 1 | 7.168 (100 %) | 100 % | 1 | 0 | 8,9 ms (31) | 7.168 iguales |

- **Qué significa «verificado»:**
  - índices válidos;
  - ninguna línea cruzada;
  - inicio dentro del mapa;
  - todas las llaves alcanzables;
  - salida alcanzable desde el inicio con las llaves, con el modelo de movimiento de Doom (que no cruza fosos mortales).
- **Con un solo intento** se acepta un mapa más pequeño de lo previsto (BlooM: 8,9 salas de media, frente a 9,7 con reintentos). Ningún mapa falla por geometría ni por progresión.
- **Medias por mapa (ejemplo):**
  - 10,5 salas, 4,3 pasillos o cruces, 13,8 juntas, 5,7 puertas, 2,1 llaves;
  - 44 monstruos, 26 objetos, 48 overlays;
  - 3,1 grupos y 1,0 islas de decoración;
  - en el 87 % de los mapas hay frontera entre zonas.
- **Medias por mapa (BlooM):**
  - 9,7 salas, 1,9 pasillos generados, 1,9 llaves;
  - 32 monstruos, 36 overlays;
  - 1.063 líneas y 176 sectores.
- **Lectura del catálogo:** 1,8 ms (ejemplo) y 264 ms (BlooM, 270 prefabs).

### Causas investigadas y corregidas (no ocultadas con reintentos)

Durante el desarrollo, cada causa de rechazo se reprodujo con `--attempts 1`, `uzb_prefab explain` y la traza `UZB_PREFAB_DEBUG=1`.
- **Validador:**
  - aceptaba salas que solo se recorren en un sentido; ahora exige que los conectores se alcancen entre sí;
  - muestreaba un punto delante del conector que caía en otro sector; ahora usa el sector del propio conector;
  - añadía conectores rechazados;
  - no detectaba líneas que salen de los extremos de un conector (huecos de puerta).
- **Modelo de navegación:**
  - pendientes y alturas de vértice;
  - 3D floors sólidos (espacios por sector);
  - agua nadable (salir por la superficie o por el fondo);
  - **fosos de muerte instantánea** (`Damage_InstantDeath`, 594 sectores con suelo `F_SKY1` en tres mapas de BlooM), que antes contaba como transitables. **Los resultados de BlooM anteriores a esta corrección sobrestimaban la progresión demostrada; los de la tabla son posteriores.**
- **Ensamblador:**
  - conectores casi paralelos aceptados con 2,5° de tolerancia (juntas torcidas);
  - sectores de control que quedaban dentro del mapa;
  - salas de un solo sector tomadas por sectores de control;
  - llaves en zonas que solo se alcanzan tras su puerta, o pegadas a una pared;
  - inicio en zonas sin retorno;
  - altura de las juntas sobre 3D floors;
  - crecimiento bloqueado por callejones y por conectores diagonales;
  - cuarto de salida solo en los ejes.

### Motor (`smoke_prefab_assembler.ps1`, semilla 4242)

`powershell -File src/procedural/tests/smoke_prefab_assembler.ps1`; registros y capturas en `build-runtime-phase1.5/smoke-prefabs/`.

| Escenario | Resultado |
|---|---|
| `sample` (Doom II + ejemplo) | OK: catálogo de 24 en 1 ms; PE1M1 en 44 ms (231 líneas, BSP 0,001 s); PE1M2 en 3 ms; guardado |
| `load` (otro proceso) | OK: regenera el mismo mapa (mismo informe de ensamblado) |
| `bloom` (BlooM + salas recortadas) | OK: catálogo en 294 ms; PE1M1 en 48 ms; PE1M2 en 9 ms; sin errores de script; el jugador empieza con salud 100 |
| `vanilla` (sin PK3 de prefabs) | OK: el `PROCINFO` del motor sigue usando v20 (PE1M1 en 4.057 ms) |
| `classic` | OK: MAP01 sin partida procedural |

Las capturas muestran la mezcla buscada: arquitectura Blood con hiedra de BlooM superpuesta, junto a una puerta y una pared técnica de Doom.

La prueba en el motor detectó dos fallos más, ya corregidos:
- `offsetx` con decimales al partir líneas (el cargador exige un entero);
- un inicio junto a un foso mortal, que hacía morir al jugador nada más empezar.

Fallo detectado por el responsable con `Jugar-Prefabs-BlooM.bat` (2026-12-02), ya corregido:
- **Síntoma:** error fatal `create_directory ... PE1M1-<semilla>.wad.lock` con `-procexport` en un runtime nuevo.
- **Causa:** la exportación de la campaña (v20 y prefabs, desde la fase 1.3) no creaba `build-procedural-generated/`; el runtime 1.3 ya tenía esa carpeta.
- **Corrección:** `ExportCampaignMap` en `proc_campaign.cpp` crea la carpeta.
- **Cobertura:** el smoke borra la carpeta y usa `-procexport` en `sample` y `bloom`.
- **Reproducción y verificación:** con el ejecutable anterior el smoke se detiene tras el ensamblado de PE1M1. Con el corregido, los 5 escenarios dan OK, y la semilla 1723627105 del responsable exporta PE1M1 (34 sectores, 401 líneas) y empieza la partida.

Además, el jugador empezaba mirando una pared a pocos pasos. Ahora se aparta de la decoración de la sala y mira hacia la dirección más abierta, desempatando hacia la salida. Las cifras de la tabla son posteriores a estos ajustes.

### Paridad v20

`validate_obsidian_v20.sh build-phase15-tests/Release/obsidian_v20_tests.exe`: **47/47 PASS** (`build-phase129-reference/validate-phase15.txt`). El código de v20 no se modificó en esta fase.

### Pendiente del responsable

Guía: `build-phase15/human-eval/GUIA-EVALUACION-1.5.md`. Lanzadores en `build-runtime-phase1.5/`: `Jugar-Prefabs-Ejemplo.bat` y `Jugar-Prefabs-BlooM.bat`.
- Revisión en Ultimate Doom Builder: mapas en `build-phase15/dump-sample` y `dump-bloom`.
- Partidas completas.

### Prefab Forge: 3D floors y exportación (2026-12-02)

Prefab Forge (`prefabforge/index.html`, herramienta del responsable) ajustada para exportar a UZBloom:
- se lleva los sectores de control de los 3D floors y transferencias;
- omite `sideback = -1`;
- comprueba la franja de 32 unidades, las referencias, las cerraduras y los polyobjects;
- reabre un WAD exportado sin renumerar.

Pruebas, con su código ejecutado en Node 24 y un stub mínimo del DOM:
- **Caso sintético:** sala con un parche de suelo (etiqueta 7) y su 3D floor de control lejos. La herramienta incluye el sector de control y conserva la línea 160. `uzb_prefab check` da el prefab por válido, y `explain` detecta el sector de control.
- **BlooM real:** 37 extracciones de sectores con 3D floor de BLM01–09, INT00/01 y TESTMAP, con 70 sectores de control incluidos y apartados.
  - `uzb_prefab` detecta los sectores de control en las 13 piezas comprobadas.
  - La herramienta y el validador coinciden en referencias, conectores y cerraduras. La alcanzabilidad solo la comprueba `uzb_prefab`.
- **Ensamblado:** 5 mapas con las piezas válidas (`uzb_prefab assemble`, semillas 1–5). Todos verificados. Cada línea 160/209/210/211/50 apunta a un sector existente del mapa, y los sectores de control quedan por debajo del mapa.
- **Reapertura:** reabrir `ejemplos.wad` conserva MAP01–MAP03 y continúa en MAP04.

Fallo del validador encontrado y corregido: `sideback = -1` contaba como segunda cara, de modo que el conector se rechazaba y, al renumerar, `-1` pasaba a ser un índice válido. Ahora `MakePrefab` lo normaliza. Prueba nueva en `prefab_tests`, que pasa; motor recompilado e instalado en `build-runtime-phase1.5`.

### Prefab Forge: validación al momento y vista 3D (2026-12-02)

- **`uzb_prefab serve`** (validador HTTP solo en 127.0.0.1), probado con `curl`:
  - `/ping` responde;
  - `/check` da el veredicto del motor: prefab sintético válido con 1 sector de control; con un especial ACS en el conector, rechazado con `UnsupportedSpecial`, `BadConnector` y `NoConnector`; con la pieza BlooM MAP16, `Unreachable` y las 4 líneas de corte;
  - `../AGENTS.md` da 404 y otro `Host` da 403.
- **`PrefabForge.bat`:** probado en el puerto 8766 sin abrir el navegador; arranca el validador, que sirve la página.
- **Vista 3D:** la geometría se construye con el código de la página en Node para todos los mapas de `bloom.pk3` (BLM01–09, INT00/01, TESTMAP, TESTMAP2, TITLEMAP), sin errores ni valores no finitos, de 3 a 357 ms (BLM07, 5.628 sectores).
- **Chrome 158 sin ventana** (DevTools Protocol, WebGL con SwiftShader), con el mapa sintético y con BLM09:
  - Q activa la vista 3D y la desactiva, y la vista cenital vuelve centrada en la cámara;
  - W desplaza unas 220 unidades en 0,5 s, y el ratón gira la cámara;
  - el prefab se valida al momento («VÁLIDO, 4 sectores de control» en BLM09);
  - sin errores de consola. Capturas revisadas.
- **No probado:** la captura del ratón con clic (Pointer Lock), porque Chrome sin ventana no la permite. El giro con el botón izquierdo arrastrado sí se probó.
- **Límite conocido de la vista 3D:** sin texturas reales; donde el lateral de un 3D floor coincide con una pared se ve un rayado.

### Prefab Forge: castellano/inglés, pendientes y texturas reales (2026-12-02)

- **Pendientes `Plane_Align`** en bordes cortados: ahora se convierten en planos explícitos con el algoritmo de `MapLoader::AlignPlane` (`src/maploader/slopes.cpp`).
  - 12 pendientes reales de BLM01–03.
  - En cada una, el plano pasa por los extremos de la línea a la altura del sector de referencia y por el vértice más lejano a la altura propia. Error máximo: 1,6·10⁻⁹ unidades.
  - Normales bien orientadas y especial 181 eliminado.
  - `uzb_prefab check`: sin errores de formato.
  - Origen del problema: el responsable lo encontró al crear un prefab en BLM01. También se quitó el aviso de «lumps locales», que no aplica a UZBloom; solo queda una nota si el mapa tiene ACS.
- **Castellano/inglés** (Chrome sin ventana):
  - el botón cambia los textos de la cabecera, los paneles, el editor, la colección, la barra de estado y los veredictos, y se recuerda;
  - los mensajes del validador se traducen; probado con un ACS en el conector y con la pieza MAP16 (`Unreachable`);
  - sin errores de consola.
- **Texturas reales en la vista 3D:**
  - **Node, con `Doom2.wad` + `bloom.pk3`:** el registro se construye en 15 ms (2.860 texturas de pared, 162 flats, 538 parches). Todas las texturas que usan los 14 mapas de `bloom.pk3` se encuentran, entre 7 y 348 por mapa. Se decodifican compuestas de Doom II, flats, `textures/*.lmp` y compuestas del `TEXTURE1` de BlooM.
  - **Chrome**, con los recursos cargados con el botón «Texturas…»:
    - BLM09: 33/33 texturas en 1,1 s;
    - BLM01: 169/169 en 5 s;
    - BLM02: 187/187 en 4 s;
    - sin errores de consola. Capturas revisadas.
- **`uzb_prefab serve --resource`**, probado después de que el responsable cerrara el validador de prueba que bloqueaba el ejecutable:
  - `/resources` lista `Doom2.wad` y `bloom.pk3`;
  - los rangos devuelven 206 con `Content-Range` (cabecera `IWAD`, final del PK3);
  - un índice inexistente da 404 y un rango fuera del archivo, 416.
  - En Chrome, sin usar el botón, las texturas llegan solas: BLM01, 169/169 en 4,2 s; BLM09, 33/33 en 1,1 s. Sin errores de consola.

### Prefab Forge: líneas con ACS (2026-12-02)

- **Origen:** el responsable recibió «UnsupportedSpecial» sin saber qué línea fallaba (BLM01 tiene 62 líneas con ACS). El «validador no conectado» de su captura se debió a un validador de prueba con tiempo límite que ocupaba el puerto y que después se cerró.
- **Cambios:**
  - la comprobación básica nombra las líneas y las cosas con especiales no admitidos y las marca en rojo;
  - el botón «Quitar ACS y cosas no admitidas» las limpia.
- **Prueba en Chrome**, con un validador de prueba en el puerto 8770: una pieza de BLM01 con 10 sectores.
  - Antes: líneas 16 y 52 (especial 80, ACS) y cosa 5 (tipo 9301), rechazada con 3 errores.
  - Después del botón: «VÁLIDO (2 sectores de control)».
  - Sin errores de consola.

### Prefab Forge: proyectos y texturas de los prefabs (2026-12-02)

- **Causa de que los prefabs se vieran sin texturas:** abrir un segundo archivo en «Abrir WAD / PK3» (por ejemplo, el WAD de prefabs exportado) sustituía al anterior como recurso de texturas. Ahora se suman.
  - Prueba en Chrome, sin recursos del validador: se abre `bloom.pk3` y luego un WAD de 37 prefabs.
  - Recursos: `bloom.pk3, bloom3d.wad`. Un prefab en 3D muestra 11 de 11 texturas.
- **Proyecto `.pfproj`** (JSON): la colección se guarda y se vuelve a abrir idéntica (37 prefabs: UDMF, avisos y notas iguales; siguiente número 38). El indicador de cambios sin guardar se activa al añadir, editar o quitar.
- **No probado:** el diálogo «Guardar como» de Chrome (`showSaveFilePicker`), porque Chrome sin ventana no puede abrirlo. La serialización del proyecto y su apertura sí se probaron.

### Prefab Forge: reconexión con el validador (2026-12-02)

- **Origen:** el responsable vio de nuevo «no conectado». La página seguía abierta y el validador que la servía se había cerrado; antes no se reconectaba.
- **Cambios:**
  - la página reintenta cada 3 s y, al volver el validador, recarga los recursos y comprueba otra vez todos los prefabs;
  - el mensaje distingue entre `index.html` abierto directamente y validador cerrado.
- **Prueba en Chrome** (puerto 8772), con una pieza de BLM01:
  - «VÁLIDO»;
  - con el validador cerrado por tiempo, «no responde… se reconecta sola»;
  - al arrancar otro validador, «conectado de nuevo» y otra vez «VÁLIDO», sin recargar la página.

### Prefab Forge: validador integrado en WebAssembly (2026-12-02)

- **Autorización:** el responsable autorizó instalar Emscripten. Está en `C:\Users\angon\emsdk`, fuera del repositorio; la versión es la última de emsdk de esa fecha.
- **Código compartido:**
  - `CheckJson` pasó a `src/procedural/prefab/prefab_check.cpp`, compartido por `uzb_prefab serve`, el nuevo `uzb_prefab json` y la entrada WebAssembly `uzb_check` (`prefab_wasm.cpp`);
  - `src/procedural/tests/build_prefab_wasm.py` compila (`-O2`, `SINGLE_FILE`) y lo incrusta en `prefabforge/index.html` (343 KB);
  - `prefab_tests` sigue pasando.
- **Paridad:** 348 prefabs (24 del ejemplo genérico, 270 recortes de BlooM, 37 extracciones de 3D floors, 12 pendientes, ejemplos y sintéticos). Veredicto JSON del módulo WebAssembly en Node frente a `uzb_prefab json`: **348/348 idénticos byte a byte**; 1,2 ms por prefab.
- **Chrome con la página abierta como archivo (`file://`)**, sin servidor:
  - validador listo en 166 ms;
  - pieza de BLM01 con ACS: rechazada con 3 errores y «VÁLIDO» tras el botón;
  - texturas desde archivos, 28/28; el IWAD se lee primero aunque se eligió el segundo;
  - contexto seguro, File System Access e IndexedDB disponibles;
  - sin errores de consola.
- **No probado:** el selector nativo de archivos y el recordatorio entre sesiones, porque Chrome sin ventana no puede mostrar el selector. El almacenamiento en IndexedDB sí se probó.

### Prefab Forge: conectores aislados (2026-12-02)

- **Origen:** pieza de BLM01 del responsable rechazada con 12 errores `Unreachable`: el conector de la línea 117 no se alcanzaba desde los demás. Además, `UnreachableArea` (25 % del suelo).
- **`CheckJson`** devuelve también `reach`: los conectores que se alcanzan desde cada conector, con `ExploreFrom` como `MakePrefab`.
  - Paridad del WebAssembly con el nativo, repetida: 348/348 idénticos.
- **Botón «Desmarcar conectores aislados»:** se queda con la clase más grande de conectores mutuamente alcanzables y marca en rojo los demás.
  - Un primer intento, basado solo en los mensajes, desmarcaba de uno en uno sin resolver la pieza: el validador solo compara con el primer conector. Se sustituyó.
- **Prueba en Chrome (`file://`)** con la pieza BlooM MAP16: «RECHAZADO, 12 errores» pasa a «VÁLIDO» en un clic (desmarca las líneas 0, 36, 37 y 38; quedan 9 conectores).
  - Repetida la prueba de ACS y texturas: sin cambios, sin errores de consola.

### Prefab Forge: elección automática de conectores (2026-12-02)

- **Origen:** la pieza del responsable quedó «VÁLIDA» pero con «0 % del suelo». Sus conectores daban a franjas finas (las de BlooM para la hiedra y los marcos) que se comunican entre sí y no con la sala. El botón de conectores aislados elegía el grupo con más conectores, no el que lleva a más suelo.
- **`CheckJson`** devuelve `area`: el % del suelo alcanzado desde cada conector, con la fórmula de `UnreachableArea`.
  - Paridad WebAssembly/nativo repetida: 349/349 idénticos.
- **Puntuación de un grupo:** suelo alcanzado × (1 + 0,15 × (conectores − 1), con un máximo de 4). La usan el botón nuevo «Elegir conectores automáticamente» (marca todos los candidatos, consulta al validador y aplica el mejor grupo) y el de conectores aislados.
  - El editor muestra el % de cada conector.
  - La línea morada se dibuja también con el aviso `UnreachableArea`.
- **Prueba en Chrome (`file://`):** pieza de BLM01 de 459 sectores alrededor de la pirámide, con ACS quitado.
  - Antes: rechazada, 8 conectores, 0 % del suelo.
  - El botón tarda 137 ms y deja 14 conectores que se alcanzan entre sí: «VÁLIDO» con el 17 % del suelo y el aviso de poco suelo (la selección de prueba es arbitraria).
  - Sin errores de consola.

### Prefab Forge: conectores con clic en el mapa (2026-12-02)

- **Petición del responsable:** quitar la lista de líneas del editor y elegir los conectores en el mapa.
- **Cómo funciona:**
  - candidatas en gris discontinuo, abiertos en cian y puertas en naranja;
  - el clic cicla pared → abierto → puerta → pared;
  - al pasar el ratón, una etiqueta muestra el estado y el % de suelo.
- **Prueba en Chrome (`file://`) con eventos reales de ratón** (DevTools `Input.dispatchMouseEvent`), con la pieza MAP16:
  - el editor no tiene botones de línea;
  - la etiqueta dice «Línea 0: abierto · lleva al 54.8 % del suelo»;
  - los clics dan puerta → pared → abierto → puerta, y el validador se actualiza;
  - con una marca elegida, el clic no cambia el conector;
  - sin errores de consola.

### Prefab Forge: por qué una pared no puede ser conector (2026-12-02)

- **Cambio:** al pasar el ratón por cualquier línea de un prefab, la etiqueta dice si puede cambiar o por qué no; el clic en una que no puede lo repite en la barra de estado. Las reglas son las de `connOK` y el validador.
- **Prueba en Chrome** con una zona de BLM01 alrededor de la pirámide (1.019 líneas, 49 candidatas):
  - el resto se reparte en 639 líneas interiores, unas 250 de menos de 64 unidades, 104 sin 72 de altura libre, 89 delante de fosos mortales, 36 con especial y 33 con otra línea a menos de 32 unidades por fuera;
  - etiqueta y estado: «Línea 5: no puede ser conector — mide 8 unidades (mínimo 64)»;
  - sin errores de consola.

### Pasarelas sobre abismos mortales (2026-12-02)

- **Origen:** el responsable vio que una salida de la sala de rejilla de BLM01 se rechazaba como «foso mortal» aunque en el mapa da paso. En BLM01, 189 de los 214 sectores mortales tienen encima un 3D floor sólido: pasarelas `FLOOR3_3` sobre un abismo con suelo `F_SKY1` a −216.
- **Causa:** el modelo de navegación trataba como infranqueable todo el sector mortal. En el motor, `P_ActorInSpecialSector` (`src/playsim/p_spec.cpp`) solo aplica el daño sobre `LowestFloorAt`, y `Damage_InstantDeath` no daña en el aire.
- **Corrección:**
  - `prefab_geom.cpp`: solo es mortal el espacio sobre el suelo propio del sector, y el jugador se apoya en el primer espacio sobre un 3D floor sólido;
  - `prefab.cpp`: el conector se acepta si tiene pasarela y se une a su altura;
  - Prefab Forge (`standFloor`) aplica la misma regla.
- **Pruebas nuevas en `prefab_tests`:**
  - un abismo sin pasarela corta el camino;
  - con pasarela se cruza;
  - un conector ante el abismo se rechaza sin pasarela y con ella se apoya a su altura (0).
  - Todas pasan.
- **Paridad WebAssembly/nativo:** 349/349.
- **Prueba masiva** (1.024 semillas × 7 mapas, dos veces): mismos resultados que antes en ambos conjuntos.
  - Ejemplo: 7.168 verificados, 99,94 % al primer intento.
  - BlooM recortado: 7.168 verificados, 89,3 %, 878 rechazos «too few rooms».
  - Deterministas.
  - Informes: `build-phase15/mass-sample-walkway.md` y `mass-bloom-walkway.md`. Los tiempos medios, 2,0 y 13,6 ms, se midieron con la máquina ocupada por una compilación.
- **Pieza de BLM01 alrededor de la pirámide** (Chrome): el mejor grupo de conectores pasa del 17,8 % al 33,5 % del suelo (19 conectores, «VÁLIDO»).
- **Motor** recompilado e instalado en `build-runtime-phase1.5`.

### Prefab Forge: unir trozos de una pared recta (2026-12-02)

- **Origen:** en la sala de rejilla de BLM01, la pared oeste estaba partida en dos trozos rectos; uno medía 63 unidades y no podía ser conector.
- **Cambio:** `wallChain` encuentra la pared recta entera (trozos de una cara, mismo sector, sin especial, colineales, con vértices de grado 2) y `mergeWall` la une en una línea y la marca como conector. Antes comprueba en una copia que la línea unida cumple `connOK`; los vértices y sidedefs se renumeran.
- **Prueba en Node**, con una pieza de BLM01 de 459 sectores: 8 trozos cortos se pueden unir en paredes válidas.
  - Al unir las líneas 194 y 193 (184 unidades) quedan 1.631 líneas, 1.206 vértices y 2.864 sidedefs (uno menos de cada).
  - `uzb_prefab json` acepta la línea unida como conector, sin `BadGeometry`.
- **Prueba en Chrome con ratón:** la etiqueta ofrece unir («2 líneas, 184 unidades»), el clic las une y queda el aviso con los números; sin errores de consola.

### Agacharse, fosos sin pasarela, 3D floors Vavoom, partir paredes y quitar especiales (2026-12-02)

- **Decisiones del responsable:**
  - techo bajo en un conector: aviso, no bloqueo (en BlooM el jugador se agacha);
  - foso mortal sin pasarela: aviso, decide el autor;
  - herramientas para partir paredes largas y quitar especiales.
- **Motor** (`prefab_geom`, `prefab`, `prefab_assembler`, `proc_campaign`):
  - altura de paso de 28 (`crouchfactor` mínimo 0,5 de 56, según `p_user.cpp`/`player.zs`) o de 56 con `PROCINFO crouch = 0`;
  - conectores: aviso `LowConnector` por debajo de 72 y error por debajo de la altura de paso; aviso `DeadlyConnector` ante un sector mortal sin pasarela;
  - 3D floors Vavoom (tipo 0, sólidos con los planos invertidos, `MapLoader::Set3DFloor`) cuentan como sólidos; el tipo 4 (parche de dibujo) no.
- **Pruebas:** `prefab_tests` actualizado (conector de 64 y de 40 con aviso; 40 sin agacharse y 20 con error; foso sin pasarela con aviso) y pasa.
  - Paridad WebAssembly/nativo: 350/350.
- **Prueba masiva** (1.024 × 7, dos veces): ejemplo, 7.168 verificados y 99,94 % al primer intento; BlooM recortado, 7.168 verificados, 89,3 % y 878 rechazos «too few rooms». Deterministas. Informes en `build-phase15/mass-*-crouch.md`.
- **Prueba de humo del motor**, con el runtime 1.5 actualizado: sample, load, bloom, vanilla y classic, todos OK.
- **Prefab Forge:**
  - **Partir:** una sala de prueba de 1.024 × 512, partida por el centro y cerca de la esquina. Conector de 128 (448–576 y 896–1.024), desplazamientos de textura continuos, válida según `uzb_prefab json`.
  - **Quitar especial:** BLM01 tiene 42 paredes donde se ofrece; nunca en las 39 `Sector_Set3DFloor` ni en las 42 `Line_Horizon`.
  - **Chrome con ratón:** etiqueta y clic de partir; confirmación al quitar `Exit_Normal` («es la SALIDA de esta sala»); veredicto «VÁLIDO»; sin errores de consola.

### Conectores elegidos por el autor (2026-12-02)

- **Decisión del responsable:** «quiero elegir yo el conector y que sea así».
- **Validador (`prefab.cpp`):** solo son error una línea interior, una línea sin sector o un `user_conn` erróneo. Son avisos `NarrowConnector`, `WideConnector`, `ConnectorSpecial`, `CrowdedConnector`, `LowConnector` y `DeadlyConnector`. Los conectores de menos de 32 de ancho, o por los que no cabe nadie, quedan marcados pero no se usan.
- **Ensamblador:** une conectores desde 32 unidades y quita el especial del trozo que se abre.
- **Pruebas:** `prefab_tests` actualizado (32 con aviso; 16 marcado sin usar; conector con especial con aviso; techo bajo sin uso) y pasa.
  - Paridad WebAssembly/nativo: 351/351.
- **Prueba masiva**, sin cambios: ejemplo, 7.168 verificados y 99,94 %; BlooM recortado, 7.168 verificados y 89,3 %; deterministas.
- **Prueba de humo del motor:** los cinco escenarios OK.
- **Prefab Forge en Chrome con ratón:**
  - clic en una pared de 1.024: conector con aviso «muy ancho»;
  - Ctrl+clic en otra: partida, con un conector de 128;
  - clic en la pared de salida: conector con aviso del especial;
  - Ctrl+clic en ella: confirmación («Exit_Normal: salida del nivel», «es la SALIDA de esta sala») y especial quitado;
  - veredicto «VÁLIDO» con aviso;
  - sin errores de consola.

### Prefab Forge: especiales que actúan fuera de la pieza (2026-12-02)

- **Origen:** al exportar, el responsable no podía corregir el error de MAP05: la línea 146 tiene `Ceiling_RaiseByValue` (41) sobre la etiqueta 34, de fuera de la pieza. Es una línea interior, y Ctrl+clic solo actuaba en paredes exteriores.
- **Cambios:**
  - botón en VALIDACIÓN que quita los especiales con referencias fuera de la pieza;
  - Ctrl+clic quita también especiales de líneas interiores (salvo los estructurales);
  - «Exportar WAD» pregunta en lugar de bloquear cuando hay errores.
- **Prueba en Chrome con el proyecto del responsable** (`blm01.pfproj`, solo lectura):
  - MAP05 muestra el botón «(1: líneas 146)» y la etiqueta de la línea ofrece quitar «41 (Ceiling_RaiseByValue: mueve el techo)»;
  - al pulsar, «VALIDADOR DE UZBLOOM: VÁLIDO»;
  - exportar pregunta por MAP04;
  - sin errores de consola.

### Prefab Forge: quitar sectores de una pieza y deshacer (2026-12-02)

- **Petición del responsable:** quitar sectores de una pieza ya añadida con la tecla Supr.
- **Cómo funciona:**
  - la pieza se vuelve a recortar de sí misma con `extract` sin los sectores elegidos (bordes nuevos, cosas fuera, sectores de control conservados);
  - la ficha se conserva;
  - Ctrl+Z deshace los cambios de la pieza (pila de 30);
  - el clic en un sector de la pieza (no en una pared) lo selecciona.
- **Prueba en Chrome** con el proyecto del responsable (solo lectura), pieza MAP04:
  - clic y Mayús+clic seleccionan los sectores 76 y 144;
  - Supr pasa de 166 sectores y 618 líneas a 164 y 615, y el validador recalcula (14 → 10 errores);
  - Ctrl+Z vuelve a 166 y 618;
  - sin errores de consola.

### Partida procedural: muerte y generación tras las estadísticas (2026-12-02)

- **Ejecutable:** `build-runtime-phase1.5/uzbloom.exe`, recompilado desde `build-bloom-phase124a` (RelWithDebInfo, objetivo `zdoom`).
- **Recursos:** `Doom2.wad`, `bloom.pk3` y `prueba-mis-prefabs.pk3`, con `-procgame 1 -seed 777 -skill 3`.
- **Con estadísticas** (guion: `changemap +`, espera, capturas):
  - aparece la pantalla «LEVEL STATS» de BlooM 1;
  - «generating PE1M2» no aparece en la consola: el mapa ya no se genera al salir.
  - **Límite:** esa pantalla solo avanza con una tecla real (`OnEvent`), y `wi_autoadvance` no actúa en ella; con la ventana oculta, la prueba no puede avanzar.
- **Sin estadísticas** (copia del PK3 con `intermission = false`):
  - «generating PE1M2» aparece después de la salida;
  - se crea `auto01.zds`;
  - `kill` + `+use` reaparece en (-3944, 3208, 200) sin un segundo «generating PE1M2».
- **Pruebas del motor:**
  - `smoke_prefab_assembler.ps1`: sample, load, bloom, vanilla y classic OK (load: un proceso nuevo reconstruye el mismo mapa; misma posición);
  - `smoke_uzbloom_campaign.ps1 -RuntimeDirectory build-runtime-phase1.5 -OutputDirectory build-runtime-phase1.5/smoke-campaign`: menu, default, episode, load, hub, classic y back-to-classic OK.

### Cielo que se mueve y piezas de cielo (2026-12-02)

- **Velocidad del cielo.** Paquete de comprobación con un `EventHandler` que imprime `Level.skyspeed1`:
  - mapa procedural con `skyspeed = 0.05`: 0.001750;
  - BLM01 original de BlooM: 0.001750.
- **`prefab_tests.exe`** (Release, `build-phase15-tests`): pasa, con la nueva `TestSkybox`, que comprueba:
  - una pieza válida; error sin `SkyViewpoint` y error con conector;
  - colocación en un mapa verificado, a 1024 unidades o más al este;
  - cámara con tid 0; se quitan monstruos y se conserva la decoración;
  - `skybox = 0` deja el mapa idéntico al de un catálogo sin cielos.
- **Prefab Forge en Chrome sin ventana** (`cdp21.js`):
  - el skybox de BLM05 (sectores unidos a su `SkyViewpoint`: 397 de 2416) se recorta como pieza;
  - el tipo «cielo (skybox)» la deja sin conectores y con su cámara;
  - el validador integrado da «VÁLIDO» (2 sectores de control);
  - el clic en una pared no crea conector;
  - sin errores de consola.
- **Mismo veredicto en el validador integrado y en el nativo:** 300 piezas idénticas (muestra, recorte de BlooM, `prefabs.wad` del responsable y la pieza de cielo).
- **Prueba masiva** (`uzb_prefab mass`, 128 semillas × 3 mapas) con las 5 piezas del responsable más el cielo de BLM05: 384/384 verificados.
- **Motor:**
  - con el paquete de prueba más el cielo: «6 usable», informe «skybox SKY01», mapa con las mismas salas que sin el cielo, cámara de cielo con tid 0 en (3252, -1848, 24);
  - con la muestra más el cielo (semilla 4242): el patio con cielo muestra las nubes rojas del skybox de BLM05 en lugar del cielo de Doom II.
- **Prueba rápida del juego** (`smoke_prefab_assembler.ps1`): 5/5 OK.
- **Límite:** en las 5 piezas del responsable, los sectores con cielo están inundados de líquido verde. No hubo una captura limpia del cielo en ellas.

### Saltos (2026-12-02)

- **`prefab_tests.exe`:** pasa, con la nueva `TestJump`:
  - 24 sin salto; 32 cortado sin salto y válido con 32;
  - 40 cortado con 32; 48 válido con 48; 56 cortado con 48;
  - sin salto bajo un techo bajo;
  - opción leída, error con -1, valor por defecto 32.
- **MAP07 del responsable** (`uzb_prefab check --jump`): 0 → 4 errores `Unreachable`; 32 y 48 → válido (aviso `UnreachableArea` del 17 %: casi todo el suelo es el foso mortal).
- **Mismo veredicto en el validador integrado y en el nativo** (salto 32): 301 piezas idénticas, incluida MAP07.
- **Chrome sin ventana** (`cdp22.js`, copia de `blm01.pfproj`):
  - el selector muestra «Salto: no | Salto: 32 (Doom) | Salto: 48 (BlooM)», con 48 por defecto;
  - MAP07: «VÁLIDO» con 48 y con 32, «RECHAZADO, 4 errores» sin salto;
  - las 8 piezas, válidas;
  - sin errores de consola.
- **Prueba masiva** con las 8 piezas del proyecto y `jump = 48`: 384/384 verificados, 99,2 % al primer intento.
- **Motor:** «8 prefabs, 8 usable»; PE1M1 de 2257 sectores.
- **Prueba rápida del juego** (`smoke_prefab_assembler.ps1`): 5/5 OK.

### Paredes marcadas seguidas (2026-12-03)

- **`prefab_tests.exe`**, `TestRowConnector`:
  - dos trozos marcados de una pared partida por dos sectores (uno abierto, otro puerta) son un conector de 256, de dos trozos y puerta;
  - con 20 semillas, todos los mapas verificados, y la junta abre los dos trozos (3 o más líneas de puerta de dos caras).
- **Chrome sin ventana, con clics reales del ratón** (`cdp25.js`):
  - el clic en un trozo lo marca;
  - el clic en el trozo vecino marca los dos;
  - otro clic los pone los dos como puerta y otro los deja los dos como pared;
  - la etiqueta: «un solo conector de 2 trozos seguidos (384 unidades)»;
  - validador integrado: `groups [[6,3]]`, válido;
  - Ctrl+clic real explica por qué no se unen;
  - sin errores de consola.
- **Mismo veredicto en el validador integrado y en el nativo:** idéntico en todas las colecciones de prueba y en `prefabs.wad`.
- **Prueba masiva** con el PROCINFO de `bloom.pk3` (64 × 7): 448/448 verificados, 87,7 % al primer intento.
- **Motor:**
  - `smoke_prefab_assembler.ps1`: 5/5 OK;
  - solo `bloom.pk3`, semilla 777: «8 prefabs, 8 usable», PE1M1 de 2549 sectores;
  - BLM01 carga.

### Prefab Forge 0.7: interfaz Forge y editor, etapa 1 (2026-12-03)

- **Comandos** (scripts en el directorio temporal de la sesión, `scratchpad/forge`; Chrome sin ventana, SwiftShader para la 3D):
  - `node cdp33.js chrome.exe ed1/out prefabforge/index.html ed1/blm01.pfproj ed1/tex` sobre una copia de `blm01.pfproj`, con `DOOM2.WAD` como recurso de texturas;
  - `node cdp34.js chrome.exe ed2 prefabforge/index.html synthetic2.wad`, con eventos reales de ratón y teclado.
- **Resultado:** 53 comprobaciones correctas y ninguna fallida, sin errores de consola. En detalle:
  - **Interfaz:** iconos; manual con F1, Esc y clic fuera; cambio de idioma a inglés; acordeón; consola plegable.
  - **Propiedades:** las 33 líneas STARTAN3 de MAP01 pasan a BROWN1 y pierden `user_cut`. Ctrl+Z lo devuelve todo igual.
  - **Varios sectores:** luz 200 en todos, y los demás campos distintos no se tocan.
  - **Textura de suelo** desde el panel Selección.
  - **Borrar cosas:** la marca 32740 se conserva.
  - **Reemplazo en todas las piezas:** al deshacer, la colección vuelve a quedar idéntica.
  - **«Texturizar bordes de corte»:** de 33 a 28 bordes de corte en MAP01, los conectores intactos, y el proyecto guardado conserva las marcas.
  - **3D:** se elige suelo (sector 0) y pared (línea 178, cara 299, parte media); RePág sube 8, las flechas desplazan la textura y Ctrl+V pega.
  - **Navegador de texturas:** miniaturas de `DOOM2.WAD`.
  - **Con ratón y teclado reales:**
    - abrir un WAD;
    - recortar una pieza y añadirla;
    - un clic en un conector lo pasa de abierto a puerta;
    - teclas L, S, T y P; clic, Mayús+clic y rectángulo;
    - doble clic abre las propiedades y reconoce la acción `Door_Open` (11);
    - Intro aplica, Ctrl+Z deshace y Esc quita la selección.
- **Límites:**
  - no lo ha probado aún el responsable;
  - `test_bloom` y `test_slopes` no se han ejecutado;
  - el motor no ha cargado ninguna pieza editada con esta versión;
  - los modos de vértices y cosas solo seleccionan y editan propiedades: no hay dibujo ni movimiento de geometría (etapas siguientes).

### Prefab Forge 0.8: geometría (2026-12-04)

- **Comandos:** scripts en `scratchpad/forge` del directorio temporal de la sesión, copiados en `build-phase16/copias/forge-fuentes`. Chrome 64 bits sin ventana.
  - `cdp33.js` y `cdp34.js` (las de la 0.7): 53 correctas.
  - `node cdp35.js chrome.exe ed3 prefabforge/index.html`, con eventos reales de ratón y teclado sobre una sala de 512 × 512: 38 correctas.
    - Rectángulo dentro de la sala: sector nuevo con las propiedades del de fuera y 4 líneas de dos caras.
    - Línea de pared a pared: la sala se parte.
    - Rectángulo fuera pegado a la pared: sector nuevo copiado del vecino sin etiqueta; el tramo común pasa a dos caras.
    - Vértice arrastrado a la rejilla (800, 288).
    - Sector movido 64 unidades.
    - Dos salas separadas, una arrastrada contra la otra: 2 vértices unidos y la pared común de dos caras.
    - Borrar esa pared: los dos sectores se unen.
    - `Insert` sobre una pared, y botón insertar más clic: el vértice la parte; `Supr` la vuelve a unir.
    - Borrar un sector (6 paredes menos) y deshacer con `Ctrl+Z` en el mapa de origen.
    - Cosa añadida y arrastrada a 128, 448.
    - Rejilla con `]` y `[`.
    - `Esc` con el cursor en un campo de las propiedades las cierra. Con el navegador de texturas abierto encima, el primer `Esc` cierra solo el navegador y el segundo la ventana; el foco vuelve al mapa.
    - `Q` pide capturar el ratón en la misma pulsación, con la activación de usuario. Lo vuelve a pedir al cerrar las propiedades en 3D y al pulsar `W`.
    - En una pieza: el rectángulo se puede deshacer, el validador vuelve a pasar y `Ctrl+Z` la deja como estaba.
    - En todos los pasos: sectores cerrados (grado par en cada vértice), cada pared de una cara con su sector a la derecha y `twosided` coherente.
  - `node cdp36.js chrome.exe ed4 prefabforge/index.html ed1/blm01.pfproj`, sobre las 13 piezas de BLM01: 3 correctas.
    - En cada pieza: se inserta y se borra un vértice en la línea más larga, y se dibuja un rectángulo de 32 × 32 alrededor de la cosa 32740.
    - Salen tantos sectores nuevos como zonas cubre el rectángulo, contando el vacío: en MAP01 se sale de la pieza.
    - Ningún sector queda abierto.
    - El veredicto del validador no cambia: las 13 siguen válidas.
    - Tres `Ctrl+Z` devuelven el texto UDMF idéntico.
- **Resultado:** 94 comprobaciones correctas, ninguna fallida y sin errores de consola.
- **Límites:**
  - Chrome sin ventana rechaza capturar el ratón incluso tras un clic real («The root document of this element is not valid for pointer lock»), así que solo se comprueba que se pide en la pulsación de `Q`.
  - Al mover, las líneas que se cruzan sin vértice común no se parten.
  - No lo ha probado aún el responsable, y el motor no ha cargado ninguna pieza editada con esta versión.

### Prefab Forge 0.9: controles de Ultimate Doom Builder (2026-12-04)

- **Comandos:** scripts en `scratchpad/forge` del directorio temporal de la sesión, copiados en `build-phase16/copias/forge-fuentes-0.9`. Chrome 64 bits sin ventana; cada prueba con un perfil nuevo (con un perfil reutilizado, el panel guardado en `localStorage` hace fallar la comprobación del acordeón de `cdp34`).
  - `cdp33.js` (texturas): 29 correctas. `cdp34.js` (modos de edición, ajustada a los controles de UDB: `C` vacía y el clic derecho abre las propiedades): 24 correctas.
  - `cdp36.js` (las 13 piezas de BLM01): 3 correctas.
  - `node cdp37.js chrome.exe r37 prefabforge/index.html`, con eventos reales de ratón y teclado: 69 correctas. Cubre todos los controles de UDB del apartado anterior, `Esc` con ventanas apiladas, la petición de captura del ratón con `Q` y una pieza con deshacer y rehacer.
  - `node cdp38.js chrome.exe r38 prefabforge/index.html ed1/blm01.pfproj`, en cada una de las 13 piezas de BLM01: 3 correctas.
    - Pegar una copia 4096 unidades a la derecha da un sector cerrado más.
    - Mover 64 unidades y girar 90° con `E` no cambia el veredicto del validador.
    - Un cuarto de vuelta y su vuelta devuelven vértices y planos (53 planos en MAP01).
    - `Esc` en editar la selección devuelve el texto exacto.
    - Disolver un vértice insertado deja la pared entera.
    - Deshacer y rehacer devuelven el texto exacto.
  - `cdp35.js` (de la 0.8) queda sustituida por `cdp37.js`: usa las teclas `D`/`R` y el doble clic de antes.
- **Resultado:** 128 comprobaciones correctas, ninguna fallida; sin errores de consola (en `cdp34`, solo el diálogo esperado de exportar con avisos).
- **Límites:** la captura del ratón no se puede completar en Chrome sin ventana; no lo ha probado aún el responsable y el motor no ha cargado piezas editadas con esta versión.

### Prefab Forge 1.0: editor de scripts ACS (2026-12-04)

- **Compilador:**
  - `python src/procedural/tests/build_acc_wasm.py` con Emscripten de `~/emsdk` y la fuente de ACC 1.60 de `build-phase16/acc/fuente/acc-1.60`.
  - Resultado: `build-phase16/acc/web/uzb-acc.js` (228 KB, 139 funciones internas) y su copia `prefabforge/uzb-acc.js`, que `git check-ignore` confirma excluida por `.gitignore`.
- **Paridad con ACC nativo** (Node 24.19, en `scratchpad/accw`):
  - Se extraen el `SCRIPTS` y el `BEHAVIOR` de los 14 mapas de `wads/bloom.pk3` (BLM01–09, INT00, INT01, TESTMAP, TESTMAP2, TITLEMAP).
  - Cada `SCRIPTS` se compila con `build-phase16/acc/bin/acc.exe -i build-phase16/acc/bin/` y con el módulo (`run2.js`).
  - Los 14 objetos son idénticos byte a byte entre sí y con el `BEHAVIOR` original de cada mapa (de 72 a 12888 bytes).
  - También coinciden un script de prueba y la biblioteca `src/procedural/acs/uzbevents.acs` (620 bytes).
- **Navegador:** `node cdp39.js chrome.exe g39 prefabforge/index.html prefabforge/blm01.pfproj BLM01.wad BLM01.acs build-phase16/acc/web/uzb-acc.js`, con el WAD del mapa BLM01 extraído de `bloom.pk3`. Usa eventos reales de teclado y ratón: 59 correctas.
  - `F10` abre el editor con el `SCRIPTS` de BLM01; se cargan 427 funciones y 939 constantes de ACC y salen los ocho colores.
  - `F9` compila y el objeto es idéntico al `BEHAVIOR` del mapa.
  - Un punto y coma borrado con `Retroceso`: el error sale con su línea, que se marca, el cursor va a ella y un clic en el error también. `Ctrl+Z` lo deshace.
  - La lista de palabras sale sola, `Intro` elige, la pista de `Door_Open` dice «de 2 a 3 argumentos», `Esc` cierra la pista y no el editor, y `Ctrl+Espacio` completa la única opción.
  - Buscar: 16 coincidencias de `Delay`; `Intro`, `F3` y `Mayús+F3`; «Reemplazar todo» y un solo `Ctrl+Z` para deshacerlo.
  - La lista tiene los 24 scripts y funciones de BLM01 y lleva a ellos; escribir `c` no vacía la selección del mapa.
  - En un archivo nuevo: sangrado tras `{`, `}` que lo quita, `Tab` y `Mayús+Tab` en varias líneas, y el `.o` para descargar.
  - `#include` de otra pestaña, y un error en ella que lleva a su pestaña y su línea. `×` pregunta si hay cambios.
  - Pieza: el texto va a `prefabs[0].scripts`, el proyecto lo guarda y lo recupera.
  - `prefabs.wad` lleva `MAP01, TEXTMAP, BEHAVIOR, SCRIPTS, ENDMAP` y luego `MAP02, TEXTMAP, ENDMAP`…, con el `BEHAVIOR` compilado al exportar.
  - «Exportar mapa» da `BLM01, TEXTMAP, BEHAVIOR, DIALOGUE, SCRIPTS, ENDMAP` con el `BEHAVIOR` y el `SCRIPTS` originales; al cambiar el texto se recompila.
  - Inglés, `F1` encima del editor, `Esc` cierra solo el manual y `F10` cierra el editor.
  - Sin el compilador: lo dice, lo pide, compila con el elegido y el navegador lo recupera de IndexedDB.
  - Sin errores de consola. Diálogos: el de cerrar una pestaña con cambios y los avisos de exportación de las piezas, aceptados.
- **Regresión** en paralelo, con perfiles nuevos: `cdp33` 29, `cdp34` 24, `cdp36` 3, `cdp37` 69 y `cdp38` 3 correctas. En total, con `cdp39`, 187 correctas y ninguna fallida.
- **Motor:** se probó el `prefabs.wad` exportado por `cdp39` (13 piezas, la primera con scripts).
  - `build-phase15-tests/Release/uzb_prefab.exe json --jump 48` da 13 veredictos, idénticos a los del mismo WAD sin `BEHAVIOR` ni `SCRIPTS`.
  - `uzb_prefab serve --root prefabforge` sirve `uzb-acc.js` como `text/javascript`, idéntico al archivo.
- **Límites:**
  - El motor no ejecuta todavía los scripts de las piezas (FASE 1.6, parte 2).
  - No se ha probado abrir la página por `PrefabForge.bat` en un navegador con ventana, ni guardar archivos con el selector del sistema (`showSaveFilePicker`), que Chrome sin ventana no permite. La descarga sí se comprobó.
  - `F2` abre una página externa; solo se comprobó el código.
  - No lo ha probado aún el responsable.

### Prefab Forge 1.0: namespace "dsda" (2026-12-04)

- **Comando:** `node cdp40.js chrome.exe h40 prefabforge/index.html prefabs-bloom.wad`, con `prefabs/prefabs.wad` extraído de `wads/bloom.pk3`: 11 correctas.
  - Al abrirlo se aceptan sus 13 piezas y quedan todas en `"zdoom"`. Solo MAP01 anota el cambio y sale el aviso. MAP01 ya no tiene `BadNamespace` y el proyecto queda con cambios.
  - Un proyecto con una pieza en `"dsda"` se convierte al abrirlo.
  - Con `"doom"` sale el botón, que pone `"zdoom"`, y `Ctrl+Z` lo devuelve.
  - Sin errores de consola.
- **Regresión:** `cdp33` 29, `cdp34` 24, `cdp36` 3, `cdp37` 69, `cdp38` 3, `cdp39` 59 y `cdp40` 11 correctas: 198, ninguna fallida.
- **`bloom.pk3` corregido** (script `fixpk3ns.py` en `scratchpad/forge`):
  - copia en `wads/bloom.pk3.antes-namespace`;
  - el WAD dentro del PK3 es idéntico al generado;
  - `uzb_prefab json --jump 48` antes y después: MAP01 de RECHAZADA (`BadNamespace`) a válida, y MAP02–MAP13 iguales.
- **Límite:** no se ha comprobado en la partida.

### Prefab Forge 1.0: longitud de las líneas (2026-12-04)

- **Comando:** `node cdp42.js chrome.exe q42 prefabforge/index.html wads/bloom.pk3`, sobre la pieza MAP02 de la colección: 11 correctas.
  - Una línea elegida: el resumen y el panel dicen «longitud 96»; dos: «longitud total 160»; en inglés, «length 96».
  - El ratón resalta la línea y la etiqueta sale en el mapa (capturas revisadas).
  - Arrastrando un vértice con el botón derecho salen las longitudes de sus dos líneas, sin el aviso de conector del modo prefab; `Esc` devuelve el vértice y la longitud.
  - Sin errores de consola.
- **Regresión**, con perfiles nuevos: `cdp33` 29, `cdp34` 24, `cdp36` 3, `cdp37` 69, `cdp38` 3, `cdp39` 59 y `cdp40` 11 correctas. En total, con `cdp42`, 209 correctas y ninguna fallida.
  - `cdp40` se pasa ahora sobre `wads/bloom.pk3.antes-namespace` (copiado aparte): con el `bloom.pk3` ya corregido, MAP01 no tiene nada que convertir y su comprobación del aviso falla, como es de esperar.
- **Límite:** no lo ha probado aún el responsable.

### Cielo en las paredes sin textura y «Guardar en el PK3» (2026-12-04)

- **`prefab_tests.exe`** (Release, `build-phase15-tests`): pasa, con la nueva `TestSkyWalls`.
  - Catálogo con una sala de techo `F_SKY1` con un borde de corte y una pared sin textura, y otra igual de techo normal; 60 semillas.
  - 60/60 mapas verificados, 55 con la sala de cielo y 48 con la normal.
  - `Line_Horizon` solo en paredes de una cara sin textura de sectores de cielo, y el número coincide con el informe. Bajo techo normal, el borde de corte recibe textura.
- **`uzb_prefab`** con el `prefabs.wad` de `bloom.pk3` y `build-phase15/bloom-procinfo/procinfo.txt`:
  - `assemble`, semillas 1–8: entre 29 y 70 «sky walls» por mapa, todos verificados;
  - `mass --seeds 128 --maps 7`: 896/896 verificados, 96,2 % al primer intento, deterministas (896 iguales).
- **En el juego:** `uzbloom.exe` nuevo, `Doom2.wad` + `bloom.pk3`, `-procgame -seed 1`.
  - El informe dice «31 sky walls» y el mapa queda verificado.
  - Con `warp 3300 -500 200` dentro del sector de cielo 685 (suelo y techo `F_SKY1`, rodeado de bordes de corte), la captura muestra solo cielo en la dirección de sus paredes exteriores.
  - Guion y capturas en el directorio temporal de la sesión (`scratchpad/sky`).
- **Prefab Forge, cielo:** `node cdp43.js chrome.exe q43 prefabforge/index.html wads/bloom.pk3 DOOM2.WAD`: 11 correctas.
  - MAP01 de la colección: 27 sectores de cielo y 29 paredes que muestran cielo.
  - El cielo va en un lote propio (4698 vértices) y no quedan suelos ni techos con la textura `F_SKY1`.
  - `RSKY1` se carga de `DOOM2.WAD` y el programa del cielo compila; la captura desde la ventana de MAP01 muestra el cielo.
  - Una pieza sin cielo no tiene lote de cielo. Sin errores de consola.
- **Prefab Forge, «Guardar en el PK3»:** `node cdp44.js chrome.exe q44 http://127.0.0.1:8799/index.html synth.pk3 wads/bloom.pk3`, con la página servida por `uzb_prefab serve`: 14 correctas.
  - PK3 de prueba con 4 entradas, todas con descriptor de datos. El selector de carpetas se sustituye por el sistema de archivos privado del navegador.
  - Primera vez: guarda y copia el original (copia idéntica byte a byte). Segunda vez: guarda sin otra copia. Si el archivo cambió en el disco, no escribe.
  - Python: `testzip` correcto, mismas entradas en el mismo orden, y las demás con el mismo CRC, tamaños, compresión, fecha e indicadores. El WAD nuevo lleva los cambios de cada guardado.
  - `bloom.pk3` real (370 MB), sin acceso a carpetas: se descarga completo. Abrir, 1,8 s; preparar y descargar, 11,0 s.
  - Las 25607 entradas restantes son iguales. `uzb_prefab json --jump 48` da los mismos veredictos a las 13 piezas del `prefabs.wad` escrito que a las del original.
- **Regresión**, con perfiles nuevos: `cdp33` 29, `cdp34` 24, `cdp36` 3, `cdp37` 69, `cdp38` 3, `cdp39` 59, `cdp40` 11, `cdp42` 11 y `cdp43` 11 correctas. Con `cdp44`, 234 correctas y ninguna fallida.
- **Límites:**
  - no se ha probado el selector de carpetas real de Chrome ni sobrescribir el `bloom.pk3` de `wads/`;
  - la partida se comprobó con una captura, no jugando;
  - no lo ha probado aún el responsable.

### Prefab Forge: copiar y pegar propiedades y «Crear sector» (2026-12-04)

- **Comando:** `node cdp45.js chrome.exe r_q45 prefabforge/index.html wads/bloom.pk3`, sobre la pieza MAP01 de la colección, con eventos reales de teclado y ratón: 41 correctas.
- **2D:**
  - `Ctrl+Mayús+C` y `Ctrl+Alt+V` en sectores (todos los campos iguales), y se deshacen con `Ctrl+Z`;
  - `Ctrl+Mayús+V` con solo «Textura del suelo» marcada: cambia la textura y no la altura ni la luz, y la elección se recuerda;
  - líneas: acción, argumento, indicador, comentario y texturas del lado pegados; vértices, lados, sector del lado y `user_conn` intactos;
  - cosas: tipo y ángulo pegados, posición intacta, y la cosa `32740` no cambia;
  - vértices: `zfloor` pegado, posición intacta.
- **3D:**
  - con la cámara colocada ante dos paredes y sobre dos suelos, `surfPick` da la superficie esperada;
  - `Ctrl+C`/`Ctrl+V` de textura;
  - `Mayús+C`/`Mayús+V`: la pared de destino queda en el mismo desplazamiento total, 8 y −4, aunque tenga su propio `offsetx`; en suelos, desplazamiento 16, 8 y giro 45;
  - propiedades de suelo (sector entero) y de pared (indicador de la línea y luz del lado; el sector del lado no cambia);
  - el relleno de suelos coincide con un recorrido hecho aparte (23 sectores);
  - el botón central está enganchado; no se pulsa de verdad, porque sin ventana no se captura el ratón.
- **«Crear sector»:**
  - un cuadrado cerrado cuyos lados daban al sector 0 pasa a ser un sector nuevo con 4 lados;
  - un cuadrado con una isla: el anillo es un sector con 8 lados y el sector viejo desaparece; `Ctrl+Z` y `Ctrl+Y` lo deshacen y rehacen;
  - el botón derecho abre las propiedades; `Esc` no crea el sector e `Intro` lo deja;
  - fuera de toda área no se crea nada, y `Esc` sale del modo;
  - la geometría queda coherente. Sin errores de consola.
- **Regresión**, con perfiles nuevos: `cdp33` 29, `cdp34` 24, `cdp36` 3, `cdp37` 69, `cdp38` 3, `cdp39` 59, `cdp40` 11, `cdp42` 11 y `cdp43` 11 correctas, y `cdp44` 11 en el navegador (las comprobaciones con Python del PK3 escrito no se repitieron). Con `cdp45`, 272 correctas y ninguna fallida. `cdp37` se repitió tras ampliar el manual: 69 correctas.
- **Límites:**
  - el botón central de la vista 3D y el selector de grupos se probaron sin captura real del ratón;
  - no lo ha probado aún el responsable.

### Prefab Forge: la colección al abrir un PK3 (2026-12-04)

- **Comando:** `node cdp47.js chrome.exe r_r47 prefabforge/index.html wads/bloom.pk3`: 7 correctas.
  - tras abrir, el panel 2 está abierto, sin pieza activa, y su lista muestra «—»;
  - elegir MAP13 (la que antes se mostraba sin estar abierta) la abre, y también MAP01;
  - al volver a un mapa de origen, la lista vuelve a «—»; sin errores de consola.
- **Comprobación previa** con clics reales: en una pieza, un clic en una pared exterior la marca como conector abierto; en el mapa de origen, el mismo clic elige el sector, como está previsto.
- **Regresión**, con perfiles nuevos: `cdp33` 29, `cdp34` 24 (con el paso del acordeón ajustado; sin ajustar fallaba ese paso, como se esperaba), `cdp36` 3, `cdp37` 69, `cdp38` 3, `cdp39` 59, `cdp40` 11, `cdp42` 11, `cdp43` 11, `cdp44` 11 y `cdp45` 41 correctas. Con `cdp47`, 279 correctas y ninguna fallida.

### Prefab Forge: rejilla como TrenchBroom (2026-12-04)

- **Comando:** `node cdp48.js chrome.exe r_g48 prefabforge/index.html wads/bloom.pk3`, sobre la pieza MAP01, con pulsaciones reales: 21 correctas.
- **Teclas:**
  - `1` a `9` dan 1, 2, 4 … 256, la lista del visor lo sigue y el tamaño se guarda; `6` del teclado numérico da 32;
  - `0` oculta la rejilla (lista tachada, aviso, se guarda) y otra vez la muestra; con ella oculta, `5` la muestra y elige 16;
  - con la rejilla oculta, la etiqueta del mapa dice «rejilla 32 (oculta)», y sigue a las teclas sin mover el ratón;
  - `Ctrl+3`, escribir `2` en un campo de texto y `1`/`0` en la vista 3D no cambian la rejilla;
  - tras recargar la página sigue oculta y con 16.
- **Dibujo:**
  - con 32: una pasada de líneas cada 32 (sin las de 64) y otra cada 64;
  - en píxeles: eje X rojo, eje Y verde, la línea de 64 más opaca que la de 32 y nada entre líneas;
  - oculta: ninguna línea de rejilla y los ejes sí; los puntos se siguen pegando (37 → 32);
  - de lejos (zoom 5 %), ninguna línea a menos de 4 píxeles.
- **Regresión**, con perfiles nuevos: `cdp33` 29, `cdp34` 24, `cdp36` 3, `cdp37` 69, `cdp38` 3, `cdp39` 59, `cdp40` 11, `cdp42` 11, `cdp44` 11 (en el navegador), `cdp45` 41, `cdp47` 7 y `cdp48` 21 correctas.
- **`cdp43`:**
  - con el `bloom.pk3` actual, 10 correctas y 1 fallida («cámara en la ventana»), también con la página anterior a este cambio;
  - con la copia del PK3 anterior al guardado del responsable, 11 correctas.

  La prueba depende de la geometría antigua de MAP01; la regresión usa ahora esa copia. En total, 300 correctas y ninguna fallida.
- **Límites:** no lo ha probado aún el responsable.

### Prefab Forge: texturas en el mapa 2D (2026-12-04)

- **Comando:** `node cdp49.js chrome.exe r_t49 prefabforge/index.html wads/bloom.pk3 wads/Doom2.wad`, sobre las piezas de `bloom.pk3`: 15 correctas.
- **Comprobaciones píxel a píxel** (60 puntos al azar dentro de sectores, sin líneas ni cosas cerca):
  - «Luz»: el gris de cada punto corresponde a la luz de su sector;
  - «Suelos» y «Techos»: cada punto tiene el texel que da la fórmula de la vista 3D, oscurecido por la luz, con una diferencia de 3 como máximo (48 de 48 puntos);
  - un sector con giro 37, escala 1,5 × 0,75, desplazamiento 13, −7 y luz del suelo −40: 255 puntos iguales a la fórmula;
  - una textura que no existe toma el color de reserva de la vista 3D;
  - «Líneas»: los 60 puntos vuelven a quedar vacíos.
- **Otras comprobaciones:**
  - las áreas no se rehacen entre dos dibujos y sí al mover un vértice;
  - la pieza más grande (MAP06, 1580 sectores) se dibuja en «Suelos» en 14–33 ms;
  - en inglés las opciones se traducen y, tras recargar, se conserva la vista;
  - sin errores de consola.
- **Recursos:** el propio `bloom.pk3` ya da las texturas; `Doom2.wad` se añade además.
- **Regresión**, con perfiles nuevos: `cdp33` 29, `cdp34` 24, `cdp36` 3, `cdp37` 69, `cdp38` 3, `cdp39` 59, `cdp40` 11, `cdp42` 11, `cdp43` 11 (con la copia del PK3 anterior), `cdp44` 11, `cdp45` 41, `cdp47` 7, `cdp48` 21 y `cdp49` 15: 315 correctas y ninguna fallida.
- **Límites:** no lo ha probado aún el responsable.

### Grupos de conectores y portales entre ellos (2026-12-04)

- **`prefab_tests.exe`** (Release, `build-phase15-tests`): pasa («prefab tests passed»).
  - Pruebas antiguas ajustadas al aviso nuevo: la cornisa de 64 es válida con 2 grupos y `ConnectorGroups`; el ascensor da 1 grupo y el foso 2; en `TestJump` «se sube» significa válido y con un solo grupo.
  - `TestPortalNavigation` (nueva): dos salas unidas por una pareja de portales. El interactivo se cruza en los dos sentidos. No se cruzan el que no tiene sector detrás ni el visual. Se respetan la altura y el teletransporte alineado al suelo.
  - `TestPortals` (nueva), con una pieza partida en dos grupos (1 y 3 conectores):
    - 80 semillas: 80/80 mapas verificados, 75 con esa pieza, 160 portales y 29 grupos cerrados;
    - en todos, cada pareja apunta a la otra, los dos extremos se alcanzan y los sectores de detrás nunca; los números coinciden con el informe y el resultado es determinista;
    - el grupo con conector de puerta se cierra siempre (40/40, 54 cerrados);
    - el grupo 64 unidades más alto se cierra siempre (40/40, 0 portales, 106 cerrados).
  - Ensamblador general: 450/450.
- **`uzb_prefab mass`** con `build-phase15/bloom-procinfo/procinfo.txt`:
  - `prefabs.wad` actual de `bloom.pk3`, `--seeds 128 --maps 7`: 896/896 verificados, 94,98 % al primer intento, 896 iguales al repetirlos. 0 portales y 0 grupos cerrados: ninguna pieza tiene dos grupos. Media de 43,5 ms por mapa.
  - La misma colección con la línea 52 de MAP02 marcada (grupos 30, 31 | 52), `--seeds 64 --maps 7`: 448/448 verificados, 448 iguales, 0 portales y 0,69 grupos cerrados por mapa. Con `UZB_PREFAB_DEBUG` se ve que el motivo es el ancho: el conector 52 no tiene pareja del mismo ancho.
  - Mod de prueba `portaltest.pk3` (cuatro piezas con texturas de Doom II, una partida en dos grupos), `--seeds 64 --maps 7`: 448/448 verificados, 448 iguales, 2,34 portales y 0,43 grupos cerrados por mapa.
- **Paridad del validador WebAssembly** con `uzb_prefab json --jump 48` (`parity.js`): 43 piezas iguales y 0 distintas.
- **En el juego:** `uzbloom.exe` nuevo, `Doom2.wad` + `portaltest.pk3`, `-procgame -seed 1` (2 portales). En el registro no hay avisos de portales del motor.
  - Con `warp` delante de cada extremo y avanzando, el jugador cruza los cuatro: línea 4 del sector 1 al 2, línea 9 del 2 al 1, línea 16 del 4 al 5 y línea 23 del 5 al 4.
  - El ángulo gira como corresponde. Las capturas de antes y después de cada cruce no muestran fallos de dibujo.
  - Guiones y capturas en el directorio temporal de la sesión (`scratchpad/portal`).
- **Prefab Forge:** `node cdp50.js chrome.exe r_c50 prefabforge/index.html prefabs-groups.wad`: 10 correctas.
  - MAP02 es válida, con `connGroups` [0,0,1] y el aviso, sin errores.
  - No hay conectores en rojo ni el botón «Desmarcar conectores aislados». La raya morada coincide con el borde del alcance.
  - El aviso sale en castellano y en inglés con su explicación. Los discos tienen el color de su grupo, dos colores distintos.
  - Una pieza de un solo grupo no lleva números. Sin errores de consola.
- **Regresión de Prefab Forge:** `regress.sh`, con perfiles nuevos y la página reconstruida con el manual nuevo: `cdp33` 29, `cdp34` 24, `cdp36` 3, `cdp37` 69, `cdp38` 3, `cdp39` 59, `cdp40` 11, `cdp42` 11, `cdp43` 11 (con la copia del PK3 anterior), `cdp44` 11, `cdp45` 41, `cdp47` 7, `cdp48` 21, `cdp49` 15 y `cdp50` 10: 325 correctas y ninguna fallida.
  - `regress.sh` arranca ahora el validador de `uzb_prefab serve` en el puerto 8799, que necesita `cdp44`, y lo cierra al acabar.
  - En una pasada anterior con la página sin el manual nuevo, con 15 navegadores a la vez, `cdp45` se quedó en 7 correctas sin ningún fallo y `cdp49` falló en 1 de 48 píxeles de suelo. Repetidas, `cdp49` dio 15 correctas dos veces seguidas y `cdp45` 41 en la pasada final. Se toman como fallos ocasionales por la carga, sin causa confirmada.
- **Límites:**
  - con el `bloom.pk3` actual no sale ningún portal (ninguna pieza tiene dos grupos);
  - los portales solo se han cruzado con el jugador, con `warp` y avanzando; no se han probado monstruos, sonido, proyectiles ni el mapa automático a través de ellos;
  - no lo ha probado aún el responsable.

### Prefab Forge: alturas con la rueda en la vista 3D y sin menú del navegador (2026-12-04)

- **`node cdp51.js chrome.exe r_w51 prefabforge/index.html bloom.pk3`** (copia fija de 13 piezas): 20 correctas. La rueda se manda con `Input.dispatchMouseEvent` (`mouseWheel`) sobre el centro de la vista 3D.
  - Sin nada elegido y con un suelo en la cruz, la rueda arriba sube 8 y el estado dice la altura. Dos veces abajo deja el suelo 8 por debajo.
  - `Mayús`+rueda cambia de 1 en 1, también como rueda lateral, que es como la manda Chrome. El techo no cambia.
  - Mirando al techo, sube el techo. `Ctrl+Z` deja suelo y techo como al principio.
  - Con dos suelos elegidos suben esos dos y no el de la cruz. `RePág` sin nada elegido sube el de la cruz.
  - Con una pared en la cruz no cambia ningún sector y el estado lo dice.
  - En un suelo inclinado (`floorplane_c` 1), el plano se mueve 8 (`floorplane_d` − 8) y `heightfloor` no cambia.
  - En el mapa 2D la rueda sigue acercando.
  - Con la ventana de propiedades abierta, el menú del navegador queda bloqueado sobre la ventana, el mapa y la página, y no en los campos de texto. Se comprueba con eventos `contextmenu`; el menú real de Chrome no se puede ver sin ventana.
  - Sin errores de consola.
- **Regresión de Prefab Forge** (`regress.sh`, con una copia fija de `bloom.pk3` de las 22:44 en lugar del `wads/bloom.pk3` que está editando el responsable): `cdp33` 29, `cdp34` 24, `cdp36` 3, `cdp37` 69, `cdp38` 3, `cdp39` 59, `cdp40` 11, `cdp42` 11, `cdp43` 11, `cdp44` 11, `cdp45` 41, `cdp47` 7, `cdp48` 21, `cdp49` 15, `cdp50` 10 y `cdp51` 20: 345 correctas y ninguna fallida.
- **Límites:** no lo ha probado aún el responsable, ni con un ratón ni con un panel táctil reales.

### Prefab Forge: propiedades en el panel, papeles automáticos y `BlockedExit` (2026-12-05)

- **`prefab_tests.exe`** (Release, `build-phase15-tests`, receta 8): pasa («prefab tests passed»).
  - `TestAuthorChoices` (nueva):
    - un conector sin usar con `CONNTEX` la conserva, y uno sin textura la toma de la pared vecina;
    - el inicio del jugador 1 es el punto de inicio (60, 70, ángulo 180), y un punto `start` del autor gana a un inicio de jugador;
    - una salida `playercross` encajonada es `BlockedExit`, y la misma con `playeruse`, o en el sitio libre (x = 60), es válida;
    - 60/60 mapas verificados, 8 conectores sin usar con su textura.
  - Portales con la receta 8: 80/80 verificados, 145 portales y 35 grupos cerrados (con la receta 7 eran 160 y 29). Con puertas, 40/40; 64 más alto, 40/40 y 0 portales.
- **`uzb_prefab check --jump 48`** sobre el `prefabs.wad` de `wads/bloom.pk3` (01:01, 11 piezas): 10 válidas; el único error es `MAP12 [BlockedExit] line 36`. Con la copia fija de 13 piezas, 12 válidas y el mismo error.
- **`uzb_prefab mass --procinfo build-phase15/bloom-procinfo/procinfo.txt --seeds 128 --maps 7`**:
  - con las 11 piezas del responsable: 896/896 verificados, 99,2 % al primer intento, 896 iguales al repetirlos;
  - con la copia fija de 13 piezas: 896/896, 96,0 % al primer intento, 896 iguales.
  - Informes en el directorio temporal de la sesión (`scratchpad/chk1205`).
- **`node cdp52.js chrome.exe r_x52 prefabforge/index.html synth52.wad`** (WAD de prueba de `mk52.py`): 44 correctas.
  - Probado: `Ctrl+D` en 3D, flechas sobre la cruz y sobre un 3D floor, botón derecho y vértices solo sobre líneas.
  - Probado: el apartado de propiedades aparece y desaparece según el modo y la selección, y los cambios se aplican y se deshacen.
  - Probado: el papel automático (salida e inicio), el error `BlockedExit` en castellano con su botón, y que el botón añade `playeruse` y deja la pieza válida.
  - Sin errores de consola.
- **Regresión de Prefab Forge** (`regress.sh`, copia fija de `bloom.pk3`): `cdp33` 29, `cdp34` 24, `cdp36` 3, `cdp37` 68, `cdp38` 3, `cdp39` 59, `cdp40` 11, `cdp42` 11, `cdp43` 11, `cdp44` 11, `cdp45` 40, `cdp47` 7, `cdp48` 21, `cdp49` 15, `cdp50` 10, `cdp51` 20 y `cdp52` 44: 387 correctas y ninguna fallida.
- **Límites:** no se ha probado en el juego la salida de MAP12 arreglada ni el inicio sobre el inicio de jugador; no lo ha probado aún el responsable.

### Comprobación tras la limpieza (2026-12-05)

- **`regress.sh`** con los archivos de prueba que quedan: 386 correctas y 1 fallida (`cdp51`, «el estado dice la altura», con 17 navegadores a la vez); `cdp51` solo, 20 correctas. Se toma como fallo ocasional por la carga, como los anteriores de `cdp45` y `cdp49`.
- **`uzbloom.exe` de `build-runtime-phase1.5`** con la orden de `Jugar-Procedural.bat` (`-procedural -seed 12345 -procdirector`) y `-norun`: termina con 1337, el código previsto.
- **Límite:** las comprobaciones de paridad con Obsidian v20 que usaban `build-phase127-reference`, `build-phase128-reference` y `build-phase129-reference` ya no se pueden repetir sin regenerar esas carpetas (véase [DEVLOG.md](DEVLOG.md)).

### Prefab Forge: altura libre del sector (2026-12-05)

- **`node cdp53.js chrome.exe r_x53 prefabforge/index.html synth52.wad`**: 15 correctas.
  - Sector de suelo 0 y techo 256: «Altura libre» 256, en el mismo grupo que las dos alturas.
  - Suelo 64 escrito: se ve 192 antes de aplicar. Con 100 en la altura libre, el techo muestra 164 y con `Intro` queda en 164 sin tocar el suelo; `Ctrl+Z` lo devuelve a 256.
  - Dos sectores de distinta altura: «varios». Con 40, cada techo queda 40 sobre su suelo, y `Ctrl+Z` deshace los dos.
  - En inglés, «Height». Sin errores de consola.
- **Regresión de Prefab Forge** (`regress.sh`, ahora con `cdp53`): con 18 navegadores a la vez, `cdp33` 29, `cdp34` 24, `cdp36` 3, `cdp37` 68, `cdp38` 3, `cdp39` 59, `cdp40` 11, `cdp42` 11, `cdp43` 11, `cdp44` 11, `cdp45` 40, `cdp47` 7, `cdp48` 21, `cdp49` 15, `cdp50` 10 y `cdp51` 20 correctas. En esa pasada `cdp52` falló en «Ctrl+Z lo deshace» y se quedó colgado, y la primera versión de `cdp53` escribía antes de que el panel se redibujara. `cdp53` espera ahora a que el cambio se aplique. Repetidas una tras otra, `cdp52` 44 y `cdp53` 15: 402 correctas y ninguna fallida. Se toma lo de `cdp52` como fallo ocasional por la carga, sin causa confirmada.
- **Límites:** en un sector inclinado (`floorplane_*`/`ceilingplane_*`) el campo usa las alturas `heightfloor` y `heightceiling`, no los planos. No lo ha probado aún el responsable.

### Prefab Forge: alineado automático de paredes (2026-12-05)

- **`node cdp54.js chrome.exe r_x54 prefabforge/index.html synth52.wad`**: 16 correctas. Usa el contorno de MAP01, seis paredes con `WALL`, que no es una textura cargada, así que no hay ajuste al ancho.
  - `Ctrl+A` desde la pared 0: desplazamientos horizontales 512, 1024, 1536, 1728 y 1856. En vertical, 5 en las ancladas al techo y 261 en la anclada al suelo (`dontpegbottom`: 256 + 5 − 0).
  - El estado lo dice y la cámara no se mueve. El pilar, con la misma textura pero sin unir, no cambia. `Ctrl+Z` lo deshace.
  - `Ctrl+Mayús+A`: solo en vertical (9, y 265).
  - Con dos paredes elegidas (la 1 y la 3), solo cambia la 1 (7 + 512 = 519), porque la 3 no está unida por paredes elegidas.
  - Con la cruz en un suelo lo explica. En el mapa 2D, `Ctrl+A` sigue eligiendo todo. Sin errores de consola.
- **`node cdp55.js chrome.exe r_x55 prefabforge/index.html bloom.pk3`** (copia fija, texturas del PK3): 7 correctas.
  - Con `XTEX0108` en BLM01 y los desplazamientos desordenados, `Ctrl+A` cambia 2 partes de pared.
  - En cada unión la textura continúa (desplazamiento anterior + largo, módulo 128) y los valores quedan dentro del ancho.
  - Capturas de antes y después en `r_x55`.
- **Regresión de Prefab Forge** (`regress.sh`, ahora con `cdp54` y `cdp55`, en tres tandas en lugar de dos para no cargar tanto el equipo): las dos primeras tandas en paralelo, `cdp33` 29, `cdp34` 24, `cdp36` 3, `cdp37` 68, `cdp38` 3, `cdp39` 59, `cdp40` 11, `cdp42` 11, `cdp43` 11, `cdp44` 11, `cdp45` 40, `cdp47` 7, `cdp48` 21 y `cdp49` 15. La tercera tanda (`cdp50` a `cdp55`) falló en paralelo: `cdp51` no llegó a abrir la vista 3D, que llevó a 12 fallos, y `cdp52` y `cdp54` se quedaron colgados durante horas, mientras el equipo estuvo en reposo. Una a una pasan: `cdp50` 10, `cdp51` 20, `cdp52` 44, `cdp53` 15, `cdp54` 16 y `cdp55` 7. En total, 425 correctas y ninguna fallida. Desde entonces `regress.sh` ejecuta esa tanda una prueba detrás de otra.
- **Límites:** no se ha comparado con el resultado de UDB sobre el mismo mapa; no lo ha probado aún el responsable.

### Fosos sin salida (receta 9) y una sola tecla para alinear (2026-12-05)

- **`prefab_tests`** (`build-phase15-tests`, Release): todas pasan.
  - Pieza nueva `LedgePit`: una sala de 512 × 256 con una repisa (suelo 0, conectores oeste y norte) sobre un foso (suelo −128, conectores norte, este y sur). Es válida con dos grupos y cinco conectores.
  - 80 semillas: 80/80 verificados, 79 con la pieza, 203 portales (147 a la misma pieza, 193 entre alturas). Quedan 26 grupos cerrados, todos la repisa cuando se entra por el foso, a la que no se llega. 0 trampas: desde cada sector al que llega el jugador se alcanza la salida (`ExploreFrom` con todas las llaves, comprobación independiente del ensamblador).
  - La misma comprobación de trampas en las piezas partidas de antes: 0.
  - Un grupo 64 unidades más alto ya no se cierra: 40/40, 84 portales (82 entre alturas).
  - Paredes marcadas en fila: con suelos a 24 de distancia, un conector; a 64, dos.
- **`uzb_prefab check`** con el `prefabs/prefabs.wad` actual del `bloom.pk3` del responsable (copia de solo lectura `scratchpad/chk1205/user1505.wad`): 15 prefabs válidos. MAP02 tiene 4 conectores en 2 grupos (líneas 23, 148 | 29, 30).
- **`uzb_prefab mass --procinfo build-phase15/bloom-procinfo/procinfo.txt --seeds 128 --maps 7`** con esa copia:
  - 896/896 verificados, 94,5 % al primer intento, máximo 3 intentos;
  - rechazos: 49 «too few rooms» y 4 «the player drops into a closed part», que son las trampas evitadas;
  - 0 grupos cerrados en los mapas finales, 0,48 portales por mapa (0,48 entre alturas, 0,27 a la misma pieza);
  - 896 iguales al repetirlos.
- **Paridad del validador** (`node parity.js uzb-validator.js uzb_prefab.exe user1505.wad fix.wad`): 28 prefabs, 28 veredictos idénticos.
- **Prefab Forge:**
  - `cdp52` ahora con `Ctrl+A` sobre un suelo: alinea los suelos y techos elegidos igual que `Ctrl+D` ([5, 7, 45, 2] en los dos), no mueve la cámara y, sin nada elegido, pide elegirlos. 47 correctas.
  - `cdp54`: con la cruz en un suelo y nada elegido, `Ctrl+A` pide elegir suelos o techos (antes pedía una pared). 16 correctas.
  - **Regresión** (`regress.sh`): `cdp33` 29, `cdp34` 24, `cdp36` 3, `cdp37` 68, `cdp38` 3, `cdp39` 59, `cdp40` 11, `cdp42` 11, `cdp43` 11, `cdp44` 11, `cdp45` 40, `cdp47` 7, `cdp48` 21, `cdp49` 15, `cdp50` 10, `cdp51` 20, `cdp52` 47, `cdp53` 15, `cdp54` 15 + 1 fallo (la expectativa antigua, corregida y repetida: 16) y `cdp55` 7. En total, 428 correctas y ninguna fallida.
- **Motor:** `zdoom` recompilado (`build-bloom-phase124a`, RelWithDebInfo) e instalado en `build-runtime-phase1.5`.
- **Prueba del responsable** (2026-12-05): con su prefab del foso en el juego, «ahora sí funciona genial».
- **También probado por el responsable** (2026-12-05): monstruos, proyectiles y sonido a través de los portales entre alturas; «funciona genial».
- **Límites:** sin prueba automática de monstruos, proyectiles ni sonido a través de los portales (solo la del responsable en el juego).

### Grupos siempre unidos dentro de su pieza (receta 10, 2026-12-05)

- **`prefab_tests`** (`build-phase15-tests`, Release): todas pasan.
  - Pieza partida (1 + 3 conectores): 80/80 verificados, 80 con la pieza, 207 portales, todos dentro de la pieza, y 0 grupos cerrados.
  - Pieza cuyo otro grupo solo tiene una puerta: no se coloca nunca (0 de 40), y los 40 mapas se verifican.
  - Grupo 64 más alto: 40/40, 96 portales, todos entre alturas, y 0 cerrados.
  - Repisa sobre foso (`LedgePit`): 80/80, 78 con la pieza, 194 portales, todos dentro de la pieza y entre alturas. 0 cerrados y 0 trampas.
- **`uzb_prefab mass --procinfo build-phase15/bloom-procinfo/procinfo.txt --seeds 128 --maps 7`**:
  - Prefabs actuales del responsable (copia `user1505.wad`, 15 prefabs):
    - 896/896 verificados, 94,6 % al primer intento y máximo 3 intentos;
    - rechazos: solo «too few rooms» (53); ninguno por trampa;
    - 0 grupos cerrados y 0,43 portales por mapa, todos dentro de la pieza y entre alturas;
    - tiempo máximo 144 ms; 896 iguales al repetirlos.
  - Copia fija (`fix.wad`): 896/896, 95,8 % al primer intento.
- **Motor:** `zdoom` recompilado e instalado en `build-runtime-phase1.5`. `uzbloom.exe -iwad wads/Doom2.wad -procedural -seed 12345 -norun` termina con 1337, el código previsto.
- **Límites:** no lo ha probado aún el responsable con la receta 10.

### Aviso de grupos que no se pueden unir (2026-12-05)

- **`prefab_tests`**: todas pasan.
  - Aviso `UnjoinableGroups` en una pieza cuyo otro grupo solo tiene una puerta y en una con un conector en cada grupo; la pieza sigue siendo válida y utilizable.
  - Sin el aviso en la pieza partida (1 + 3) ni en la repisa sobre foso.
- **`uzb_prefab check`** con un WAD de prueba de cuatro piezas (`scratchpad/unjoin-test.wad`): con un conector y una puerta, el aviso sale; con un conector en cada grupo, también. Con 1 + 3 y con 2 + 2 conectores, no sale.
  - Con los prefabs actuales del responsable (`user1505.wad`), la copia fija y `prefabs-groups.wad` no sale en ninguna pieza; su MAP02 se puede unir.
- **Paridad del validador** (`node parity.js uzb-validator-r10.js uzb_prefab.exe unjoin-test.wad user1505.wad fix.wad`): 32 prefabs, 32 veredictos idénticos.
- **Prefab Forge:**
  - `cdp50` comprueba el mensaje nuevo de `ConnectorGroups` en castellano («el motor une los demás a la pieza con portales»), que MAP02 no lleva `UnjoinableGroups`, y que este aviso y su explicación salen en castellano: 11 correctas.
  - **Regresión** (`regress.sh`): `cdp33` 29, `cdp34` 24, `cdp36` 3, `cdp37` 68, `cdp38` 3, `cdp39` 59, `cdp40` 11, `cdp42` 11, `cdp43` 11, `cdp44` 11, `cdp45` 40, `cdp47` 7, `cdp48` 21, `cdp49` 15, `cdp50` 11, `cdp51` 20, `cdp52` 47, `cdp53` 15, `cdp54` 16 y `cdp55` 7. En total, 429 correctas y ninguna fallida.
- **Motor:** recompilado e instalado en `build-runtime-phase1.5`. `uzbloom.exe -iwad wads/Doom2.wad -procedural -seed 12345 -norun` termina con 1337, el código previsto.
- **Límites:** el aviso no tiene en cuenta el sitio de detrás de cada conector. No lo ha probado aún el responsable.

### Sin colores de banderas en el lanzador (2026-12-05)

- **Compilación:** `zdoom` (`build-bloom-phase124a`, RelWithDebInfo), sin errores.
- **Arranque:**
  - `uzbloom.exe -iwad wads/Doom2.wad -procedural -seed 12345 -norun` termina con 1337, el código previsto;
  - con `-pride rainbow -norun`, también 1337: la opción ya no existe y se ignora.
- **Búsqueda:** `git grep -i "pride|ui_colors|ui_color_mix|prideColors"` solo encuentra palabras de otros idiomas en las traducciones y el comentario del cambio.
- **Prueba del responsable (2026-12-07):** abrió el lanzador y se ve bien, solo con el logotipo. Cerrado.

### Sitio detrás de los portales y uso de cada pieza (2026-12-06)

- **`prefab_tests`** (`build-phase15-tests`, Release): todas pasan.
  - La segunda sala a 32 unidades, con su único conector mirando a la primera (`Split("WN","W",0,32)`): da `UnjoinableGroups` con el mensaje del sitio de detrás. La misma pieza a 64 no da el aviso. Una pieza sin ninguna pareja (`Split("W","E")`) conserva el primer mensaje.
  - Ensamblador, 16 semillas por pieza: 32 de 32 mapas verificados.
    - La pieza a 32 se elige 50 veces, no se coloca nunca y se retira 90 veces, todas por falta de sitio detrás.
    - La pieza a 64 se coloca 14 veces y aparece 14 veces en los mapas.
- **`uzb_prefab check sitio-test.wad`** (las tres piezas anteriores): el aviso sale en MAP01 (mensaje del sitio) y en MAP03 (primer mensaje), y no en MAP02. Con los prefabs del responsable (`user1505.wad`, igual byte a byte al `prefabs.wad` actual de su `bloom.pk3`) y con la copia fija no sale en ninguna pieza.
- **`uzb_prefab mass --procinfo build-phase15/bloom-procinfo/procinfo.txt --seeds 128 --maps 7`:**
  - Prefabs del responsable: 896/896 verificados. El informe, salvo el apartado nuevo y los tiempos, es idéntico al de la receta 10: los mapas no cambian.
    - Uso de cada pieza: MAP02, la de dos grupos, cabe en 2.149 posiciones, se coloca en 418 y se retira en 1.731 (80 %), todas por falta de sitio detrás de un portal; llega a 383 mapas.
    - Ninguna otra pieza se retira por sus grupos.
  - Copia fija: 896/896; ninguna pieza se retira por sus grupos. MAP06 y MAP10 aparecen en la lista porque nunca llegan a un mapa verificado: se eligen, pero nunca caben en ningún hueco.
- **Tiempo:** la versión anterior y la nueva, ejecutadas alternándolas, dan medias de 74 y 67 ms y luego de 67 y 65 ms, con máximos de 333/369 ms y 200/192 ms. La variación es del equipo; el recuento no añade un coste medible.
- **Paridad del validador** (`node parity.js uzb-validator-r11.js uzb_prefab.exe sitio-test.wad unjoin-test.wad user1505.wad fix.wad`): 35 prefabs, 35 veredictos idénticos.
- **Regresión de Prefab Forge** (`regress.sh`): 429 correctas y 0 fallos en las 20 pruebas.
  - En la primera pasada, hecha mientras se compilaba el motor, r37 (20 fallos), r39 (1) y r42 (bloqueada) fallaron por la carga del equipo. Repetidas a solas: 68/68, 59/59 y 11/11, como el 2026-12-05.
  - r50 tuvo un fallo real de expectativa: la copia de prueba `prefabs-groups.wad` (MAP02 con la línea 52 marcada otra vez) da ahora `UnjoinableGroups` con el mensaje del sitio de detrás, porque la línea 55 de la propia pieza está a menos de 32 unidades detrás del conector 52, único de su grupo. El ensamblador lo confirma: con ese WAD, 896/896 verificados; MAP02 cabe en 15.635 posiciones y no se coloca en ninguna, siempre por falta de sitio detrás. Se cambió la prueba para que espere el aviso; repetida, 11/11. El MAP02 actual del responsable no tiene ese problema.
- **Motor:** recompilado e instalado en `build-runtime-phase1.5`. `uzbloom.exe -iwad wads\Doom2.wad -procedural -seed 12345 -norun` termina con 1337, el código previsto. En Bash ese código sale como 57 (módulo 256); se comprobó con `Start-Process -PassThru` de PowerShell.
- **Límites:**
  - el validador no puede saber qué dejan libre las demás piezas; eso solo lo mide la prueba masiva con un catálogo concreto;
  - el responsable aún no lo ha probado.

### FASE 1.6, parte 2: scripts ACS de cada pieza (receta 11, 2026-12-07)

- **`prefab_tests`** (`build-phase15-tests`, Release): todas pasan («prefab tests passed»). Comprueban la lectura del directorio de scripts de un `BEHAVIOR`, los códigos nuevos del validador (`ScriptMissing`, `ScriptOtherMap`, `ScriptNumber`, `IdTooHigh`, `BadPolyobject`, `BadBehavior`, `ScriptNotStarted`) y la renumeración por copia en el ensamblador.
- **Muestra con scripts:** `python src/procedural/tests/make_acs_piece_sample.py build-phase16 --acc build-phase16/acc/acc.exe` (ACC 1.60, fuera de Git) escribe `build-phase16/acs-piece-sample.pk3`. Son los prefabs de la muestra genérica más dos piezas con los mismos scripts: `T_START` y `T_ACS`. `T_ACS` tiene además el polyobject 1.
  - `uzb_prefab check`: `T_START` y `T_ACS` son válidas, con el único aviso `ScriptNotStarted` (su script 2 es `OPEN`).
  - `uzb_prefab mass` con la muestra, 8 semillas: 56/56 mapas verificados; `T_ACS` se coloca 51 veces.
- **Prueba en el motor** (`.\src\procedural\tests\smoke_acs_pieces.ps1`, semilla 777, `build-runtime-phase1.5`): las tres partes pasan.
  - **play:** el mapa sale con «2 copies of pieces with ACS scripts».
    - `puke 20000` dos veces da «run 1 … floor 0», «done 1 floor 32», «run 2 … floor 32» y «done 2 floor 64». Cada vez, el sector con etiqueta 1 de la copia sube 32, `TagWait` espera, el script con nombre `Show` arranca y `NamedScriptWait` lo espera.
    - `puke 20002` (copia 2) da «run 1 … floor 0»: tiene su propia variable y su propio sector.
    - `ThingCount(T_NONE, 3)` da 1 en cada copia: el barril de la copia, no los de las dos.
    - «UZBACS open» sale una sola vez, al lanzar `puke 20001` a mano; antes no había arrancado.
    - `pukename POLY@1` da «poly 32767 32767»: la copia de `T_START` no tiene polyobject. `POLY@2` da «poly -496 -464»: el polyobject de la copia de `T_ACS` se mueve 32 unidades y `PolyWait` lo espera.
    - `pukename SHOW@1 9` da «show 9 things 1». `puke 1` da «Unknown script 1»: el número de la pieza no existe en el mapa.
    - La partida se guarda.
  - **load:** otro proceso carga esa partida y lanza `puke 20000`. Da «run 3 … floor 64» y «done 3 floor 96»: la variable y el sector siguen donde estaban.
  - **classic:** MAP01 de Doom II con la muestra cargada y sin partida procedural. `puke 20000` da «Unknown script 20000»: no hay módulos de copias.
  - En una primera versión de la prueba, un Imp mataba al jugador antes de guardar. Se añadió `god; notarget` tras cargar el mapa.
- **Pruebas generales:** `smoke_prefab_assembler.ps1` y `smoke_uzbloom_campaign.ps1` pasan. `uzbloom.exe -iwad wads\Doom2.wad -procedural -seed 12345 -norun` termina con 1337, el código previsto.
- **Paridad del validador** (`node parity.js uzb-validator-r12.js uzb_prefab.exe ../acs-rooms.wad ../sitio-test.wad ../unjoin-test.wad ../chk1205/user1505.wad ../chk1205/fix.wad`): 52 prefabs, 2 con `BEHAVIOR`, y 52 veredictos idénticos. La versión WebAssembly recibe el `BEHAVIOR` con `uzb_check_scripts`.
- **Prefab Forge:**
  - `cdp56` (scripts de la pieza en el validador, compilación automática antes de validar, textos en castellano): 17 correctas.
  - `cdp39` esperaba que, al reabrir un proyecto, una pieza no tuviera scripts compilados. Ahora se compilan solos; se cambió la expectativa y, repetida a solas, da 59/59.
  - **Regresión** (`regress.sh`, 21 pruebas con `cdp56`): 446 correctas y ninguna fallida.
- **`uzb_prefab mass --procinfo build-phase15/bloom-procinfo/procinfo.txt --seeds 128 --maps 7`, ejecutada sola:**
  - Prefabs del responsable (`user1505.wad`):
    - 896/896 verificados, 848 al primer intento (94,6 %) y máximo 3 intentos;
    - rechazos: solo «too few rooms» (50 de 946);
    - tiempo medio 68 ms y máximo 156 ms; 896 iguales al repetirlos.
  - Copia fija (`fix.wad`): 896/896 verificados, 860 al primer intento (96,0 %), 38 rechazos «too few rooms» de 934, máximo 94 ms y 896 iguales.
  - El número de receta entra en la semilla del ensamblador, así que con la receta 11 los mapas son otros. Las medias quedan dentro de la variación entre semillas. Con los prefabs del responsable hay 9,04 salas por mapa (antes 8,93) y la retirada de MAP02 es del 78 % (antes 80 %). Con la copia fija, 6,25 salas (antes 6,27).
  - Una primera pasada, mientras corría la regresión de Prefab Forge, dio un máximo de 3.619 ms por la carga del equipo.
- **Límites:**
  - el polyobject solo se probó en la muestra genérica, no en una pieza del responsable;
  - no hay prueba que reproduzca un polyobject entero dentro de otra sala sin cruzar ninguna de sus líneas;
  - las partidas guardadas con la receta 10 no corresponden a los mapas de la receta 11;
  - el responsable aún no lo ha probado en una partida.

### Conectores bajos: la línea 202 de MAP01 (receta 12, 2026-12-07)

- **Problema del responsable:** en su pieza MAP01, el conector de la línea 202 no se usaba nunca. `uzb_prefab explain` con su `prefabs.wad` actual (sacado de `wads/bloom.pk3` a una copia temporal) da para esa línea 71 de altura libre: solo el aviso `LowConnector`. El ensamblador, en cambio, pedía 72 en las juntas, los pasillos y los cuartos de salida, en contra de [PREFAB_SPEC.md](PREFAB_SPEC.md).
- **`prefab_tests`** (`build-phase15-tests`, Release): todas pasan, con la prueba nueva `TestLowConnector`. Una sala inicial cuyo único conector tiene 71 o 40 de alto, con pasillos y sin ellos, da 30/30 mapas verificados que crecen desde ella.
  - Con el límite anterior de 72 puesto otra vez a propósito, la prueba falla: ningún mapa con alto 71 (0 salas tras 15 intentos). Después se restauró el cambio y se recompiló.
- **`uzb_prefab mass --procinfo build-phase15/bloom-procinfo/procinfo.txt --seeds 128 --maps 7`:**
  - con los prefabs actuales del responsable (19 prefabs): 896/896 verificados, 93,6 % al primer intento, máximo 3 intentos y 156 ms, y 896 iguales al repetirlos. MAP01 se coloca 751 veces y aparece en 731 mapas verificados;
  - con una copia en la que MAP01 solo conserva el conector de la línea 202 (el de la 926, sin marcar), 32 semillas: 224/224 verificados. MAP01 se coloca 78 veces y llega a 77 mapas. Antes del cambio, ese conector no se unía nunca.
- **Motor:** recompilado e instalado en `build-runtime-phase1.5`. `uzbloom.exe -iwad wads\Doom2.wad -procedural -seed 12345 -norun` termina con 1337. `smoke_prefab_assembler.ps1`, `smoke_uzbloom_campaign.ps1 -RuntimeDirectory build-runtime-phase1.5` y `smoke_acs_pieces.ps1` pasan en todas sus partes.
- **Prefab Forge:** no cambia (no lleva el ensamblador, y el validador no cambia).
- **Límites:**
  - con la receta 12, los mapas de una misma semilla vuelven a ser otros y las partidas guardadas con la receta 11 no corresponden;
  - el responsable aún no lo ha probado.

### Prefab Forge: zonas de cualquier mod (2026-12-08)

- **Cambio:** el campo Zona del editor era una lista fija (`doom`, `blood`, `neutral`) y toda pieza nueva empezaba en `doom`. Ahora ofrece las zonas de la colección y las del `PROCINFO` del archivo abierto, más «otra…» para escribir una nueva. El motor ya admitía cualquier nombre.
- **`cdp57`** (Chrome sin ventana, `scratchpad/forge/cdp57.js`): 24 correctas y ninguna fallida.
  - Con `bloom.pk3`, las zonas de su `PROCINFO` son `doom` y `blood`, y la lista ofrece además `neutral` y «otra…».
  - Elegir otra zona la cambia en la marca 32740 y deja el proyecto sin guardar.
  - «otra…» muestra un cuadro de texto con el cursor dentro. «Castillo» e Intro dan `castillo`, que la lista pasa a ofrecer; el validador del motor y la comprobación local no dan `BadZone`.
  - «dos x» no se acepta: la barra de estado dice por qué y la zona no cambia. Escape cancela. La Q escrita en el cuadro no abre la vista 3D.
  - «Exportar WAD» escribe `user_zone = "castillo"`.
  - WAD con un lump `PROCINFO` (`zones` «Nieve:1, cripta:2, dos palabras:1», `overlay.lava`, `overlay.cripta` y líneas comentadas): da `nieve`, `cripta` y `lava`. Sin colección, una pieza nueva toma `nieve`.
  - PK3 con `procinfo.txt` en la raíz y otro en `docs/`: solo cuenta el de la raíz.
  - WAD sin `PROCINFO`: ninguna zona del archivo; una pieza nueva sin colección es `neutral`.
  - El manual lo explica en castellano; no hay errores de consola.
  - Una primera pasada falló porque seguía abierto el Chrome sin ventana de una ejecución interrumpida, con el mismo puerto y perfil. Se cerraron solo esos procesos (los que usaban el perfil `r_z57`) y la prueba se repitió.
- **Regresión de Prefab Forge** (`regress.sh`, 22 pruebas con `cdp57`): 470 correctas y ninguna fallida.
- **Límites:** las zonas del `PROCINFO` se leen al abrir el archivo; un `PROCINFO` cargado desde otro PK3 que el motor cargue después no se ve. El responsable aún no lo ha probado.
