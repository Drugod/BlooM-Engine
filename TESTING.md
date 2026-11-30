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
