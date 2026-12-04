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

## 2026-12-02 — Prefab Forge y 3D floors

- **Pregunta del responsable:** cómo exportar como prefab un suelo Doom «contaminado» con hiedra o hierba hecha con un 3D floor.
- **Causa del problema:** el 3D floor vive en un sector de control apartado, y Prefab Forge solo copiaba los sectores seleccionados.
- **Cambios en `prefabforge/index.html`:**
  - incluye los sectores de control (160, 209, 210, 211, 50) que apuntan a la selección, con vértices propios y apartados bajo la pieza;
  - validación más próxima a la del motor;
  - reapertura del WAD sin renumerar;
  - `Validar-prefabs.bat`.
- **Motor:** `sideback = -1` se normaliza al leer un prefab.
- **Verificado** con 3D floors reales de BlooM y con mapas ensamblados.
- No se realizaron commits.

## 2026-12-02 — Prefab Forge: validador al momento y vista 3D

- **Petición del responsable:** validar cada prefab antes de exportar, para corregirlo al momento.
  - `uzb_prefab serve`: el mismo validador del motor, por HTTP local.
  - `PrefabForge.bat` lo arranca y abre la herramienta.
  - La herramienta muestra el veredicto con explicaciones en castellano y marca en el mapa las líneas que fallan y dónde se corta el camino.
- **Petición del responsable:** vista 3D con Q (WASD sin colisiones, ratón, Espacio/C) para entender lo que se ve desde arriba. Implementada con WebGL, sin dependencias; superficies coloreadas por textura, pendientes, 3D floors, overlays, cosas, conectores y marcas del validador.
- Se sustituyó `prefabforge/UZBloom-format.md`, que estaba estropeado, por la especificación correcta, a petición del responsable.
- No se realizaron commits.

## 2026-12-02 — Prefab Forge: idiomas, pendientes y texturas

- **Aviso al crear un prefab en BLM01** («Plane_Align on a cut edge»): las pendientes se convierten en planos explícitos al recortar, con el mismo cálculo que el motor. Se quitó el aviso de «lumps locales».
- **Interfaz en castellano e inglés**, con los mensajes del validador traducidos y una explicación de cómo corregir cada error.
- **Texturas reales en la vista 3D**, leídas como el motor desde el IWAD y el mod, por rangos (el PK3 no se carga entero). Botón «Texturas…» y, con `PrefabForge.bat`, carga automática mediante `uzb_prefab serve --resource`. La carga automática se probó en Chrome.
- **Tecla T** para mostrar u ocultar las cosas en 3D.
- No se realizaron commits.

## 2026-12-02 — Prefab Forge: ACS en piezas recortadas

- **Cambio:** la herramienta nombra y marca en rojo las líneas con ACS, polyobject o portal, y añade un botón para quitar los especiales ACS y las marcas de polyobject o cámara.
- **Comprobado** en Chrome con una pieza de BLM01: pasa de rechazada a válida.
- No se realizaron commits.

## 2026-12-02 — Prefab Forge: proyectos

- **Proyectos:** botones «Guardar proyecto» y «Abrir proyecto», archivos `.pfproj` y atajo Ctrl+S. Cada prefab guarda de dónde salió (archivo, mapa y sectores).
- **Corrección:** los archivos abiertos se suman como recursos de texturas, así que los prefabs ya no se quedan sin texturas al abrir el WAD exportado.
- No se realizaron commits.

## 2026-12-02 — Prefab Forge: reconexión automática

- La página se reconecta sola al validador cuando este vuelve.
- Mensajes distintos para `index.html` abierto directamente y para validador cerrado.
- No se realizaron commits.

## 2026-12-02 — Prefab Forge: validador dentro de la página

- **Decisión del responsable:** integrar el validador en `index.html` compilando a WebAssembly el código del motor, en lugar de reescribirlo en JavaScript. Autorizó instalar Emscripten.
- **Resultado:**
  - la página funciona abierta como archivo, sin servidor;
  - sus veredictos son idénticos a los del validador nativo en 348 prefabs;
  - «Texturas…» recuerda el IWAD y el mod entre sesiones.
- **`PrefabForge.bat`:** sigue disponible y es opcional.
- No se realizaron commits.

## 2026-12-02 — Prefab Forge: conectores aislados

- **Cambio:** el veredicto incluye qué conectores se alcanzan desde cada uno, y el botón «Desmarcar conectores aislados» deja la pieza válida en un clic cuando el problema son conectores aislados.
- **Origen:** pieza de BLM01 del responsable rechazada por el conector de la línea 117.
- No se realizaron commits.

## 2026-12-02 — Prefab Forge: elección automática de conectores

- **Cambio:** el validador devuelve el suelo que alcanza cada conector, y la herramienta elige sola el mejor grupo de conectores (botón del editor) y avisa cuando ningún grupo lleva a mucho suelo.
- **Origen:** pieza de BLM01 del responsable válida pero con 0 % de suelo alcanzable.
- No se realizaron commits.

## 2026-12-02 — Prefab Forge: conectores con clic

- La lista de líneas del editor se sustituye por clic en el mapa, con candidatas visibles y etiqueta al pasar el ratón, a petición del responsable.
- No se realizaron commits.

## 2026-12-02 — Prefab Forge: motivo de las paredes que no pueden ser conector

- La etiqueta del ratón explica por qué una pared no puede ser conector.
- No se realizaron commits.

## 2026-12-02 — Pasarelas sobre abismos mortales

- **Corrección del modelo de navegación del validador y del ensamblador:** un sector `Damage_InstantDeath` solo mata en su suelo, como en el motor, así que una pasarela de 3D floor sólido sobre él es camino y puede llevar conectores.
- **Detectado por el responsable** con BLM01 (189 de 214 sectores mortales tienen pasarela).
- **Verificado:** pruebas nuevas, paridad y prueba masiva sin cambios.
- No se realizaron commits.

## 2026-12-02 — Prefab Forge: unir paredes partidas

- Un clic une los trozos rectos de una pared del borde en una sola línea conector, a petición del responsable (pared de 63 + 128 unidades en BLM01).
- No se realizaron commits.

## 2026-12-02 — Conectores flexibles y nuevas herramientas de Prefab Forge

- **Decisiones del responsable:** el techo bajo y el foso mortal sin pasarela pasan a ser avisos.
- **Motor:**
  - modela agacharse (altura de paso 28, opción `crouch` de `PROCINFO`);
  - reconoce los 3D floors Vavoom.
- **Prefab Forge:** parte paredes largas y quita especiales con confirmación.
- **Verificado:** pruebas, paridad, prueba masiva y prueba de humo del motor.
- No se realizaron commits.

## 2026-12-02 — El autor elige los conectores

- Los conectores que marca el autor se respetan; los problemas pasan a ser avisos.
- En Prefab Forge, el clic marca cualquier pared exterior y Ctrl+clic hace los arreglos (unir, partir, quitar especial).
- Los especiales se describen en castellano.
- Verificado con pruebas, paridad, prueba masiva y prueba de humo.
- No se realizaron commits.

## 2026-12-02 — Prefab Forge: especiales con referencias fuera de la pieza

- Botón para quitarlos, Ctrl+clic también en líneas interiores y exportación con pregunta en vez de bloqueo.
- Origen: MAP05 del responsable.
- No se realizaron commits.

## 2026-12-02 — Prefab Forge: quitar sectores con Supr y deshacer

- Selección de sectores dentro de una pieza, Supr para quitarlos y Ctrl+Z para deshacer cualquier cambio de la pieza.
- No se realizaron commits.

## 2026-12-02 — Partida procedural: muerte y momento de generación

- **Detectado por el responsable:**
  - al morir se volvía a generar el mapa en el que había muerto;
  - al completar un nivel, el siguiente se generaba en el acto, antes de la pantalla de estadísticas.
- **Causas:**
  - la muerte carga el guardado automático; `ReadCampaign` reiniciaba la sesión (`StartSession` → `EndSession` vacía `C.maps`) y el mapa se reconstruía;
  - `CampaignTransition` generaba el siguiente mapa dentro de `G_ChangeLevel`.
- **Cambios** (`proc_campaign.cpp`, `g_level.cpp`):
  - `ReadCampaign` conserva la sesión y sus mapas cuando la partida guardada es la que está en curso (misma semilla; versión y resumen ya comprobados). Otra partida, o un proceso nuevo, reconstruye como antes.
  - `CampaignTransition` ya no genera: solo marca episodios completados y, con prefabs, pone el título del siguiente mapa (`PrefabTitle`), que la pantalla de estadísticas muestra.
  - `FLevelLocals::DoLoadLevel` llama a `EnsureCampaignMap` antes de `Init()`, así que el mapa se genera al cargarse, después de las estadísticas.
  - Con v20, las estadísticas muestran el nombre provisional del MAPINFO, porque el título lo elige el generador.
- **Verificado:**
  - motor con `prueba-mis-prefabs.pk3`, semilla 777: «generating PE1M2» no aparece mientras están las estadísticas;
  - copia sin estadísticas: PE1M2 se genera al cargarse; muerte en PE1M2 con guardado automático `auto01.zds`: reaparece en (-3944, 3208, 200) sin volver a generar;
  - `smoke_prefab_assembler.ps1` 5/5 OK; `smoke_uzbloom_campaign.ps1` en el runtime 1.5: 8/8 OK.
- **Pendiente:** comprobar a mano el paso real por las estadísticas con teclado (con la ventana oculta, la prueba automática no puede pulsar una tecla).
- No se realizaron commits.

## 2026-12-02 — Limpieza de compilaciones de fases anteriores

- **Borrado, con autorización del responsable** (carpetas ignoradas por Git, unos 8 GB):
  - `build-runtime-phase0.1` … `build-runtime-phase1.2.9-v20` y `build-runtime-phase1.3-uzbloom-test`;
  - `build-bloom-phase1`, los siete `build-procedural-tests*` y `build-phase14`;
  - 110 registros `build-phase*.log`/`.err` de la raíz.
- **Conservado:**
  - `build-phase0-x64` (referencia obligatoria);
  - `build-bloom-phase124a` (motor actual), `build-phase15`, `build-phase15-tests` y `build-runtime-phase1.5`;
  - `build-runtime-phase1.3-uzbloom` y su `.zip`;
  - `build-phase127-reference`, `build-phase128-reference` y `build-phase129-reference` (datos de paridad de v20; el responsable decidió conservar los 19 GB);
  - después, también a petición del responsable, se borraron las carpetas pequeñas de corpus e historial `build-phase125` a `build-phase129` (unos 10 MB); `build-phase127/128/129-reference` siguen.
- Los guiones de pruebas de fases cerradas (`smoke_detail.ps1`, `smoke_combat.ps1`, `smoke_director.ps1` y otros) apuntan por defecto a ejecutables borrados; para repetirlos hay que pasarles `-RuntimeDirectory build-runtime-phase1.5`.
- Ningún archivo versionado cambió.

## 2026-12-02 — Cielo que se mueve y piezas de cielo (skybox)

- **Detectado por el responsable:** en los mapas procedurales no se movía el cielo, mientras que en BlooM sí (`sky1 = "YTEXTH63", 0.05`).
- **Opciones nuevas de `PROCINFO` en el generador `prefabs`:**
  - `skyspeed`: velocidad del cielo, en las unidades de `sky1` de MAPINFO;
  - `lightning`: relámpagos, 0 o 1;
  - `skybox`: probabilidad de que un mapa lleve una pieza de cielo.
  - Un valor no válido desactiva el modo procedural al cargar, no a mitad de partida.
- **Petición del responsable:** elegir unos sectores, decir «esto es el cielo», y que cada mapa lleve un cielo u otro. Se añade la categoría `skybox` (`PREFAB_SPEC.md`):
  - **Validador:** no lleva conectores y necesita una `SkyViewpoint` (9080).
  - **Ensamblador** (`PlaceSkybox`):
    - sortea una pieza al final de la generación y la pone a 1024 unidades al este del mapa, sin unirla a nada;
    - deja la cámara con tid 0 y quita lo que no es decoración;
    - el resto del mapa no cambia.
  - **Prefab Forge:**
    - tipo «cielo (skybox)»; los tipos se muestran ahora en castellano;
    - al elegirlo se desmarcan los conectores y se añade la cámara si falta;
    - el clic en una pared ya no crea conectores en esa pieza;
    - validador integrado recompilado.
- **`PROCINFO` de prueba y de `build-phase15/bloom-procinfo`:** `sky = "YTEXTH63"`, `skyspeed = 0.05`, `lightning = 0`, `skybox = 1`.
- **Verificado:** véase TESTING.md.
- No se realizaron commits.

## 2026-12-02 — Saltos en el modelo de navegación

- **Detectado por el responsable:** MAP07 de su proyecto (recortado de BLM01) era rechazado con `Unreachable`.
- **Causa:** el camino entre los conectores pasa por pasarelas de 3D floor que suben 32 unidades de golpe (40→99: de 72 a 104; 97→26/98: de 56 a 88). En BlooM esas subidas se hacen saltando: el jugador tiene `Player.JumpZ 10` y el salto está asignado a la tecla F. El validador solo admitía escalones de 24.
- **No hacía falta tocar la pieza:** se modela el salto, igual que se hizo con agacharse.
  - **`MapGeom`:** recibe `jumpHeight`; un escalón de hasta esa altura es camino si encima quedan 56 unidades libres.
  - **Opción `jump` de `PROCINFO`:** 32 por defecto (salto de Doom), entre 0 y 128.
  - **`PrefabEnv`, `AssembleOptions`, `CheckJson` y `uzb_check`** (validador integrado) llevan la altura de salto.
  - **`uzb_prefab`:** `check`/`json` aceptan `--jump`; `assemble`/`mass` la toman del `PROCINFO`.
  - **`AssemblerRecipe`** pasa a 2: los mapas cambian, y los guardados anteriores se rechazan en vez de cargarse sobre otro mapa.
- **Prefab Forge:** selector «Salto» (no / 32 Doom / 48 BlooM), 48 por defecto, que se recuerda entre sesiones.
- **`PROCINFO` de prueba y de `build-phase15/bloom-procinfo`:** `jump = 48`.
- No se realizaron commits.

## 2026-12-02 — PROCINFO y prefabs dentro de `bloom.pk3`

- A petición del responsable se añadieron a su `wads/bloom.pk3`, que no tenía PROCINFO:
  - `procinfo.txt`, copia de `build-phase15/bloom-procinfo/procinfo.txt`, con `sky`, `skyspeed`, `lightning`, `skybox` y `jump = 48`;
  - `prefabs/usuario/prefabs.wad`, la exportación de Prefab Forge de las 16:48, con 5 piezas.
- **Forma:** se añadieron entradas al archivo sin reescribir las demás (`zipfile`, modo de añadir). La comprobación del archivo da «correcto»: 25607 entradas.
- **Copia de seguridad previa:** `wads/bloom.pk3.copia-antes-procinfo`, ignorada por Git como todo `wads/`.
- **Verificado** con `build-runtime-phase1.5/uzbloom.exe`, solo `Doom2.wad` + `bloom.pk3`:
  - `-procgame 1 -seed 777`: «5 prefabs, 5 usable»; PE1M1 de 1410 sectores;
  - `+map BLM01`: el mapa original carga («Entryway To Grave»).
- No se realizaron commits.
- **Actualización 17:32:** `prefabs/usuario/prefabs.wad` se sustituyó por la nueva exportación del responsable (8 piezas, las 8 válidas con salto 48).
  - **Forma:** la entrada vieja era la última del archivo; se reescribió solo ese tramo final. La comprobación da «correcto», 25607 entradas y una sola copia de las piezas, idéntica a `prefabforge/prefabs.wad`.
  - **Prueba masiva** con el PROCINFO de `bloom.pk3` (64 semillas × 7 mapas): 448/448 verificados, 85,9 % al primer intento.
  - **Motor:** «8 prefabs, 8 usable»; PE1M1 de 2947 sectores; BLM01 sigue cargando.

## 2026-12-02 — Las piezas nuevas no salían al jugar

- **Detectado por el responsable:** jugando solo salían las piezas de siempre.
- **Causa:** `build-runtime-phase1.5/Jugar-MisPrefabs.bat` cargaba `prueba-mis-prefabs.pk3` detrás de `bloom.pk3`. Ese paquete lleva las 5 piezas viejas en la misma ruta (`prefabs/usuario/prefabs.wad`) y su propio PROCINFO, de 3 mapas, así que tapaba los dos ficheros de `bloom.pk3`: el último paquete cargado gana.
- **Comprobado en el motor** (semilla 777):
  - con los dos paquetes: «PROCINFO of prueba-mis-prefabs.pk3», «5 prefabs», mapa 1 de 3;
  - solo con `bloom.pk3`: «PROCINFO of bloom.pk3», «8 prefabs», mapa 1 de 7.
- **Arreglo:** el `.bat` carga solo `bloom.pk3`.
- **A tener en cuenta:** un paquete cargado después que lleve un WAD de prefabs con la misma ruta sustituye al anterior. Con rutas distintas, los dos se suman al catálogo.
- No se realizaron commits.

## 2026-12-02 — Prefab Forge: unir trozos de pared de cualquier largo

- **Detectado por el responsable:** «solo une líneas si las líneas son pequeñas». Ctrl+clic solo unía cuando la línea medía menos de 64; en una pared de 160 o más ofrecía partirla en lugar de unir.
- **Cambios:**
  - Ctrl+clic une los trozos rectos de cualquier largo y ya no parte nunca; partir pasa a Alt+clic.
  - Si no se puede unir, la barra de estado dice por qué (`chainWhy`): otra línea llega a ese vértice, el trozo siguiente es interior, tiene un especial, es de otro sector o hace esquina.
  - Corrección de un error anterior de `splitAt`: al partir una pared que ya era conector, el trozo sobrante seguía marcado como conector; ahora solo lo es el trozo de 128.
- **Prueba en Chrome sin ventana** (`cdp23.js`), con mapas de ejemplo:
  - Ctrl+clic en un trozo de 200 une 200 + 184 en una pared de 384;
  - Alt+clic en esa pared deja solo el conector 364→236;
  - en una sala partida en dos sectores, Ctrl+clic explica que hace esquina por un extremo y que por el otro llega la línea interior;
  - sin errores de consola.
- No se realizaron commits.

## 2026-12-03 — Paredes marcadas seguidas: un solo conector

- **Detectado por el responsable:** Ctrl+clic «no funciona». Unir solo es posible en 1 de cada 8 trozos cortos de sus piezas: en el resto, una línea interior llega al punto de unión (otro sector pegado a la pared). Además, una pared de 128 en dos trozos de 64 marcados podía abrirse por un solo trozo en el juego.
- **Decisión del responsable:** los trozos seguidos marcados se comportan como un solo conector, todos pared, abiertos o puerta a la vez.
- **Motor:**
  - **`MakePrefab`** agrupa las líneas marcadas en filas rectas: mismo sentido, vértice compartido, una sola cara. `Connector::lines` guarda los trozos; `line` es el trozo del centro, que da sector, alturas y textura. Es puerta si algún trozo lo es. La comprobación de las 32 unidades por fuera excluye toda la fila.
  - **`BuildJoint`** corta y abre cada trozo que cubre la abertura.
  - **`jointLines`** guarda todas las líneas abiertas, también para las puertas con llave que se desbloquean.
  - **`CheckJson`** añade `groups`.
  - **`AssemblerRecipe`** pasa a 3.
- **Prefab Forge:**
  - un clic cambia la fila entera (`rowOf`);
  - la etiqueta indica «un solo conector de N trozos seguidos»;
  - la información del validador va por conector (`connIdx`, `connLines`);
  - una fila cuenta como un conector;
  - si Ctrl+clic no puede unir, sugiere marcar los trozos.
- **Piezas del responsable:** sin tocarlas, ya forman filas MAP01 (95, 97, 123, 216, 946), MAP04 (194, 197), MAP06 (186, 187, 188) y MAP07 (9, 11, 36).
- No se realizaron commits.

## 2026-12-03 — Pendientes por vértice al subir o bajar una pieza

- **Detectado por el responsable** con capturas: unas pendientes del suelo no se adaptaban como el resto de la pieza.
- **Causa:** BlooM hace esas pendientes con cosas 1504 (altura del suelo en el vértice donde están; 147 en MAP01). El motor toma su altura como absoluta (`src/maploader/slopes.cpp:259`, `vt_heights[0][i] = mt->pos.Z`). `Instance` movía los sectores con `dz`, pero no esas cosas, así que la pendiente quedaba torcida en las piezas que el ensamblador sube o baja para igualar suelos.
- **Arreglo** (`prefab.cpp`, `Instance`): las cosas 1504 y 1505 suman `dz` a su altura. Las 9500–9503, 1500 y 1501 son relativas al plano del sector y no cambian.
- **Verificado:**
  - `TestVertexHeightThings`: con `dz` de +40, 1504 pasa de 64 a 104 y 1505 de 200 a 240; los objetos normales conservan su altura sobre el suelo; la cosa sigue exactamente sobre su vértice tras girar y mover;
  - 4 mapas montados con las piezas del responsable (semillas 777, 1, 2 y 3): las 441 cosas 1504 están sobre su vértice, con las mismas alturas sobre el suelo que en las piezas;
  - `smoke_prefab_assembler.ps1`: 5/5 OK.
- No se realizaron commits.

## 2026-12-03 — Puertas solo donde las marca el autor

- **Detectado por el responsable:** aparecían puertas en conectores que había marcado como abiertos.
- **Causas:**
  - la opción `doors` (0,3 en su PROCINFO) ponía puerta al azar en juntas abiertas;
  - un conector abierto se unía con uno de puerta y la junta era puerta;
  - las cerraduras de las llaves iban en cualquier junta del camino a la salida.
- **Decisiones del responsable:** «abierto» nunca lleva puerta; las cerraduras solo van en puertas marcadas, y sin ellas el mapa no tiene llave; abierto y puerta no se unen nunca.
- **Cambios** (`prefab_assembler.cpp`):
  - la junta es puerta solo si un conector es `door`;
  - `TryAttach` exige el mismo tipo en los dos lados, salvo en las piezas que genera el ensamblador (pasillos y cuartos de salida, `source == "uzbloom"`), que se adaptan;
  - las cerraduras se reparten entre las juntas de puerta del camino (no la primera);
  - `doors` ya no se usa, pero se sigue aceptando;
  - `AssemblerRecipe` pasa a 4.
- **Verificado:**
  - `prefab_tests.exe` pasa, con la nueva `TestDoorsAsMarked`: un catálogo de conectores abiertos con `doors = 1` da 40/40 mapas verificados, 0 líneas de puerta y 0 llaves;
  - el catálogo de prueba, con algunos lados de puerta, da 450/450 verificados y 749 cerraduras;
  - las piezas del responsable (todas abiertas) dan 448/448 verificados, 0 puertas y 0 llaves;
  - `smoke_prefab_assembler.ps1`: 5/5 OK.
- No se realizaron commits.

## 2026-12-03 — Opción `repeat`: mapas variados antes que grandes

- **Petición del responsable:** que no se repitan salas; prefiere mapas pequeños y variados a mapas grandes con piezas repetidas.
- **Opción nueva de `PROCINFO`, `repeat`:** cuántas veces puede salir la misma pieza en un mapa (0 = sin límite, el comportamiento anterior).
  - `Builder::Available`/`Unused` filtran los candidatos en `TryAttach`.
  - El objetivo de salas se limita a las piezas distintas (× `repeat`) más la sala de salida, así el mapa no se rechaza por «pocas salas».
  - Las piezas que genera el ensamblador no cuentan.
  - Con 0, el mapa no cambia.
- **Informe:** el resumen de cada mapa lista las piezas usadas (`pieces MAP01 MAP07…`, `AssembleStats::pieces`).
- **Verificado:**
  - `TestRepeat`: con el catálogo de prueba, sin la opción algún mapa repite; con `repeat = 1`, ninguno de 60 repite y los 60 se verifican;
  - piezas del responsable, PROCINFO de BlooM, 64 × 7: con `repeat = 0` se verifican 448/448, con 8,6 salas de media y piezas repetidas (por ejemplo MAP05 ×6); con `repeat = 1` se verifican 448/448, todos al primer intento, con 5,4 salas de media y sin repetir;
  - motor, solo `bloom.pk3`, semilla 777: «pieces MAP01 MAP07 MAP08 MAP03»;
  - BLM01 carga; `smoke_prefab_assembler.ps1`: 5/5 OK.
- **PROCINFO** de `build-phase15/bloom-procinfo` y dentro de `wads/bloom.pk3`: `repeat = 1`. Se reescribieron las dos últimas entradas del archivo, el PROCINFO y las piezas; la comprobación da «correcto», con 25607 entradas.
- No se realizaron commits.

## 2026-12-03 — Prefab Forge: línea de salida, sectores cerrados y colección plegable

- **Piezas nuevas del responsable rechazadas:** MAP09 y MAP12 son salas de salida sin línea de salida, y MAP11 tiene conectores aislados.
- **Causas:**
  - en BlooM la salida y muchas puertas las manejan scripts ACS, que el recorte quita;
  - quedan sectores cerrados (techo en el suelo) que nada abre, y la salida desaparece.
- **Herramientas nuevas:**
  - **«línea de salida»** en la lista de marcas: un clic convierte una pared en interruptor `Exit_Normal` (243, de usar) o una línea de paso en salida al cruzar; otro clic la quita; la pieza pasa a `user_role "exit"`.
  - **Botón «Convertir en puertas los sectores cerrados que nada abre»** (`closedSectors`/`makeDoors`): `Door_Raise` sobre la etiqueta del sector (nueva si no tiene), de usar y repetible. Repite hasta que no queden cerrados y sustituye, con aviso, las acciones encadenadas de otras líneas (no las estructurales ni las de salida).
  - **Colección:** desplegable con el estado de cada pieza, ◀ ▶, «Abrir», «Quitar» con confirmación, y secciones del panel derecho plegables.
- **`uzb_prefab explain`:** acepta `--jump` y muestra dónde se corta el camino desde cada conector aislado.
- **Prueba en Chrome con una copia del proyecto:**
  - MAP12, con la línea de salida: válido;
  - MAP09, con línea de salida y puertas: válido;
  - MAP11: las puertas unen los conectores 1, 15 y 54, pero el 725 sigue aparte (líneas «blocking» y desniveles de 72 a 112, probablemente un ascensor de script; las dos zonas se unían por fuera del recorte);
  - colección: 13 piezas con ✓/✗, navegación y plegado sin errores de consola.
- No se realizaron commits.

## 2026-12-03 — Prefab Forge: elegir líneas en la vista 3D

- **Petición del responsable:** seleccionar líneas desde la vista 3D y actuar sobre ellas, por ejemplo marcar la salida.
- **Selección (`pick3D`):**
  - el rayo de la cámara (cruz central) contra cada línea: una pared cuenta entre su suelo y su techo, y una línea de dos caras por sus partes de arriba y de abajo;
  - por la abertura solo si tiene especial o con Mayús;
  - la más cercana queda resaltada (`marks.pick` tiñe sus paredes).
- **Uso:** con el ratón capturado, un clic elige. Las teclas 1 (conector), 2 (salida), 3 (unir o quitar especial) y 4 (abrir 128) usan las mismas funciones que la vista cenital; 0 suelta la línea. La barra describe la línea elegida.
- **Prueba en Chrome sin ventana** (`cdp30.js`) con una sala de prueba:
  - la cruz se ve y elige la pared este al mirar al este;
  - 1 → abierto, 1 → puerta, 2 → salida (especial 243), 2 → la quita, 0 → suelta;
  - mirando al suelo no elige nada;
  - sin errores de consola.
  - **Límite:** la captura real del ratón no se puede probar sin ventana; el clic se probó llamando a `pick3D`.
- No se realizaron commits.

## 2026-12-03 — Prefab Forge: convertir un escalón en ascensor

- **MAP11 del responsable** (guardado a las 14:34): desde la sala hexagonal no se volvía al pasillo de abajo. La línea 11 separa un sector a 40 de uno a 152 (112 de desnivel); en BLM01 era un ascensor movido por un script ACS que el recorte quitó.
- **Nuevo:** Ctrl+clic en una línea de dos caras sin especial, entre sectores con más de 24 de desnivel, ofrece «convertir el sector N en ascensor» (`liftOf`/`makeLift`). Le pone `Plat_DownWaitUpStay` (62) sobre la etiqueta del sector alto (nueva si no tiene), de usar y repetible. El validador ya trata el 62 como movimiento.
- **Verificado** en Chrome con una copia del proyecto: MAP11 pasa de 2 errores `Unreachable` a válido.
- No se realizaron commits.

## 2026-12-03 — FASE 1.6, parte 1: eventos aleatorios con ACS

- **Autorización del responsable:** la FASE 1.6 (ACS en la partida procedural): parte 1, eventos aleatorios; parte 2, scripts propios de cada pieza. También la instalación de ACC. Registrada en `AGENTS.md`.
- **ACC 1.60** oficial de ZDoom (`acc-1.60-win32.zip`, SHA-256 `d70c633f…606a15f`), en `build-phase16/acc`, ignorada por Git.
- **Opciones de `PROCINFO`:** `events` (`guion:peso[:mapa mínimo]`), `eventchance` y `eventspots` (`AssembleOptions::events`).
- **`Builder::PlaceEvents`** coloca, tras las cosas y antes del cielo:
  - en salas al azar (no la de inicio ni las generadas), un `UZBEventTrigger` (32743) en el sector de entrada, con `ACS_Execute` por nombre (`arg0str`) y argumentos tid de puntos, etiqueta de sala y nivel;
  - los puntos 9001 con ese tid;
  - la etiqueta en los sectores de la sala.
  - Sin `events` no consume azar: los mapas no cambian.
  - El informe dice «events …».
- **`uzbloom.pk3`:**
  - clase `UZBEventTrigger` en `zscript/uzbloom/procedural.zs` (un `SecActEnter` que borra su especial al ejecutarlo);
  - número 32743 en `mapinfo/common.txt`;
  - biblioteca `uzbevents` (`src/procedural/acs/uzbevents.acs` → `filter/game-doomchex/acs/uzbevents.o`, con `loadacs.txt`) con `UZB_Ambush`, `UZB_Quake`, `UZB_QuakeAmbush` y `UZB_Swarm`.
- **PROCINFO de BlooM** (copia y `bloom.pk3`): `events = "UZB_Ambush:4,UZB_Quake:1,UZB_QuakeAmbush:2:2,UZB_Swarm:1:3"`, `eventchance = 0.35`, `eventspots = 4`.
- **Verificado:**
  - `TestEvents`: 30 mapas verificados y deterministas; cada disparador lleva su guion por nombre, puntos, etiqueta de sala y nivel; el evento de mapa mínimo 5 no sale en el mapa 2; sin la opción no hay eventos;
  - motor con una sonda (`EventHandler`) y eventos en todas las salas, semilla 777: 2 disparadores; el primero se ejecuta y queda sin especial (no se repite); los dos juntos pasan de 37 a 45 monstruos (dos oleadas de 4) y hay 9 puntos de mapa;
  - `bloom.pk3` solo, semilla 31: «events UZB_Ambush»;
  - BLM01 y MAP01 de Doom II cargan; `smoke_prefab_assembler.ps1`: 5/5 OK.
- No se realizaron commits.

## 2026-12-03 — Anchos exactos y textura de los conectores sin usar

- **Petición del responsable:** un conector de 64 solo con otro de 64 y uno de 128 solo con otro de 128 (otros anchos, con cualquiera); y los conectores que no se unen deben llevar la textura de la pared de al lado, con el desplazamiento continuado.
- **Opción `exactwidths`** de `PROCINFO` (`AssembleOptions::exactWidths`): si un lado está a 2 unidades o menos de un ancho de la lista, el otro debe estar en el mismo ancho. Las piezas que genera el ensamblador se adaptan. Las piezas del responsable tienen conectores de 126 y 127 que cuentan como 128.
- **`FindWallSource`/`MatchWalls`** (`prefab.cpp`):
  - la pared que continúa una línea de una cara, hacia atrás o hacia delante, saltando las líneas por sellar;
  - copia textura, desplazamiento horizontal continuado, desplazamiento vertical, escala, luz y anclaje.
  - `BuildGeometry` las aplica a los trozos de conector que quedan de pared (sin usar, o el resto junto a una junta) y a las líneas `user_cut`.
  - `Connector::wall` (paredes de la junta) toma la textura de la pared vecina.
- **Prefab Forge:**
  - marca `user_cut` al recortar un borde abierto (textura provisional STARTAN3);
  - al abrir un proyecto o cargar una colección, marca las paredes STARTAN3 de una cara (piezas anteriores, `markCutEdges`);
  - validador integrado recompilado.
- **`AssemblerRecipe`** pasa a 5.
- **Verificado:**
  - `TestWidthsAndWalls`: la pared sellada pasa a WALL0 con desplazamiento 259 y la junta usa WALL0; sin la opción, la sala de 64 se une con salas de 128 y, con `64,128`, nunca en 20 semillas;
  - piezas del responsable con `exactwidths`: 448/448 verificados; con los bordes marcados, 0 paredes STARTAN3 de 436 a 672 en 4 mapas (antes, 33 a 37);
  - `smoke_prefab_assembler.ps1`: 5/5 OK.
- **`bloom.pk3`:** el responsable lo editó a las 14:48. Sustituyó `prefabs/usuario/prefabs.wad` por `prefabs/prefabs.wad` (13 piezas, sin marcas) y se creó un `.bak`. No se tocó en ese momento (ver la entrada siguiente).
- No se realizaron commits.

## 2026-12-03 — Piezas del responsable reexportadas y paredes de tramos largos

- **Petición del responsable:** «hazlo tú todo»: reexportar las piezas con los bordes marcados y actualizar `bloom.pk3`.
- **Reexportación.** Se abrió `prefabforge/blm01.pfproj` en Prefab Forge (Chrome sin ventana, `openProject`, que aplica `markCutEdges`).
  - Resultado: 13 piezas, todas válidas, con 97 bordes `user_cut`.
  - Las piezas son idénticas a las de `bloom.pk3` salvo esas marcas.
  - Se guardaron el proyecto y `prefabforge/prefabs.wad`.
  - Copias previas: `wads/bloom.pk3.antes-anchos` y, en el directorio temporal de la sesión, el proyecto y el WAD anteriores.
- **`bloom.pk3`:**
  - `prefabs/prefabs.wad` sustituido;
  - en su `procinfo.txt`, `config "exactwidths" = "64,128"` tras `repeat`;
  - mismas 25.608 entradas, misma compresión y `testzip` correcto.
- **Fallos encontrados con esas piezas.** Quedaban de 4 a 39 paredes STARTAN3 en 6 de 13 mapas. Tres causas:
  - la búsqueda de la pared vecina se detenía a los 16 pasos, y MAP01 tiene tramos de hasta 28 bordes recortados;
  - MAP11 tiene un contorno cerrado de 31 bordes recortados que cruza 22 sectores (escalones) y no continúa ninguna pared;
  - `Connector::wall` podía tomar como vecina un borde recortado, y las paredes laterales de la junta salían STARTAN3.
- **Corrección** (`prefab.cpp`):
  - `FindWallSource` recorre el tramo entero mediante un índice de vértices, deteniéndose si vuelve a una línea ya vista.
  - En `MatchWalls`, un contorno sin pared toma la textura de pared más usada (por longitud) en todos los sectores del contorno. Si no hay ninguna, toma la de los escalones (texturas baja y alta); si tampoco, la más usada del mapa. El desplazamiento sigue continuado a lo largo del contorno.
  - `Connector::wall` salta los bordes `user_cut`.
  - `AssemblerRecipe` sigue en 5 (introducida hoy para este mismo cambio; el catálogo nuevo ya cambia el digest de los guardados).
- **Verificado:**
  - `prefab_tests`: pasan, con dos casos nuevos en `TestWidthsAndWalls` (tramo de 64 líneas selladas → WALL0 con desplazamiento 1539; pilar cerrado → WALL3 con desplazamientos 0/128/256/384);
  - `uzb_prefab assemble` con el `PROCINFO` de `bloom.pk3`: 0 paredes STARTAN3 en 41 semillas;
  - `mass`: 448/448 verificados, deterministas;
  - las paredes de una cara sin textura (10 a 17 por mapa) vienen de las piezas originales (MAP01 a MAP04);
  - `smoke_prefab_assembler.ps1`: OK;
  - `uzbloom.exe -file wads/bloom.pk3 -procgame 1 -seed 777`: 13 prefabs, 13 usables; PE1M1 verificado; 0 STARTAN3 en el mapa exportado;
  - motor copiado a `build-runtime-phase1.5`; validador WebAssembly de Prefab Forge recompilado.
- No se realizaron commits.

## 2026-12-03 — Prefab Forge 0.7: interfaz Forge y editor de mapas, etapa 1

- **Petición del responsable:** convertir Prefab Forge en un editor de mapas al estilo de Ultimate Doom Builder sin perder lo que ya hace con prefabs. El motivo: cambiar la textura STARTAN de BLM01 sin perder las propiedades del prefab, cosa que no se puede hacer con un editor normal.
  - Elegido: primero el editor (los scripts de la parte 2 de la FASE 1.6 quedan en pausa). Etapa 1: propiedades y texturas.
  - Pedido también:
    - la validación abajo, como consola;
    - un botón de ayuda con un manual y ninguna explicación dentro del programa;
    - la estética de las herramientas Forge (colores, letra, disposición y menús de `modeler_forge.html`).
- **Implementado** en `prefabforge/index.html` (sigue siendo un solo archivo; el validador WebAssembly no cambia y `build_prefab_wasm.py` sigue pudiendo sustituirlo):
  - **Interfaz Forge:** barra de arriba con iconos, lateral con cinco paneles en acordeón, consola de validación abajo, barra de estado, avisos breves y manual modal (F1) en castellano y en inglés.
  - **Modos de edición:** prefab (el de siempre), vértices, líneas, sectores y cosas, con selección por clic, Mayús, Ctrl y rectángulo.
  - **Ventana de propiedades:** líneas, caras, sectores, cosas y vértices, más una pestaña con los campos UDMF en bruto. Con varios elementos solo se escriben los campos que se tocan.
  - **Navegador de texturas** con miniaturas de los recursos cargados, y **reemplazo de texturas** en la pieza o en toda la colección.
  - **«Texturizar bordes de corte»:** pone a cada borde de corte la textura de la pared ordinaria más cercana.
  - **Edición en 3D:** elegir superficie, copiar y pegar textura, desplazamientos, alturas y luz.
- **Conservación del prefab:**
  - Todo cambio se escribe en los bloques UDMF de la pieza. Las marcas (`user_conn`, `user_cut`, cosas 32740-32743 y campos `user_*`) se conservan, salvo una: poner a mano una textura media en la cara frontal de un borde de corte le quita `user_cut`, porque el autor eligió esa pared.
  - Cada cambio se puede deshacer, y la pieza se vuelve a validar sola.
- **Recordatorio:** los bordes de corte (STARTAN3 en BLM01) ya se sustituyen en la partida por la textura de la pared vecina (`MatchWalls`). Por eso STARTAN3 solo se ve en el editor, salvo que se quite la marca.
- **Copia previa:** el `index.html` anterior está en `build-phase16/copias/index.antes-editor.html` (carpeta excluida de Git).
- **Verificado** en Chrome sin ventana, con 53 comprobaciones correctas y sin errores de consola (detalle en [TESTING.md](TESTING.md)).
- **Pendiente:** la prueba del responsable. No se realizaron commits.

## 2026-12-04 — Prefab Forge 0.8: editor de mapas, etapa 2 (geometría)

- **Petición del responsable:**
  - elegir, mover, añadir y quitar uno o varios sectores, líneas y vértices;
  - que `Esc` en una ventana como las propiedades la cierre y vuelva al editor;
  - que `Q` deje moverse en la vista 3D sin hacer clic.
- **Implementado** en `prefabforge/index.html`. El editor nuevo está en un tercer bloque de código, `geo.js`, que se monta tras `editor.js` con `build.py`.
  - **Mover** con el ratón: lo elegido se ajusta a una rejilla de 1 a 256 (`[` y `]`; `Mayús`: sin rejilla). En modo sectores se mueven también las cosas de dentro.
    - Al soltar, lo que queda encima se une: vértices coincidentes, vértice sobre línea (la parte) y líneas superpuestas (pasan a una de dos caras).
  - **Dibujar:**
    - líneas con `D`, rectángulos con `R`;
    - los puntos se pegan a vértices, a líneas y a la rejilla.
  - **Cómo se asignan los sectores al dibujar:** se recorren las caras del grafo de líneas, como en los editores clásicos.
    - Un área cerrada en el vacío es un sector nuevo, copia del vecino sin etiqueta ni especial.
    - Un área dentro de un sector es una copia de ese sector.
    - Si las partes cubren todo el sector, la mayor conserva el sector original.
    - Las caras de líneas existentes que quedan dentro de un sector nuevo pasan a él.
  - **Insertar** (`Insert`): vértices, que parten la línea, y cosas.
  - **Borrar** (`Supr`):
    - un vértice con dos líneas las une;
    - una línea entre dos sectores los une en uno;
    - un sector se quita con sus paredes y sus cosas, menos la 32740.
  - **Mantenimiento automático:** se eliminan las caras, vértices y sectores que la operación deja sin uso, se renumeran las referencias y se ajustan las banderas de una o dos caras. Las líneas que pasan a dos caras pierden `user_conn` y `user_cut`.
  - **Deshacer** también en el mapa de origen (pila propia, hasta que se cambia de mapa). Si una operación falla, se revierte.
  - **Ventanas:** la última abierta queda encima y `Esc` cierra solo esa. Antes, con el navegador de texturas abierto desde las propiedades, `Esc` cerraba las propiedades y dejaba el navegador abierto.
  - **3D:** `Q` pide capturar el ratón en la misma pulsación. Al cerrar una ventana en 3D, o al pulsar `W A S D`, se vuelve a pedir.
  - **Manual:** apartado 9 nuevo, «Editar la geometría», y atajos actualizados en castellano y en inglés.
- **Límite:** al mover, las líneas que se cruzan sin tocarse en un vértice no se parten.
- **Copias:**
  - la versión 0.7 está en `build-phase16/copias/index.0.7.html`, reconstruida desde sus fuentes, con el mismo número de caracteres que la publicada;
  - las fuentes y las pruebas de la 0.8 están en `build-phase16/copias/forge-fuentes`.
- **Verificado** con 94 comprobaciones correctas en Chrome sin ventana (detalle en [TESTING.md](TESTING.md)).
- **Pendiente:** la prueba del responsable. No se realizaron commits.

## 2026-12-04 — Prefab Forge 0.9: controles de Ultimate Doom Builder

- **Petición del responsable:** «quiero que a la hora de mover editar y seleccionar sectores vertices y linedefs se haga de la misma manera que ultimate doom builder; el programa de referencia ha de ser este».
- **Referencia:** la configuración de serie de UDB (`udb.default.cfg`) y su código (`BaseClassicMode.cs`, `DragGeometryMode.cs`, los modos de vértices, líneas, sectores y cosas, `DrawGeometryMode.cs`). Se copia el flujo de trabajo, no recursos ni marca de UDB.
- **Implementado** en `prefabforge/index.html`, con un cuarto bloque de código (`udb.js`) tras `editor.js` y `geo.js`:
  - **Ratón:** el botón izquierdo elige (clic o rectángulo, con `Mayús`, `Ctrl` y las dos); el derecho edita (propiedades, mover, dibujar o añadir una cosa); el central pinta la selección; `Espacio` desplaza la vista. El doble clic ya no hace nada fuera del modo prefab.
  - **Teclas:** `Ctrl+D`, `Ctrl+Mayús+D`, `Insert`, `Supr` (borrar), `Retroceso` (disolver), `J`/`Mayús+J`, `F`/`Mayús+F`, `E` (editar la selección), `Ctrl+C`/`X`/`V`, `Ctrl+Y`, `C`, `Inicio`, `W`.
  - **Semántica de UDB:**
    - Un elemento sin elegir se edita o se arrastra solo y la selección queda vacía.
    - Dibujar vacía la selección al empezar y al terminar.
    - Borrar y disolver siguen a UDB: vértice con dos líneas que se unen; triángulo que no se aplasta; línea que al disolverse une los sectores de sus lados (queda el mayor); sector que deja sus paredes compartidas como paredes de una cara del vecino, con su textura superior o inferior como media.
    - Unir conserva las propiedades del primer sector elegido.
  - **Pegado al mover:** a un vértice quieto a menos de 20 píxeles, si no a una línea en los cruces de la rejilla, si no a la rejilla; `Mayús` y `Ctrl` los quitan. Al soltar, las líneas que se cruzan se parten (era un límite de la 0.8).
  - **Rampas por plano:** los planos (`floorplane_*`, `ceilingplane_*`) de los sectores que se mueven enteros se transforman al moverlos, al girarlos o estirarlos con `E` y al pegarlos. Sin esto, MAP08 de BLM01 quedaba inválido al girarlo.
  - **Rehacer** en las piezas y en el mapa de origen; `Esc` y deshacer devuelven el texto UDMF exacto.
  - **Manual:** apartados 8 y 9 rehechos y tabla de atajos en castellano y en inglés.
- **Límites:** pegar cosas en modo sectores, los botones de espejo de la caja de edición y las alturas con `Ctrl`/`Mayús` y la rueda no están.
- **Copias** (fuera de Git): `build-phase16/copias/index.0.8.html` reconstruida desde sus fuentes, `index.0.9.html` y `forge-fuentes-0.9`.
- **Verificado** con 128 comprobaciones correctas en Chrome sin ventana (detalle en [TESTING.md](TESTING.md)).
- **Pendiente:** la prueba del responsable. No se realizaron commits.

## 2026-12-04 — Prefab Forge 1.0: editor de scripts ACS

- **Petición del responsable:** «quiero que también incluyas un editor de código de la misma manera que ultimate doom builder para poder editar los acs de los prefabs o mapas en general y poder compilarlo también». Conforme a lo decidido para la parte 2 de la FASE 1.6, se compila dentro de Prefab Forge.
- **Compilador:**
  - ACC 1.60 (oficial de ZDoom, ya autorizado en `build-phase16/acc`) compilado a WebAssembly con Emscripten mediante `src/procedural/tests/build_acc_wasm.py`.
  - Un módulo de un solo archivo con los `z*.acs` dentro. Cada compilación crea una instancia nueva, porque ACC guarda estado global y termina con `exit()`.
  - El script añade al módulo los nombres de las funciones internas de ACC, leídos de su tabla de `symbol.c`, para colorearlas y completarlas.
- **Licencia de ACC:**
  - El código de ACC procede del de Raven Software, publicado en 1999 con una licencia restrictiva, incompatible con la GPL. A diferencia de Heretic y Hexen, nunca se volvió a publicar con licencia GPL. El repositorio de ZDoom no incluye licencia.
  - Por eso el módulo no se incrusta en `prefabforge/index.html` ni se versiona: se genera en `build-phase16/acc/web/uzb-acc.js` y se copia a `prefabforge/uzb-acc.js`, excluido en `.gitignore`.
  - La página lo busca a su lado (`PrefabForge.bat` lo sirve), después en `build-phase16`, y si no, lo pide una vez y lo guarda en IndexedDB.
  - **Pendiente:** decidir cómo se distribuye a terceros.
- **Editor** (quinto bloque de código, `acs.js`):
  - **Pestañas:** el `SCRIPTS` del mapa de origen, los scripts de la pieza activa y archivos `.acs` (nuevo, abrir, guardar).
  - **Escritura:** colores, autocompletado, pista de argumentos, sangrado, buscar y reemplazar, ir a línea, lista de scripts y `F2` al ZDoom wiki.
  - **Compilación** con `F9`, con errores enlazados a su pestaña y su línea.
  - **Atajos de UDB** según su manual (`w_scripteditor.html`): `Ctrl+O`, `Ctrl+S`, `Ctrl+Espacio`, `Ctrl+F`, `F3` y `F2`, y `F10` para abrirlo (`builder_openscripteditor = 121`).
  - **Atajos propios:** `F9` compila y `Ctrl+G` va a una línea.
  - **Teclado:** el manejador de teclas del mapa trata el editor como una ventana más, así que no actúa mientras se escribe.
- **Datos:**
  - Los scripts de cada pieza van en el proyecto (`scripts`, solo el texto) y en `prefabs.wad`: `TEXTMAP`, `BEHAVIOR`, `SCRIPTS` y `ENDMAP`. El `BEHAVIOR` se compila al exportar.
  - «Exportar mapa» escribe el mapa de origen como WAD UDMF con `TEXTMAP`, `BEHAVIOR`, sus otros lumps (sin nodos, `REJECT` ni `BLOCKMAP`) y `SCRIPTS`.
  - El motor sigue ignorando `BEHAVIOR` y `SCRIPTS` de las piezas ([PREFAB_SPEC.md](PREFAB_SPEC.md)); ejecutarlos es la parte 2 de la FASE 1.6, en pausa.
- **Manual:** apartado 17 nuevo y referencias en los apartados 2, 15 y 16, en castellano y en inglés.
- **Copias** (fuera de Git): `build-phase16/copias/index.1.0.html` y `forge-fuentes-1.0`.
- **Verificado** (detalle en [TESTING.md](TESTING.md)):
  - el módulo da el mismo objeto, byte a byte, que `acc.exe` 1.60 y que el `BEHAVIOR` original de los 14 mapas de `bloom.pk3`;
  - 187 comprobaciones correctas en Chrome sin ventana;
  - `uzb_prefab` da los mismos veredictos a un `prefabs.wad` con y sin los lumps de scripts.
- **Pendiente:** la prueba del responsable. No se realizaron commits.

### Prefab Forge 1.0: piezas con namespace "dsda" (2026-12-04)

- **Observado por el responsable:** la pieza MAP01 salía RECHAZADA con `BadNamespace: namespace "dsda" (se espera zdoom)`.
- **Causa** (verificado): en `wads/bloom.pk3`, `prefabs/prefabs.wad` tiene MAP01 con `namespace = "dsda"` y las otras 12 con `"zdoom"`. El responsable la había editado en Ultimate Doom Builder, que escribe el namespace de la configuración de juego elegida (DSDA-Doom). Prefab Forge la cargó así al ofrecer la colección del PK3. El validador solo acepta `"zdoom"` y `"gzdoom"` (`prefab.cpp`).
- **Arreglo en Prefab Forge:**
  - al cargar piezas (colección de un WAD/PK3 o proyecto), las de `"dsda"` pasan solas a `"zdoom"`, porque ese dialecto usa los mismos campos; la pieza lo anota y sale un aviso;
  - con otro namespace (`"doom"`, `"hexen"`…, donde las acciones se numeran distinto) solo se ofrece un botón en la consola de validación, que se puede deshacer;
  - manual, apartado 14.
- **Pendiente:** el `prefabs.wad` de `bloom.pk3` sigue con `"dsda"` en MAP01 hasta que se exporte de nuevo desde Prefab Forge y se sustituya; en la partida el motor rechaza esa pieza.
- **Verificado** con `cdp40.js` (11 correctas) sobre ese `prefabs.wad` y la batería completa (198 correctas, ninguna fallida). No se realizaron commits.
