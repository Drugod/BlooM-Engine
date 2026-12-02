# Registro de desarrollo de UZBloom

## Convenciones

Registrar decisiones y evidencias, no intenciones como si fueran resultados. Las funcionalidades procedurales siguen sin implementar al cerrar la documentación de FASE 0.3. Los documentos relacionados se enlazan desde [AGENTS.md](AGENTS.md).

## 2026-11-28 — FASE 0, compilación de referencia

- Repositorio en `trunk`, código base `b93aef4576743643c474387dee085ad5a8ef10d8`, UZDoom `5.1.0-pre`.
- Configuración y compilación Windows x64 `RelWithDebInfo` en `build-phase0-x64/`; ejecutable `5.1.0-pre.355+b93aef4`.
- La primera configuración aislada falló; la configuración autorizada fuera del aislamiento terminó correctamente.
- CMake descargó GCEM y verificó su hash previsto. No se instalaron programas.
- Build inicial y segunda pasada incremental con código 0. Ejecutable PE32+ y CRC de cinco PK3 verificados en aquella sesión.
- Fuentes originales intactas. No se realizó cambio de rama, commit ni push por el asistente.

## 2026-11-28 — FASE 0.1, pruebas locales

- Se preparó `build-runtime-phase0.1/` con el motor, PK3, DLL locales OpenAL Soft 1.23.1 y libsndfile 1.2.2, y posteriormente bancos musicales.
- `-version` terminó con 0; `-norun` de Doom II y BlooM terminó con el código especial 1337 previsto por el código original.
- Se registró carga de Doom II MAP01, BlooM sobre MAP01 y BlooM BLM01, con cierres 0 observados en los procesos de prueba.
- Vulkan y OpenAL inicializados; error inicial de FluidSynth resuelto al añadir `soundfonts` y `fm_banks` al runtime.
- Se corrigió el uso de `+logfile` en los lanzadores, sin cambiar fuentes. Quedó un aviso no fatal de `bumplight` de BlooM.
- El usuario aportó `wads/` como biblioteca local. Se observaron 14 WAD y `bloom.pk3`; no todos los WAD son juegos autónomos.
- El control visual fue detenido con Escape. La batería ampliada a todos los IWAD y BAT individuales no se completó antes de pasar a la auditoría; permanece pendiente.
- Durante esa sesión se observó HEAD `e0ea0db5f07193642d761697fc257cfafa11eac0`, cuyo único cambio respecto al código compilado es añadir `/wads` a `.gitignore`. No fue un commit realizado por el asistente.

## 2026-11-29 — FASE 0.2, auditoría y decisión general

- El usuario confirmó haber ejecutado y jugado BlooM original.
- Se auditó estáticamente carga de mapas, geometría, actores, recursos, transiciones, guardados, RNG y red.
- Estrategia general aprobada por el usuario: modelo intermedio propio, generación C++, salida UDMF y reutilización del cargador original. Memoria como objetivo definitivo, disco permitido para prototipo y exportación WAD para UDB.
- Se identificaron límites: apertura previa a `P_SetupLevel`, ausencia de API completa de montaje dinámico, UDMF `type` basado en DoomEdNum, dependencia de guardados del mapa exacto y necesidad de sincronización procedural adicional.

## 2026-11-29 — FASE 0.3, documentación y aclaración de distribución

Autorización: crear los diez Markdown de la raíz y contratos iniciales; no implementar generador, parsers ni cambios al código original. No cambiar de rama ni realizar commits/pushes.

Aclaración vinculante incorporada:

- BlooM original es un mod PK3 que requiere un IWAD compatible de Doom; no es un IWAD ni un juego independiente.
- BlooM Eternal seguirá inicialmente el mismo modelo de distribución como mod PK3 dependiente de IWAD.
- BlooM Engine conserva selección y carga de IWAD/PWAD/PK3; crea el catálogo tras resolver el conjunto final cargado, con prioridades y reemplazos.
- La generación deberá funcionar con solo IWAD y recursos del motor, sin BlooM. Otros mods podrán utilizarla sin `bloom.pk3`.
- No incorporar ni distribuir recursos comerciales de los IWAD en el repositorio. Los perfiles y la campaña de Eternal son contenido externo al núcleo.

Comprobaciones realizadas durante esta fase:

1. `git diff --name-status b93aef4576743643c474387dee085ad5a8ef10d8 e0ea0db5f07193642d761697fc257cfafa11eac0`: únicamente `.gitignore`.
2. `git diff ... -- .gitignore`: una línea añadida, `/wads`.
3. `git ls-files wads`: ninguna entrada; `git check-ignore` sobre carpeta y cada uno de sus 15 archivos confirmó exclusión.
4. Se verificó existencia de EXE, PK3, PDB y bancos de la referencia. `Get-FileHash` del EXE de referencia y runtime produjo el mismo SHA-256: `AB66458174FAF20387F9279F5FDA312CFBFD49135E6A422C92D49E21107048C3`.
5. Recurso de versión del EXE: `5.1.0-pre.355+b93aef4`. No se recompiló sobre esa referencia.
6. Se revisaron en el código las limitaciones de recursos en memoria y el especial `LS_Exit_Normal`/243 para fundamentar la propuesta de habitación.

Documentos preparados: `AGENTS.md`, `PROJECT_VISION.md`, `ARCHITECTURE.md`, `ROADMAP.md`, `PROCEDURAL_SPEC.md`, `LUMP_SPEC.md`, `COMPATIBILITY.md`, `TESTING.md`, `DEVLOG.md`, `KNOWN_ISSUES.md`.

Decisiones pendientes: autorización de fase 1, forma del POC, RNG/derivación, esquema de configuración, actores sin DoomEdNum, persistencia, política de red y subconjunto de prefabs. Para Eternal siguen abiertos ubicación del jefe y empaquetado de recursos. No se fijó una API pública ni se ejecutó la prueba procedural propuesta.

Estos documentos expresan el contrato vigente del proyecto. Informes históricos del runtime no constituyen una especificación de distribución ni una certificación de todas las pruebas locales. La documentación upstream de UZDoom se conserva sin reescribir su historia.

## 2026-11-29 — FASE 1.0, habitación procedural

- Se implementó `src/procedural/` con modelo por índices, validación, escrituras UDMF/PWAD y SplitMix64 v1 separado del RNG de simulación. La integración añade el WAD a la carga inicial de UZDoom solo al usar `-procedural`.
- Se compiló en `build-bloom-phase1` y se preparó `build-runtime-phase1` con un BAT de rutas relativas. La caché inicial de CMake se regeneró con `--fresh` para restaurar las definiciones de Windows.
- Se verificaron reproducibilidad, inicio, texturas, movimiento, cuatro paredes, interruptor hasta MAP02, apertura UDB y regresiones MAP01/BLM01. Datos y registros en [TESTING.md](TESTING.md).
- Se conserva la compilación de referencia y los IWAD locales siguen fuera de Git. La FASE 1.1 requiere autorización.

## 2026-11-29 — FASE 1.1, proveedor en memoria

- Se reutilizan los escritores UDMF/PWAD para publicar BPR001 y BPR002 como bytes inmutables. El segundo mapa se genera al tomar la primera salida. El lector original abre esos bytes y mantiene su referencia hasta finalizar.
- La exportación requiere `-procexport`. El lanzador usa el runtime separado de FASE 1.1. Se bloquean guardados, demos y red durante la sesión experimental.
- Las comprobaciones automatizadas cubren transición, ausencia de WAD, reproducibilidad, duración de referencias, aislamiento de RNG y arranque tradicional con Doom II y BlooM. Véase [TESTING.md](TESTING.md).

## 2026-11-29 — FASE 1.2.4a, consolidación tras auditoría

- Base auditada `bdcb2487f9d23a8b63d4b3757e396588616da08a`. El caso de 192 unidades de altura libre medía 160. El escritor admitía seis variantes de geometría o aparición inválida. Se añadió la prueba de regresión antes de corregir el barrido y la altura de los portales.
- Se añadieron el descriptor compartido, la exportación concurrente sin sobrescritura, el perfil de reglas y materiales del juego, los flujos de semilla v2 y el contrato entre plan de progresión, plan espacial y mapa. El generador multisector usa la planta de la gramática directamente.
- Se incorporó un trabajo de CI para el núcleo C++ con datos sintéticos. Véase [TESTING.md](TESTING.md) para los hashes y resultados locales de compilación y ejecución.

## 2026-11-30 — FASE 1.2.4b, Level Design Director

- Se introdujeron progresión, roles arquitectónicos, reglas ponderadas de expansión del grafo y evaluación de candidatos válidos en `src/procedural/proc_director.cpp`.
- El mapa de aceptación usa un interruptor nativo para abrir la salida y el atajo. El validador comprueba ambos estados, la vista a la salida y el ahorro del retorno sobre geometría navegable. Los modos de referencia siguen disponibles.
- La primera prueba de vistas independientes detectó un rayo con sentido invertido. El corpus dirigido cubre la corrección. Los comandos, resultados y límites de las pruebas están en [TESTING.md](TESTING.md).

## 2026-12-01 — FASE 1.2.9, port nativo de Obsidian v20 integrado en el motor

- Todo lo que v20 ejecuta para producir un mapa está portado a C++ en `src/procedural/obsidian/`: preparación de episodio y nivel, `Level_build_it`, backend CSG/Doom y hooks del perfil Doom II/Boom. No interviene Lua en ejecución. Los datos de juego, temas, prefabs y nombres se incrustan como datos extraídos de v20 (`data_doom2_boom_v20_make_all.inc`).
- La paridad se validó por repetición del orden de `pairs()` de ejecuciones de v20. La cadena completa, de `Level_make_all` al mapa Doom, pasó 7/7. v20 no es determinista entre ejecuciones (orden de tablas de LuaJIT, direcciones de memoria en el CSG y planificador de fábrica). El port fija un orden reproducible. Detalle y criterios en [TESTING.md](TESTING.md).
- `-procedural -obsidian-v20 [-obsidianconfig "theme=hell;..."] [-obsidianres <dir>]` genera BPR001/BPR002 en memoria con el port y los entrega al cargador original. Los prefabs de Obsidian (`games/doom/fabs`, GPL) se leen de `-obsidianres`.
- La primera integración rompía el serializador del motor. Las fuentes procedurales incluían rapidjson sin la configuración de `serializer_rapidjson.h`, lo que causaba una violación ODR con LTCG (`Array expected for 'rngs'` y cierre con código 3 incluso en Doom II MAP01). `rapidjson_config.h` unifica la configuración; las pruebas de repetición se repitieron después del cambio.
- Los WAD de datos de Obsidian (`games/doom/data`) se añaden al montaje de archivos solo con `-obsidian-v20`. Se portó y validó el puente de río de parque (semilla v20 2002). El criterio de mapa acepta sectores renumerados (véase [TESTING.md](TESTING.md)).
- El corpus destapó comportamiento indefinido heredado de `csg_doom.cc` (inserciones durante recorridos) y una dependencia del orden de evaluación de C++ en `gen_quantity_set`. Ambos se corrigieron. La validación completa se ejecuta ahora con dos configuraciones de compilación (`validate_obsidian_v20.sh`).
- Corpus final con el port actual: las 4.096 semillas (configuración por defecto de Doom II/Boom) generaron su mapa sin fallos, con una mediana de 6,7 s y una media de 1.964 sectores. Seis semillas repetidas dieron WAD idénticos byte a byte. El corpus mide robustez y determinismo; la equivalencia con v20 se valida por repetición. Detalle en [TESTING.md](TESTING.md).
- Gráficos generados portados (`v20_gfx.cpp`, dibujo completo de `v20_title.cpp`): INTERPIC, TITLEPIC y RSKY1 son idénticos byte a byte a v20 en 20 capturas, que cubren los cinco tipos de fondo, y los 9 logotipos en 7. El motor registra los logotipos como texturas: algunos mapas usan O_BLACK o CEMENT5 y antes mostraban textura ausente o el cemento de Doom II. Se reprodujo además la llamada `func(mod, LEVEL)` de v20 en `DOOM.end_level`, que impide escribir CWILVxx.
- No se realizaron commits.

## 2026-12-01 — FASE 1.3, UZBloom: PROCINFO y partida procedural desde el menú

- El responsable autorizó la fase y fijó sus decisiones: el motor pasa a llamarse UZBloom (identidad completa, sin cambiar las firmas de guardado y red), un lump de configuración por IWAD dentro de `uzbloom.pk3` que un mod sustituye entero, la elección Procedural/Clásico tras pulsar *New Game*, semilla aleatoria o fija y generación mapa a mapa. Solo Doom II por ahora.
- Renombrado: `uzbloom.exe`, `uzbloom.pk3`, título, carpeta y `.ini`, recursos de Windows, soundfont y documentación. `GAMESIG` sigue siendo `UZDOOM`.
- `PROCINFO` (sintaxis en [LUMP_SPEC.md](LUMP_SPEC.md)): episodios, mapas, opciones de Obsidian, hub, jefe, música e intermisión. Sus mapas se registran como entradas MAPINFO normales.
- El port admite un modo episodio (planificar N mapas y construir uno, con flujo aleatorio propio) y leer prefabs desde memoria; los recursos de Obsidian van dentro de `uzbloom.pk3`. La paridad con v20 sigue en 47/47.
- La partida procedural se puede guardar y cargar; las texturas de Obsidian se aplican solo durante la partida procedural y se restauran después.
- Las pruebas encontraron tres defectos, corregidos: corrupción del montón al añadir un lump durante `G_ParseMapInfo`, el autoguardado con un mapa en memoria (`PutSaveWads`) y un puntero temporal en `MapData::SourceName`. Resultados en [TESTING.md](TESTING.md).
- A petición del responsable, la generación muestra una pantalla de carga con el logotipo, la fase actual y la barra, al empezar una partida procedural, al cargar una partida guardada y al pasar de mapa. La pantalla de arranque genérica escribe también el texto de cada paso; esto último no se ha verificado visualmente.
- Identidad visual de UZBloom con el logotipo que entregó el responsable (U gris y Z roja sobre negro): `BOOTLOGO` de las pantallas de arranque y carga, icono del ejecutable de Windows (`icon1.ico`), iconos de macOS, X11 y freedesktop, y banners del lanzador. El tema del lanzador (`ui/theme.txt`) pasa a negro, gris y rojo (`#000000`, `#808080`, `#fa0101`); el acento colorea también las barras de progreso. Los recursos se generan con `branding/uzbloom/make_assets.py` a partir de `branding/uzbloom/uzbloom-logo-source.png`.
- No se realizaron commits.

## 2026-12-01 — FASE 1.4, UZBloom Advanced Level Design Director (primera entrega)

- El responsable autorizó la fase con su alcance completo (circularidad, reglas de Romero, anticipación, landmarks, transformaciones, ritmo, perfiles y comparación) en subfases 1.4.0–1.4.5, conservando Obsidian Classic como referencia inalterada y solo `DOOM2.WAD`.
- 1.4.0: v20 genera un árbol de habitaciones (el estilo `cycles` no se usa) y las habitaciones casi nunca se tocan; la división en quests supone un árbol. Puntos de intervención fijados y documentados en [PROCEDURAL_SPEC.md](PROCEDURAL_SPEC.md).
- 1.4.1 (primera entrega): director en `v20_director.cpp` con puentes tras el Grower, conexiones circulares tras las quests según las cerraduras, resolución con las alturas reales (bucle, bucle con escalones, bucle con llave, atajo con interruptor, caída o ventana) y verificación sobre el mapa Doom. Se portó `edge_steps` de `render.lua`, que v20 nunca alcanza.
- Integración: `profile` y `director` en `PROCINFO`, `-procprofile`, receta del director en el digest de las partidas guardadas. El perfil por defecto sigue siendo `classic`.
- El analizador de navegación necesitó varias iteraciones: los mapas de v20 usan especiales generalizados de Boom, ascensores que suben, escaleras construidas por interruptor y pendientes; las familias de especiales se toman de `xlat/base.txt`.
- Corpus de 12 mapas: 18 cierres verificados (10 bucles, 2 con llave, 6 caídas) y 0 fallos; clásico 47/47 y md5 iguales. Pendientes 1.4.2–1.4.5. No se realizaron commits.

## 2026-12-01 — FASE 1.4 completada (1.4.1–1.4.5)

- 1.4.1: 12 patrones combinables (principal y secundario) con comprobación estructural y hasta 3 reintentos deterministas cuando el patrón de la semilla no se realiza; atajos desbloqueables también entre habitaciones separadas por una cerradura de quest, con bucle con llave como alternativa si falta armario para el interruptor. Umbrales ajustados con el corpus: puerta hasta 16 de desnivel, escalones de 17 a 96, caída de más de 48.
- 1.4.2: reglas de Romero configurables en `v20_director_design.cpp` (techos por compresión y expansión, contraste de luz y luz sobre metas, vistas hacia exteriores, más secretos con pista en la puerta, reutilización), escritas en los campos que v20 ya lee.
- 1.4.3: landmarks (hub y salas centrales bien conectadas) con monumento del mayor prefab `decor` de v20 que cabe; anticipación verificada con rayos sobre el mapa final.
- 1.4.4: roles de ritmo por habitación sobre la presión de monstruos de v20, recompensas de salud, armarios trampa al regresar y en la arena, con los disparadores de `Layout_add_traps`.
- 1.4.5: `v20_director_eval.cpp` (restricciones obligatorias y 13 criterios ponderados con evidencia) y `v20_director_nav.h` (regiones conexas en lugar de sectores, porque el backend CSG fusiona sectores alejados; progresión por etapas de llaves e interruptores; visión). Corpus de 18 mapas por perfil: calidad media 57,8 frente a 25,6; 26 cierres verificados y 1 fallo; clásico 47/47 y md5 iguales; determinismo y guardar/cargar comprobados en el motor; PWAD y plantas para UDB; capturas en el juego.
- Receta del director 2 (las partidas de la receta 1 se rechazan). Partidas completas sin trucos y evaluación visual: pendientes del responsable. No se realizaron commits.

## 2026-12-01/02 — FASE 1.4.5, segunda iteración y decisión del responsable

- **Criterios:** el responsable fijó criterios de aceptación (progresión validada al 100 %, sin bloqueos, patrón ≥ 95 %, landmarks mejores que el clásico, transformaciones verificables, determinismo, paridad, 1.024 semillas, Ultimate Doom Builder, partidas sin trucos) y restricciones sobre cómo cumplirlos.
- **Implementado:**
  - aceptación con reintentos deterministas;
  - verificador ampliado (regiones exactas por contornos, ranuras estrechas, grietas, pedestales, nichos, líneas de disparo, rangos de puertas de Boom corregidos, sector de un punto por la línea más cercana, caja local de los cierres, visión de ventanas);
  - barandillas en fosos sin salida;
  - patrones con alternativas;
  - transformaciones con objetivo y verificación;
  - landmarks con grandes ventanas;
  - jugador automático con controles reales.
- **Prueba masiva de 1.024 semillas:** 100 % de mapas aceptados que cumplen las restricciones y el patrón, con 2,12 intentos de media.
- **Pendientes:**
  - los landmarks no superaban al clásico;
  - el jugador automático no terminó ningún mapa.
- **Evaluación del responsable:** con dos mapas jugados sin trucos, son jugables y terminables, pero no percibió la circularidad ni diferencias con el sistema anterior, y la carga de hasta un minuto es inadmisible.
- **Decisión (2026-12-02):** sin reintentos en el juego; el perfil avanzado queda opcional, solo por `PROCINFO` o `-procprofile`, y el clásico sigue por defecto. Con un intento, la carga es igual que la del clásico (5–8 s). No se realizaron commits.

## 2026-12-02 — FASE 1.5: ensamblador de prefabs para BlooM Eternal

- **Investigación (1.5.0):**
  - Overlays de BlooM: midtexture PNG transparente, sin translucidez, en una línea de dos caras delante del muro, casi siempre sin flags de bloqueo. La hiedra y las raíces van sobre Doom; los circuitos `MIX*` de Doom van sobre Blood.
  - 3D floors sobre todo estructurales.
  - Invasión del suelo con actores y alturas de vértice.
  - El ACS de BlooM son bibliotecas globales.
  - Las llaves de BlooM usan otras cerraduras.
- **Decisiones del responsable:**
  - ensamblador nuevo y v20 intacto para vanilla;
  - prefabs UDMF de tres escalas;
  - catálogos Doom, Blood, «Doom Decoration», «Blood Decoration» y neutro;
  - salas sin ACS propio;
  - Prefab Forge (herramienta externa) generará los prefabs.
  - Autorizó la fase.
- **Implementado:**
  - `PREFAB_SPEC.md`;
  - módulo `src/procedural/prefab/` (UDMF, especiales, modelo de navegación, validador, transformaciones, ensamblador con zonas, decoración, overlays y pasillos y salidas generados);
  - integración en `PROCINFO` y en los guardados;
  - marcas 32740–32742 en `uzbloom.pk3`;
  - herramientas y pruebas.
- **Verificación:**
  - 7.168 mapas por conjunto, 100 % verificados y deterministas;
  - ensamblado de 1,9 a 9,8 ms de media;
  - en el motor: ejemplo genérico, BlooM, carga de partida, vanilla y clásico OK;
  - paridad v20 47/47.
- **Corrección importante:** el modelo contaba como transitables los fosos de muerte instantánea de BlooM; se corrigió y se repitieron todas las pruebas de BlooM.
- **Corrección tras la primera partida del responsable:** `-procexport` fallaba en un runtime sin `build-procedural-generated/`, porque la exportación de la campaña no creaba la carpeta. Corregido en `ExportCampaignMap`; el smoke lo cubre ahora.
- **Pendiente:** Ultimate Doom Builder y partidas del responsable; prefabs por referencia al IWAD.
- No se realizaron commits.
