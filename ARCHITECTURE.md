# Arquitectura de UZBloom

## Base auditada

### Ensamblador de prefabs de FASE 1.5

Módulo `src/procedural/prefab/`, sin dependencias del motor (lo compilan también las herramientas de `src/procedural/tests`):

- [prefab_udmf.cpp](src/procedural/prefab/prefab_udmf.cpp): lee y escribe TEXTMAP conservando todos los campos, conocidos o no, y el contenedor PWAD.
- [prefab_specials.cpp](src/procedural/prefab/prefab_specials.cpp): tabla de especiales (números de `actionspecials.h`) con el significado de cada argumento (tag, ID de línea, TID, polyobject, script), su efecto para la progresión (puerta, movimiento, teletransporte, salida, script de la pieza) y los no admitidos (FraggleScript, portales estáticos).
- [prefab_acs.cpp](src/procedural/prefab/prefab_acs.cpp) (FASE 1.6, parte 2): lee el directorio de scripts de un `BEHAVIOR` (ACS0, ACSE, ACSe y la cabecera de ACC 1.60) sin el motor, y define `AcsCopy`: los números de la pieza y los de cada copia (etiquetas, ID de línea, TID, polyobjects, scripts y nombres). `Instance` crea una copia por cada pieza con scripts y el ensamblador las publica en `AssembleResult::acs`.
- [prefab_geom.cpp](src/procedural/prefab/prefab_geom.cpp): modelo del mapa UDMF. Localiza sectores, comprueba cruces y contornos, y explora la progresión (`Explore`/`ExploreFrom`) con espacios verticales por sector (3D floors sólidos), agua nadable, pendientes (`Plane_Align`, planos, alturas de vértice), puertas, ascensores, teletransportes, llaves y salidas; nunca pasa por sectores mortales.
- [prefab.cpp](src/procedural/prefab/prefab.cpp): ficha, conectores, huecos y puntos de cada prefab, validador con los códigos de [PREFAB_SPEC.md](PREFAB_SPEC.md), sectores de control trasladables y copia transformada (`Instance`): giro de 90°, traslación, altura, flats alineados (`hw_flats.cpp`), planos, ángulos y renumeración de tags, IDs de línea y TID según la tabla de especiales.
- [prefab_assembler.cpp](src/procedural/prefab/prefab_assembler.cpp): crecimiento sin solapes (rejilla de segmentos, 8 unidades de separación, contornos), juntas de 16 unidades (paso, puerta o puerta con llave), pasillos y cuartos de salida generados a medida, llaves por regiones de progresión real, población, zonas de material, decoración (grupos de actores e islas), overlays de pared con campo de intensidad y verificación final del mapa. Sus decisiones salen de un SplitMix64 propio derivado de la semilla, el mapa, la receta y el número de intento.

En el motor, [proc_campaign.cpp](src/procedural/proc_campaign.cpp) acepta `generator = "prefabs"`, lee el catálogo de `prefabs/*.wad` (`EnsureCatalog`, una vez por proceso), clasifica los tipos de cosa con `DoomEdMap` (monstruo, objeto, llave, inicio; un `RandomSpawner` es lo que suelta), genera cada mapa en el hilo principal (milisegundos) y lo publica como PWAD UDMF en memoria por el mismo camino que los mapas v20 (`FindCampaignMap`, `P_CheckMapData`). El jefe del episodio se coloca como en v20. El digest de los guardados incluye la receta del ensamblador y el del catálogo. Las cosas de marcado 32740–32742 son actores de `uzbloom.pk3` que desaparecen al aparecer. Herramientas: `uzb_prefab` (check, assemble, mass, explain, fix), `prefab_tests`, `make_prefab_sample.py`, `cut_prefabs.py` y `smoke_prefab_assembler.ps1`.

### Scripts de las piezas en el motor (FASE 1.6, parte 2)

- [proc_campaign.cpp](src/procedural/proc_campaign.cpp) guarda las copias con scripts de cada mapa generado (`GeneratedMap::acs`) y las da por nombre de mapa (`CampaignAcsCopies`).
- `MapLoader::LoadLevel` llama a `FBehaviorContainer::LoadPrefabCopies` justo antes de `LoadDefaultModules`: un `FBehavior` por copia, leído de memoria (`Init` con un `FileReader` de memoria y sin número de lump, así que no se deduplica), con nombre `UZBPnnnn`. `FBehavior::MakePieceCopy` cambia los números de sus scripts por los de la copia (los de nombre, por el índice del nombre `NOMBRE@n`), los deja cerrados y los reordena para la búsqueda binaria.
- [proc_acs_pieces.cpp](src/procedural/proc_acs_pieces.cpp): `ActiveAcsPiece`, la copia cuyo código corre, y la traducción de cada clase de número. `DLevelScript::RunScript` la fija según `activeBehavior` al empezar, al llamar a una función de otro módulo y al volver, y la restaura al salir (también en scripts que se ejecutan dentro de otro).
- Puntos de traducción: `FLevelLocals::GetSectorTagIterator`, `GetLineIdIterator`, `GetActorIterator` y `GetClientSideActorIterator` (y con ellos `SingleActorFromTID`, `SelectActorFromTID`, `FindFirstSectorFromTag`…), `SectorHasTag`, `LineHasId`, `GetPolyobj` (y `PO_Busy`), `IsTIDUsed`, `AActor::SetTID`, `P_StartScript`, `P_SuspendScript`, `P_TerminateScript` y las esperas de scripts. Sin copia en marcha, cada punto es una comprobación de puntero nulo.

### Partida procedural de FASE 1.3 (UZBloom)

- [proc_info.cpp](src/procedural/proc_info.cpp): parser de `PROCINFO`, independiente del motor (lo usa también `obsidian_v20_tests --procinfo`). Produce episodios, opciones de Obsidian por episodio, el ZMAPINFO de los mapas y un resumen para los guardados.
- [proc_campaign.cpp](src/procedural/proc_campaign.cpp): lee el último `PROCINFO` (`LoadProcInfo`, antes de `G_ParseMapInfo`), entrega su ZMAPINFO a `G_ParseMapInfo` (`FMapInfoParser::ParseMapInfoText`), mantiene la sesión (semilla, episodios completados, mapas generados), genera cada mapa en un hilo de trabajo con `BuildV20Level` y expone `UZBloomProc` a ZScript. Guarda y lee su estado en los globales de la partida guardada (`uzbloomproc`).
- Pantalla de carga (`LoadingScreen` en `proc_campaign.cpp`): mientras el hilo de trabajo genera, el hilo principal dibuja con el 2D del juego el logotipo, la barra y la fase que el port publica en `GenerateOptions::progress` (`GenerationStage`). `FGenericStartScreen::LoadingStatus` escribe además el texto de cada paso en la pantalla de arranque.
- [proc_textures.cpp](src/procedural/proc_textures.cpp): aplica los WAD de datos y logotipos de Obsidian como texturas mientras dura la partida procedural y las restaura después, con `FTextureManager::SwapGameTextures` (intercambio de dos posiciones; nombres e identificadores se quedan con la posición).
- Enganches: menú *New Game* en `M_SetSpecialMenu` (`UZBloomModeMenu`, intercambio de `AllEpisodes`), `G_InitNew` (`BeginNewGame`, `EnsureCampaignMap`), `FLevelLocals::DoLoadLevel` (`EnsureCampaignMap`: desde 2026-12-02 el mapa siguiente se genera al cargarse, después de la pantalla de estadísticas), `G_ChangeLevel` (`CampaignTransition`: marca episodios completados y pone el título del mapa de prefabs, sin generar), `P_CheckMapData` (mapas pendientes de generar), `G_DoSaveGame`/`G_DoLoadGame` y `PutSaveWads` (mapa en memoria sin archivo).
- Port: [v20_generate.h](src/procedural/obsidian/v20_generate.h) añade `episodeMaps`/`buildLevel` (episodio planificado como `length = few` con un nivel construido y flujo aleatorio propio) y `loadResource` (prefabs desde `uzbloom.pk3`); `ajpoly` lee WAD desde memoria.
- Recursos: `wadsrc_obsidian/static/obsidian` (prefabs y datos de Obsidian v20, GPL) se empaqueta en `uzbloom.pk3` junto a `wadsrc/static`. Configuración de Doom II en `wadsrc/static/filter/doom.id.doom2/procinfo.txt`.

### Director avanzado de FASE 1.4

`src/procedural/obsidian/v20_director.cpp` añade decisiones de diseño sobre el pipeline de v20 sin sustituirlo. `GenerateOptions::director` (`DirectorOptions`) crea un `DirectorState` al que apunta `Context::director`; con el perfil clásico es nulo y los ganchos no se ejecutan, de modo que el clásico sigue idéntico a v20 (paridad 47/47 y md5 iguales). Ganchos: `Director_begin_level` y `Director_after_quests` en `v20_level_build.cpp`; `Director_after_grower` en `Area_create_rooms` (`v20_grower.cpp`); `Director_after_heights` y `Director_after_borders` en `Room_build_all` (`v20_room_build.cpp`); `Director_verify` tras `CSG_DOOM_Write` (`v20_prepare.cpp`). El director tiene su propio SplitMix64; las conexiones que crea son conexiones `edge` normales de v20 marcadas `is_cycle` y `uzb_cycle`, de modo que puertas, alturas, iluminación y render las tratan con su código. Dos cambios mínimos en el port, inertes en el clásico: `try_intraroom_lock` no cierra conexiones `uzb_cycle`, y `Render_edge` dibuja los bordes `steps` (portado de `render.lua:808-930`, que v20 nunca alcanza).

Las reglas de diseño de 1.4.2–1.4.4 están en `v20_director_design.cpp` y se enganchan en cuatro puntos más: `Director_plan_design` (final de `Director_after_quests`: roles de ritmo, `pressure`, recompensas, `height_style`), `Director_after_lighting` (tras `Layout_indoor_lighting`), `Director_design_after_heights` (final de `Director_after_heights`: armarios trampa de regreso y de arena, pistas en puertas secretas) y `Director_after_decorate` (tras `Layout_decorate_rooms(2)`: monumentos con prefabs `decor` de v20). Escriben campos que v20 ya lee; el único cambio en código de v20 es una línea en `Item_pickups_for_class` que suma `R.uzb_reward` a la salud de la habitación (el clásico nunca lo fija).

`v20_director_nav.h` modela el mapa Doom resultante: regiones conexas de cada sector (el backend CSG fusiona sectores iguales aunque estén separados, así que el grafo no usa el número de sector), escalón máximo 24, altura libre 56, puertas, ascensores, suelos, techos, escaleras construidas (Boom), pendientes (`Plane_Align`), suelos 3D sólidos y teletransportes del jugador, con familias de especiales tomadas de `wadsrc/static/xlat/base.txt` y los tipos generalizados de Boom. Los mecanismos se mueven solo cuando algo puede moverlos: una línea manual (con su llave si está cerrada) o una etiqueta cuya línea de activación es usable (con su llave). `Progress` repite el recorrido cogiendo llaves y usando interruptores hasta que nada cambia; `Sight` traza rayos contra la geometría estática. `Director_verify` comprueba cada conexión del director (paso por la zona de la puerta en ambos sentidos, o solo hacia abajo en una caída, y la ruta original sin cruzar esa zona) y llama a `Director_evaluate` (`v20_director_eval.cpp`), que calcula las restricciones obligatorias y los criterios ponderados con sus evidencias. Con el perfil clásico la evaluación se ejecuta solo en las herramientas de prueba (`V20_DIRECTOR=classic`), sin cambiar el mapa.

En el motor, `V20LevelRequest::profile` y `director` llevan la configuración de `PROCINFO` al port; `CampaignDigest` añade la receta del director al digest de las partidas guardadas.

### Núcleo v20 en FASE 1.2.9

El código nuevo vive en `src/procedural/obsidian/`. `v20_random` reproduce el estado y las conversiones de fastPRNG por instancia. `seed` contiene la celda cuadrada, sus mitades enlazadas y la vecindad dirigida. Los identificadores de una mitad retirada por `Join` quedan invalidados. La conversión de recortes exteriores de `proc_level.cpp` ya consume el perímetro de seeds de v20 y conserva el orden de los puntos que esperaba el realizador 1.2.8.

`grammar_catalog` compila datos estáticos de las dos gramáticas v20 incluidas en `shapes.lua`, después de expandir las plantillas con la referencia. El cálculo de pesos respeta las tiradas de omisión, las comprobaciones de compatibilidad, los estilos y el sesgo aleatorio. `GrowthState::GrowFloor` aplica las sustituciones sin chunks. Puede crear áreas a la cota preliminar de origen, registra el enlace interno y actualiza la propiedad de seeds cuadrados o triangulares. El orden global de selección depende del perfil de nivel y del contexto de las pasadas.

`grammar` separa reescrituras, puntos focales y rectángulos de chunks. `growth_state` conserva propietarios de seeds, implanta raíces, busca y coloca crecimientos de pasillo, enlaza sus piezas y aplica la poda de ramales. Los brotes directos registran la apertura preliminar y protegen las seeds a ambos lados. Las simetrías de habitación y la orquestación del grafo global siguen pendientes de integrar. `prefab_fit` calcula el ajuste por bandas y aplica las transformaciones en el orden de v20.

`GrowthState::ApplyRoomRule` instala closets, escaleras y joiners desde el catálogo. Hace coincidir la regla antes de decidir los prefabs y sustituir propietarios. El grafo preliminar conserva el enlace de escalera entre áreas y el joiner entre habitaciones. Las aperturas declaradas protegen sus seeds incluso cuando la regla se refleja. `stair_prefabs` evalúa el catálogo Doom II/Boom y permite ponderar los candidatos usando su orden de enumeración explícito. El planificador aún debe suministrar el estado de nivel de los prefabs y la resolución de recursos.

`brush`, `csg_overlap` y `csg_reach` construyen un BSP de regiones, conservan las caras de origen, emparejan límites y propagan la alcanzabilidad entre volúmenes. `doom_sector` resuelve propiedades de sectores y pisos adicionales a partir de esos volúmenes. La integración de `CSG_Shade`, la construcción de linedefs y la consolidación de sectores forman el siguiente enlace hacia la salida Doom.

El escritor UDMF/PWAD, el proveedor y el cargador de UZDoom mantienen su interfaz. La ejecución 1.2.8 sigue utilizando su Grower y su RNG procedural. El flujo v20 (`-obsidian-v20`) es independiente de ese realizador. `MapProvider::PrepareV20` llama a `Obsidian::V20::Generate` (`src/procedural/obsidian/v20_generate.h`), que ejecuta el port nativo sobre los datos incrustados y devuelve lumps de mapa Doom en formato clásico. El proveedor los publica como PWAD inmutable, con `MAPINFO`, y el cargador original construye los nodos. Todo el código procedural que usa rapidjson incluye `rapidjson_config.h`, con la misma configuración que el serializador del motor, para evitar una violación ODR. [Cobertura y dependencias](OBSIDIAN_COVERAGE.md)

### Grower global en FASE 1.2.8

Fase cerrada el 2026-12-06 (decisión del responsable), sustituida por el port íntegro de la 1.2.9; el código se conserva como modo experimental `obsidian-global`.

`obsidian/global_grower.cpp` separa grafo, brotes y pasillos. `GrowTopology` expande el grafo del Director antes de asignar llaves, cortes y secretos. Puede reasignar una rama hoja y conservar el enlace anterior como retorno. `GrowGlobal` mantiene propietarios de semillas compartidos, hace crecer el mapa desde el inicio y confirma cada recinto al superar la comprobación de espacio. Las ranuras lógicas orientan propuestas. Las bandas físicas se usan únicamente en el modo histórico.

La conexión inicial admite cuatro patrones `SPROUT_DIRECT` de Obsidian. Se comprueban las semillas focales del recinto existente, el espacio libre y la huella que debe ocupar el nuevo recinto antes de abrir el portal. Los enlaces restantes usan el adaptador de pasillos de BlooM. Este reserva tramos rectos para umbrales y desniveles y prueba extensiones y giros en la superficie compartida. Mantiene las conexiones explícitas de progresión aunque no dispongan de una colocación directa. La búsqueda se acota por ventana, propuestas, nodos y reintentos del mapa.

`proc_level.cpp` emite sectores, acciones y portales con el propietario real. `ValidateLevelTopology`, `ValidateQuest` y el recorrido por celdas verifican conectividad, anchuras y dependencias antes de publicar. El nuevo realizador usa el catálogo de 144 reglas de la Fase 1.2.7, con sus sectores y diagonales. El Combat Director puebla la geometría ya validada. El proveedor usa el mismo PWAD en memoria y el cargador de UZDoom. `-procedural -obsidian-native -procglobalgrower` selecciona este realizador. La opción sin `-procglobalgrower` mantiene el realizador de la fase anterior.

### Portado nativo de Obsidian en FASE 1.2.7

Fase cerrada el 2026-12-06 (decisión del responsable), sustituida por el port íntegro de la 1.2.9; el código se conserva como modo experimental `obsidian-native`.

`obsidian/grower.cpp` preprocesa `obsidian/rules.inc` y aplica patrones de Obsidian a una rejilla local de celdas y triángulos. Las reglas enlazan referencias de áreas, comprueban asignaciones, prueban orientaciones y conservan la conectividad. `proc_level.cpp` recibe las huellas y conserva el plan de progresión. Convierte las áreas interiores aptas en sectores transitables con cambios de material, luz y cota. En habitaciones de exploración, `obsidian/cave.cpp` aplica el autómata de siete vueltas y conserva el espacio para portales y la conectividad real de las celdas.

`obsidian/geometry.cpp` realiza cortes exteriores en las mitades triangulares compatibles, conservando las rutas y los portales. La validación barre franjas con intersecciones racionales y comprueba los cruces de los segmentos diagonales. El contorno queda fijado antes de colocar combatientes y recursos. `MapProvider` conserva el mismo contrato PWAD en memoria y `WriteUDMF` emite segmentos diagonales para el cargador nativo. Los modos históricos siguen utilizando el realizador y el validador ortogonales.

El trazado global sigue usando el grafo del Director y el enrutador de BlooM. El grower de nivel completo, los empalmes y pasillos de Obsidian, CSG general, prefabs y el catálogo de temas quedan pendientes. La cobertura por subsistema figura en [OBSIDIAN_AUDIT.md](OBSIDIAN_AUDIT.md).

### Combat Director de FASE 1.2.6

`proc_combat.h/.cpp` definen `CombatPlan`, `EnemyProfile`, `SupplyProfile`, `CombatOptions` y `CombatReport`. `PlanCombat` lee el grafo, los roles y los objetivos de `PlanQuest` para reservar huellas antes de `RealizeLevelPlan`. `GenerateCombat` valida y fija la geometría antes de intentar la población. Los reintentos de actores conservan esa geometría. Los dominios `Population` y `Economy` de SplitMix64 separan la composición y las recompensas de las semillas de arquitectura y del RNG de simulación.

`proc_doom_combat.h` define el adaptador de Doom II. El posicionamiento usa las celdas realizadas, las alturas y la ruta de progresión, y comprueba holgura y separación antes de escribir Things. `proc_map.cpp` conserva la serialización histórica y emite filtros, TID, activaciones y nodos de patrulla cuando corresponden. `proc_startup.cpp` valida las clases cargadas antes de publicar. El proveedor conserva PWAD inmutables en memoria y reutiliza el cargador original. La IA, los disparos, los daños y las recogidas permanecen en UZDoom.

### Progresión de FASE 1.2.5

`proc_progression.h/.cpp` añade `QuestPlan`, `Objective` y `Threshold` sobre el plan del Director. Los objetivos tienen identidad, ubicación, tipo, opcionalidad y requisitos. La realización liga esos datos a pickups, interruptores y umbrales UDMF. Varios umbrales consecutivos forman una conjunción. Los tipos de thing, las cerraduras, las acciones y los materiales los suministra el perfil del juego.

`ValidateQuest` reconstruye conexiones y activadores a partir de las líneas emitidas. Calcula qué objetivos y transformaciones pueden alcanzarse, comprueba la salida con cada requisito omitido y exige que todos los secretos puedan alcanzarse aparte del itinerario obligatorio. Los descensos unidireccionales exigen altura superior a la capacidad de escalón y un retorno permanente al inicio desde el lado bajo. El modo aplica la misma restricción de salto y agachado al descriptor de carga en memoria y a MAPINFO.

`PlanProgressionWalk` reconstruye un recorrido de celdas y acciones desde el inicio usando la geometría emitida. Genera las muestras para las pruebas con movimiento y Usar y mide el recorrido elegido y el ahorro del atajo. Los candidatos pasan primero los requisitos obligatorios.

### Level Design Director de FASE 1.2.4b

`proc_director.cpp` construye un grafo de progresión, lo embebe en `SpatialPlan` y amplía el grafo con reglas ponderadas. Las reglas añaden ramas, distribuidores, ciclos, enlaces entre recorridos, atajos y arenas con varios accesos. Los roles determinan la familia de planta, escala, alturas, iluminación y tratamiento del detalle antes de emitir UDMF. La realización utiliza las plantas y el enrutador existentes con una rejilla ampliada para este modo.

`ProgressionGate` describe el núcleo obligatorio del mapa de aceptación. `RealizeLevelPlan` materializa dos sectores de puerta y un interruptor etiquetado. `ValidateDesign` recorre las celdas usando las líneas emitidas, compara las rutas con las puertas cerradas y abiertas, comprueba el alcance del interruptor y verifica una línea de visión hacia el umbral de salida. Una vista independiente puede enlazar dos salas por un vano sellado con ventanas en ambos extremos. Su rayo se valida a la altura de los ojos.

`EvaluateDesign` aplica preferencias ponderadas a umbrales, contraste de luz, patios, reservas para secretos, ahorro de retorno, volumen del espacio central y vistas. Solo se puntúan candidatos que cumplieron la intención obligatoria. Cuando una vista opcional impide materializar un candidato, se permite una variante del mismo plano sin esa vista. Los planes explícitos conservan las vistas que se les solicitaron como restricciones.

### Consolidación de FASE 1.2.4a

`ProgressionPlan` describe habitaciones identificadas por índices estables, roles, destino y enlaces transitables. `SpatialPlan` aporta ranuras, relaciones visuales y volúmenes reservados. `GeneratedLevel` conserva la realización UDMF y su grafo físico. `CreateLevelPlan` produce la planificación actual y `RealizeLevelPlan` admite un plan explícito con receta v2. Los errores identifican restricciones como falta de muro común, imposibilidad de encajar un patio, invasión de una reserva o imposibilidad de enrutado. Las reservas usan coordenadas de rejilla y abarcan toda la altura.

`GenerateArchitecturalFootprint` sirve a la colocación multisector sin construir previamente un mapa individual. Planificación, gramática, colocación, rutas, cotas, detalle y serialización se ejecutan antes de abrir el mapa con UZDoom. `ValidatePlanarGeometry` usa un barrido ortogonal por franjas. Cada arista debe separar los propietarios declarados por sus caras. Verifica cruces, soldaduras, área de los sectores y el volumen real del jugador al aparecer. El escritor vuelve a validar el modelo antes de producir bytes.

El adaptador experimental proporciona un `RoomProfile` con la paleta por función, acciones y `Navigation`. `MapDescriptor` conserva identidad, destino, título, cielo, intermisión, perfil, versión y semilla efectiva. El proveedor conserva el descriptor junto a la referencia a bytes inmutables. El adaptador verifica los recursos contra la carga de UZDoom antes de exportar o cambiar el proveedor activo. El escritor y `FLevelLocals::Init` reciben los mismos metadatos de nivel.

### Detalle arquitectónico de FASE 1.2.4

`proc_detail.cpp` aplica reglas sobre la ocupación después del enrutado. Reserva el inicio, la salida, las aberturas y su margen de una celda. Las columnas dejan un anillo transitable. Las pilastras requieren una franja interior continua que permita rodearlas. Los anexos requieren una pared recta y espacio libre en su perímetro. Las vigas, plataformas, molduras y cambios de techo subdividen una franja interior de una sala. Cada regla comprueba sus condiciones y presupuesto antes de editar celdas o sectores.

`proc_level.cpp` conserva el grafo original de habitaciones y añade un conjunto explícito de portales de detalle y otro de sectores visuales sellados. Comprueba el recorrido por celdas y los portales UDMF. Un sector visual debe tener ventana y permanecer fuera del recorrido. `proc_map.cpp` conserva los extremos de ventanas, portales y especiales al simplificar líneas. Las texturas superiores e inferiores y los offsets se emiten mediante el escritor UDMF existente. El detalle usa un estado derivado del RNG procedural y carga por el proveedor en memoria de la Fase 1.1.

### Verticalidad de FASE 1.2.3

`proc_level.cpp` asigna alturas por distancia de grafo desde el inicio. Alterna cotas elevadas, neutras y hundidas y limita el salto entre habitaciones incluso en enlaces que cierran ciclos. Cada enlace vertical se materializa en una cadena de sectores. Se reserva un tramo recto en la ruta para el rellano y los peldaños o la plataforma. Suelo, techo y texturas superior e inferior se serializan en el UDMF existente.

Los ascensores usan el especial nativo `Plat_DownWaitUpStayLip` (206), con tag único, labio cero y llamada repetible en ambos rellanos. El validador exige ambos finales, altura de paso, ausencia de vecinos que puedan cambiar el destino de la plataforma y una ruta bidireccional con las capacidades de Doom II. Un enlace de escalera comprueba peldaños transitables en ambos sentidos.

`SimplifyLevelWalls` fusiona paredes sólidas consecutivas cuando el vértice intermedio solo une esas dos líneas, los lados tienen los mismos sectores y materiales y sus offsets son continuos. Las aberturas y líneas con especiales conservan sus extremos. El perfil plano y los tres prototipos previos conservan su serialización original.

### Grafo y geometría multisector de FASE 1.2.2

`proc_level.h/.cpp` separa `LevelTopology` (nodos de habitación, aristas y destino) de la ocupación física. El plan crece sobre posiciones ortogonales abstractas, admite un modo lineal y añade enlaces candidatos para cerrar ciclos. La realización genera plantas con las siete familias, ajusta las bandas espaciales a sus dimensiones, desplaza cada habitación y selecciona aberturas en sus bordes. Un enlace puede compartir pared o crear un sector de pasillo con tramo recto o giros.

La ocupación por celdas impide solapamientos. En los nodos de grado tres y cuatro se forman cruces dentro de las habitaciones. Los cruces de corredores que introducirían conexiones ajenas al grafo se rechazan. Un recorrido por celdas verifica el acceso desde el inicio. Después, el validador de líneas comprueba que los pares de sectores transitables y el ancho continuo de las aberturas coinciden con el plan. El búfer UDMF/PWAD usa el proveedor en memoria, con el BSP y el movimiento originales de UZDoom.

### Gramáticas arquitectónicas de FASE 1.2.1

`proc_shapes.h/.cpp` separa la planta en celdas, las reescrituras `CellEdit`, la composición por familias y la conversión al modelo UDMF. `RewriteFootprint` aplica cambios sobre una copia y solo los publica si el contorno sigue siendo simple y continuo. `TraceContour` elimina aristas internas y exige un solo circuito. También se reutiliza en `ROOT_L1`, con su orden de emisión original.

El RNG procedural elige una familia ponderada, parametriza su secuencia de reglas y aplica transformaciones enteras. Una habitación puede tener varias alas y entrantes que comparten un sector sin desniveles. La conversión calcula un inicio con recorrido recto a su salida y produce puntos de conexión en las aristas restantes con centro, normal, ancho e índice de linedef. Los puntos son datos para una futura composición de niveles y por ahora las paredes siguen sólidas. La publicación conserva el camino UDMF/PWAD en memoria de la Fase 1.1.

### Núcleo procedural nativo de FASE 1.2.0

`proc_grammar.cpp` aplica la regla raíz `ROOT_L1` sobre una rejilla ortogonal de 5 × 5. Distingue celdas libres, reservadas y de habitación. La unión discreta de celdas elimina las aristas compartidas. El contorno horario resultante admite concavidad, usa un solo sector y exige un circuito cerrado. La semilla selecciona un giro de 90° y la iluminación mediante `proc_rng.h`. La posición, el ángulo de inicio y la línea de salida se transforman juntos.

`proc_map.cpp` valida índices, orientación, intersecciones, altura y posición del jugador antes de escribir UDMF. `MapProvider::Prepare` selecciona la gramática o el rectángulo y entrega el PWAD por el canal de memoria existente. El cargador UDMF y el constructor BSP de UZDoom conservan sus funciones. La siguiente ampliación separará reglas de extensión, ocupación, grafo de transitabilidad y composición multisector según sus necesidades. El prototipo actual no requiere la CSG general. [OBSIDIAN_AUDIT.md](OBSIDIAN_AUDIT.md).

### Proveedor en memoria de FASE 1.1

`src/procedural/proc_provider.cpp` conserva dos artefactos PWAD inmutables bajo `BPR001` y `BPR002`. `PrepareSession` comprueba colisiones con los recursos y metadatos originales antes de publicar BPR001. `FLevelLocals::ChangeLevel` solicita BPR002 al preparar la salida desde BPR001. Las comprobaciones en `P_CheckMapData` consultan el registro y la apertura en `P_OpenMapData` usa el lector original de WAD anidado con `OpenResourceFileMemory`. La búsqueda nunca publica artefactos.

Cada `MapData` conserva un `shared_ptr` al PWAD que toma prestado el lector. Los lectores de lumps se destruyen primero, luego el contenedor y finalmente la referencia a bytes. Al limpiar la sesión, el proveedor suelta sus referencias. `SourceName` permite al parser informar de un mapa en memoria sin inventar un índice en el filesystem.

La inicialización del nivel asigna los destinos BPR001 → BPR002 → MAP02. La salida conserva el especial original 243 y usa la transición normal sin pausa de intermisión en la configuración de prueba. La exportación explícita escribe los mismos bytes con MAPINFO para cargarlos o editarlos por separado. Los dos mapas caben en un registro acotado y permanecen disponibles durante la sesión.

### Implementación FASE 1.0

El prototipo existente está aislado en `src/procedural/`: `proc_map.h/.cpp` contiene el modelo por índices, `GenerateRoom`, `ValidateRoom`, `WriteUDMF`, `WriteWAD` y `ParseSeed`. `proc_startup.h/.cpp` adapta la línea de comandos y el perfil tipado de Doom II. Solo `src/d_main.cpp` y la lista de fuentes `src/CMakeLists.txt` conectan el módulo con el motor original.

`PrepareStartup` se ejecuta después de la selección original de IWAD y antes de `InitMultipleFiles`: genera un WAD en disco y lo añade al final de la lista de recursos. `ValidateLoadedResources` comprueba materiales, colisiones del marcador BPR001 y destino MAP02 después de inicializar texturas/clases/números de editor. Se selecciona BPR001 mediante `startmap`/`autostart`; no se modifica `P_OpenMapData`, UDMF, BSP, colisiones, actores ni transiciones.

Esta fase utiliza un perfil tipado fijo y validación posterior de recursos; **no implementa aún el catálogo general** descrito abajo ni generación en memoria. Las interfaces `Proc*` del diseño continúan siendo propuestas. La futura generación basada en catálogo tendrá que producirse después de resolver el contenido, mediante el proveedor previsto en fases posteriores.

Auditoría de UZDoom `5.1.0-pre` en `e0ea0db5f07193642d761697fc257cfafa11eac0`, rama `trunk`. Respecto a `b93aef4576743643c474387dee085ad5a8ef10d8` solo cambia `.gitignore`, añadiendo `/wads`. La auditoría es estática; no demuestra que una integración procedural ya funcione.

BlooM y BlooM Eternal son mods PK3 dependientes de un IWAD compatible. El motor conserva la selección y carga de recursos de UZDoom. Ni esos mods ni sus clases serán dependencias del sistema procedural. Véase [PROJECT_VISION.md](PROJECT_VISION.md).

## Recorrido existente de carga

| Archivo | Símbolos verificados y responsabilidad |
|---|---|
| [src/p_openmap.cpp](src/p_openmap.cpp) | `P_OpenMapData`, `P_CheckMapData`, `MapData::GetChecksum`; mapas tradicionales, `maps/<nombre>.wad`, `.map` y rutas `file:` |
| [src/p_setup.h](src/p_setup.h) | `MapData`, lectores de lumps, `isText`, `HasBehavior`, `lumpnum` y propiedad de recursos |
| [src/p_setup.cpp](src/p_setup.cpp) | `P_SetupLevel`, `P_FreeLevelData`, `FLevelLocals::ClearLevelData`; preparación, liberación y datos de referencia para guardados |
| [src/maploader/maploader.h](src/maploader/maploader.h) y [maploader.cpp](src/maploader/maploader.cpp) | `MapLoader::LoadLevel`, `LoadVertexes`, `LoadSectors`, `LoadLineDefs`, `LoadLineDefs2`, `LoadSideDefs2`, `LoadThings`, `LoadThings2`, `SpawnThings` |
| [src/maploader/udmf.cpp](src/maploader/udmf.cpp) | `UDMFParser::ParseTextMap`, `ParseVertex`, `ParseLinedef`, `ParseSidedef`, `ParseSector`, `ParseThing`; `MapLoader::ParseTextMap` |
| [src/utility/nodebuilder/nodebuild.h](src/utility/nodebuilder/nodebuild.h) y [nodebuild_extract.cpp](src/utility/nodebuilder/nodebuild_extract.cpp) | `FNodeBuilder`, `FNodeBuilder::FLevel`, `FNodeBuilder::Extract` |
| [src/g_level.cpp](src/g_level.cpp) | `G_InitNew`, `G_DoLoadLevel`, `FLevelLocals::DoLoadLevel`, `FLevelLocals::Init`, `ChangeLevel`, `G_DoCompleted`, `G_DoWorldDone` |

WAD es un contenedor; UDMF es un formato de mapa textual. Un PK3 puede contener un WAD UDMF. El cargador identifica `TEXTMAP`, `ENDMAP` y auxiliares como `BEHAVIOR`, `ZNODES`, `BLOCKMAP`, `REJECT` y `DIALOGUE`.

Secuencia resumida existente:

```mermaid
flowchart TD
  A[G_InitNew o transición] --> B[G_DoLoadLevel]
  B --> C[FLevelLocals::DoLoadLevel e Init]
  C --> D[P_SetupLevel]
  D --> E[P_OpenMapData]
  E --> F[MapLoader::LoadLevel]
  F --> G[Geometría y posprocesado]
  G --> H[BSP, blockmap y conectividad]
  H --> I[Pendientes, suelos 3D y actores]
  I --> J[Especiales, renderizado y portales]
  J --> K[Restauración, jugadores y WorldLoaded]
```

Este orden tiene dependencias reales: suelos 3D antes de actores; recursos gráficos antes de finalizar polyobjects; restauración y eventos en momentos definidos. `G_InitNew` comprueba `P_CheckMapData` antes de `P_SetupLevel`. El mapa generado debe poder resolverse antes de esa comprobación, no solo dentro del último cargador.

## Representaciones existentes

| Archivo | Tipos y significado |
|---|---|
| [src/doomdata.h](src/doomdata.h) | `mapvertex_t`, `mapsidedef_t`, `maplinedef_t`, `maplinedef2_t`, `mapsector_t`, `mapthing_t`, `mapthinghexen_t`: formatos binarios. `FMapThing`: entidad de mapa convertida |
| [src/gamedata/r_defs.h](src/gamedata/r_defs.h) | `vertex_t`, `linebase_t`, `line_t`, `side_t`, `sector_t`, `extsector_t`, `seg_t`, `subsector_t`, `node_t`: geometría operativa |
| [src/g_levellocals.h](src/g_levellocals.h) | `FLevelLocals`: arrays de vértices, sectores, líneas, caras y partición espacial; copias `loadsectors`, `loadlines`, `loadsides` |
| [src/playsim/actor.h](src/playsim/actor.h) | `AActor`, derivado de `DThinker`, declarado `final` en C++ |
| [src/gamedata/info.h](src/gamedata/info.h) | `PClassActor`, `FActorInfo`, `FDoomEdEntry`: clases dinámicas y metadatos |

Los actores de los mods se representan mediante el sistema de clases y scripting. No se crea una subclase C++ convencional por cada clase ZScript. Añadir geometría a los arrays activos puede invalidar punteros, BSP, colisiones, portales, índices y recursos gráficos; no es el camino inicial propuesto.

## Recursos y catálogo

El catálogo propuesto se construirá después de la inicialización de recursos, texturas, clases, DeHackEd y números de editor. [src/d_main.cpp](src/d_main.cpp) contiene `D_InitGame`, `TexMan.AddTextures`, `InitActorNumsFromMapinfo`, `InitSpawnablesFromMapinfo` y `PClassActor::StaticSetActorNums`.

- Texturas: `FTextureManager::NumTextures`, `GameByIndex`, `CheckForTexture`, `GetTextureID` en [texturemanager.h](src/common/textures/texturemanager.h). `FGameTexture::GetName`, `GetUseType`, `GetDisplayWidth`, `GetSourceLump` en [gametexture.h](src/common/textures/gametexture.h).
- Actores: `PClassActor::AllActorClasses`, `GetReplacement`, `GetDefaultByType`, `IsDescendantOf`. [src/gamedata/a_weapons.cpp](src/gamedata/a_weapons.cpp) ya filtra clases `Weapon`.
- Contenedores: `FileSystem::GetFileContainer`, `GetFileFullName`, `GetResourceFileFullName` en [fs_filesystem.h](src/common/filesystem/include/fs_filesystem.h).
- Aparición: `FLevelLocals::SpawnMapThing` en [p_mobj.cpp](src/playsim/p_mobj.cpp), que conserva filtros de modo, dificultad, clases, reemplazos y `ShouldSpawn`.

Enumerar clases no determina automáticamente dificultad, utilidad o requisitos de scripts. Los perfiles seleccionan candidatos y asignan roles. Las texturas compuestas y los reemplazos impiden equiparar cada recurso efectivo a un único archivo físico. La identidad canónica usará nombres y manifiestos, no índices de textura o direcciones de memoria.

## Integración propuesta

```mermaid
flowchart LR
  R[IWAD válido y mods opcionales] --> U[Carga original de UZDoom]
  U --> C[Catálogo resuelto]
  P[Perfiles y prefabs externos] --> G[Generador C++ determinista]
  C --> G
  G --> I[Modelo intermedio]
  I --> V[Validador]
  V --> W[Escritor UDMF y WAD]
  W --> M[Proveedor de mapas generados]
  M --> L[Cargador original]
  W --> X[Exportación opcional para UDB]
```

Los componentes procedurales del diagrama son propuestos. El catálogo se limita a los recursos realmente cargados; `wads/` es almacenamiento local, no un paquete implícito. Un perfil para un IWAD sin mods debe funcionar sin BlooM. Los contratos están en [PROCEDURAL_SPEC.md](PROCEDURAL_SPEC.md).

## Memoria y alternativas

Existen `FileReader::OpenMemory` y `OpenMemoryArray` en [fs_files.h](src/common/filesystem/include/fs_files.h), y `FResourceFile::OpenResourceFileMemory` en [resourcefile.cpp](src/common/filesystem/source/resourcefile.cpp). Hay reconstrucción BSP y `MapLoader::CreateBlockMap`.

No hay una API procedural completa: `MapData` tiene lectores privados; `AddAdditionalFile` está vacío; `FileSystem::AddFromBuffer` añade una entrada, no un paquete de mapa completo, y no reconstruye las tablas de búsqueda. `UDMFParser::ParseTextMap` consulta `map->lumpnum` para su nombre. El adaptador deberá resolver identidad, vida de los buffers, búsquedas repetidas y liberación.

| Alternativa | Decisión de diseño |
|---|---|
| WAD UDMF en disco | Permitida para demostrar el generador y facilitar inspección |
| WAD UDMF en memoria | Objetivo definitivo, mediante proveedor explícito |
| Rellenar directamente el nivel activo | Descartada para el prototipo: duplicación de invariantes |
| Añadir geometría durante la simulación | Fuera del alcance inicial; requiere otra auditoría |

## Transiciones, guardados y red

Reutilizar `ChangeLevel`, `G_DoCompleted`, `G_DoWorldDone`, `MoveTravellers` y `FinishTravel`. `level_info_t` y `FindLevelInfo` de [g_mapinfo.cpp](src/gamedata/g_mapinfo.cpp) siguen siendo referencias para metadatos. No añadir entradas a arrays globales mientras hay punteros vivos sin estudiar su estabilidad.

[src/p_saveg.cpp](src/p_saveg.cpp) implementa `FLevelLocals::Serialize`, `SnapshotLevel` y `UnSnapshotLevel`; exige coincidencia de checksum y tamaños de geometría. La identidad del mapa debe persistir y poder reabrirse antes de restaurar el estado.

[m_random.h](src/common/engine/m_random.h) implementa `FRandom` con PCG-XSH-RR; [m_random.cpp](src/common/engine/m_random.cpp) mezcla semilla y CRC del flujo y serializa el estado. Se propone RNG procedural independiente.

[src/d_net.cpp](src/d_net.cpp) contiene `Net_SetEngineInfo`, `Net_VerifyEngine`, `Net_SetGameInfo`, `Net_ReadGameInfo`, `NetUpdate` y `TryRunTics`. Ya compara recursos y transmite la semilla de simulación. No equivale a sincronizar mapas procedurales nuevos. Hace falta una negociación adicional sin alterar el modo tradicional.
