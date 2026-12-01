# Contratos iniciales del sistema procedural

## Estado y terminología

Contratos de diseño de FASE 0.3 y estado del prototipo durante el portado de FASE 1.2.7. El prototipo usa el namespace `BloomProc`. Las comprobaciones figuran en [TESTING.md](TESTING.md).

## Implementaciones existentes

### Obsidian Native

`Jugar-Procedural.bat 12345 obsidian-global` arranca el Grower global de la Fase 1.2.8. La opción equivalente es `-procedural -obsidian-native -procglobalgrower`. El lanzador conserva `obsidian-native` para el realizador de 1.2.7. Ambos aceptan las opciones de progresión, detalle y combate. Los prefijos de exportación son `obsidian-global-v1` y `obsidian-native-v1`. La semilla de población es independiente de la arquitectura. [Cobertura](OBSIDIAN_AUDIT.md) · [Comparación](TESTING.md)

### Combat Director

`Jugar-Procedural.bat 12345 combat` activa `-procedural -proccombat`. Las variantes `combat-low` y `combat-high` ajustan el presupuesto de composición y seleccionan una dificultad nativa. Desde la CLI, `-proccombatprofile 0|1|2` controla la composición, `-skill 2|3|4` selecciona los grupos UDMF y `-procpopseed` cambia solo la población. Se admiten las opciones existentes de progresión, incluidos los tamaños de seis a veinte habitaciones cuando hay espacio para los secretos pedidos. El runtime local es `build-runtime-phase1.2.6/`. `-procexport` usa el prefijo `combat-v1`.

El plan de encuentros usa roles, objetivos, distancia y conexiones antes de realizar la geometría. Reserva superficie para maniobrar y deja libres inicio, salida y roles de descanso. Sobre la geometría realizada, el Director prefiere cobertura para emboscadas, visibilidad para el fuego a distancia, posiciones separadas y aproximaciones más largas en zonas verticales. Las patrullas aptas emiten nodos y `Thing_SetGoal`. Las emboscadas y los encuentros de objetivo pueden usar `Thing_Activate` al cruzar un umbral. Para reocupar el hub se busca un umbral libre en el retorno del atajo. La activación diferida depende de que exista ese umbral utilizable.

El perfil experimental de Doom II enlaza las capacidades de los enemigos con sus números de editor. La economía prepara escopeta, cartuchos, botiquines y armadura, con una bonificación opcional en secretos. Las recargas obligatorias se sitúan en tramos ya accesibles de la ruta comprobada y el cálculo excluye secretos y botín de enemigos. La amenaza adyacente, la salud y la munición son estimaciones. La comprobación geométrica de acceso y holgura no predice puntería, desplazamiento de la IA ni supervivencia.

### Progresión

`-procedural -procprogression -seed 12345` activa esta receta. El lanzador acepta `quest` (dos llaves y dos interruptores obligatorios), `keys` (tres llaves) y `switches` (solo interruptores). El número de secretos reserva salas adicionales dentro del total solicitado. La exportación opcional usa el prefijo `quest-v1`.

| Argumento | Configuración predeterminada |
|---|---:|
| `-procobjectives` | 4 obligatorios, rango 1–6 |
| `-prockeys` | 2, rango 0–3 en el perfil Doom II |
| `-procsecrets` | 2, rango 0–3 |
| `-procdependencies`, `-procreuse`, `-procshortcuts` | 55, 70 y 85, rango 0–100 |
| `-procoptional`, `-procnonlinear`, `-procforeshadow` | 60, 75 y 85, rango 0–100 |

La salida se condiciona con puertas y barreras persistentes. Un corte puede bloquear varias conexiones y las llaves siguen siendo tokens abstractos hasta su materialización. El modelo utiliza las acciones nativas `Door_Open`, `Door_LockedRaise` con espera cero y `Floor_LowerToLowest`. Los secretos usan el bit nativo de sector y reservan una posición para recompensas. Sus estilos ofrecen cambios de planta, pistas de material y luz, variantes de entrada local o remota y retornos opcionales cuando la geometría lo permite.

En FASE 1.2.4b, `-procedural -procdirector -seed 12345` activa el Director con diez salas, verticalidad moderada, detalle ligero y receta v2. En el BAT se elige con `12345 director`. `-procrooms` admite de 6 a 20. `-procexport` escribe los PWAD con prefijo `director-v1`, una huella de las opciones y la semilla efectiva. Los modos anteriores siguen disponibles.

| Opción del Director | Valores predeterminados |
|---|---|
| `-procpatterns` | `20,16,24,12,16,12` para circuito, hub, ramificación, interconexión, atajo y arena |
| `-procpreferences` | `3,3,2,1,4,3,2` para umbrales, luz, exteriores, reservas de secretos, retorno, hitos y vistas |
| `-procdesignlinks` | `45` por ciento para enlaces adicionales y propuestas de vista |
| `-procdesigncandidates` | `3` candidatos de planificación. Rango 1–8 |

Los pesos son enteros de 0 a 100. Los patrones amplían la progresión base según las relaciones que admite el plano. La validación exige que el inicio alcance el objetivo antes de abrir las puertas, que la salida esté bloqueada y visible desde el hub, y que el atajo reduzca el retorno al mismo hub por otro acceso. El ahorro se mide en unidades de mapa sobre rutas entre centros de celdas. El perfil de Doom II usa `Door_Open` para abrir de forma persistente los dos umbrales desde el interruptor del objetivo y `Exit_Normal` para salir. Las dos puertas tienen materiales diferentes.

Los roles abarcan inicio, salida, distribuidor, hub, hito, exploración, objetivo, transición, arena, descanso, recompensa, secreto, patio exterior y atajo. Las arenas y los espacios de descanso o transición mantienen su superficie libre de detalles invasivos. Las reservas de ritmo y secretos son arquitectónicas. El sistema de encuentros, recompensas jugables y secretos activables pertenece al alcance posterior.

En FASE 1.2.4a, `-procclearance` exige la altura común final de cada portal transitable. Se calcula restando el suelo más alto del techo más bajo. Los detalles que incumplan el valor solicitado se descartan. El caso de auditoría con semilla 12345, diez habitaciones, verticalidad 1, detalle 3 y 192 unidades ahora cumple el mínimo. Las ventanas bloqueadas tienen su propia holgura visual.

`-procrecipe 0` selecciona automáticamente v2 con detalle y v1 para los prototipos históricos. `-procrecipe 2` habilita los flujos separados en el modo multisector plano o vertical. `ProceduralRecipe::MapSeed` deriva las semillas de BPR001 y BPR002 por ordinal en v2. La v1 conserva la semilla original y su incremento. `RandomStage` fija dominios estables para mapa, planificación, gramática, colocación, enrutado, verticalidad, detalle, materiales, iluminación e intentos. Las exportaciones v2 se distinguen por `level-v2` y, si hay detalle, `detail-v2`. La reproducibilidad exige repetir versión, perfil, opciones y semillas.

`-procworkcells` limita la ocupación de trabajo a 100.000 celdas por defecto. Los presupuestos de sectores, vértices y líneas se aplican al mapa final, después de la simplificación que corresponda. Sus máximos comunes con el validador son 512, 30.000 y 30.000. Con un perfil de detalle activo, `-procdensity 0` desactiva el detalle geométrico de las salas y permite patios según `-procoutdoors`. El ajuste de iluminación solo cambia los niveles de luz.

La exportación compara archivos preexistentes de tamaño exacto por bloques acotados. Una ruta nueva obtiene un bloqueo exclusivo y publica los bytes completos por un enlace duro que aborta si el destino ya existe. La ejecución en memoria conserva únicamente los bytes y metadatos publicados. La receta v2 comparte cielo e intermisión con el PWAD. Las recetas históricas adoptan en memoria el valor de intermisión de sus PWAD originales, conservando el formato de exportación y sus hashes.

`Jugar-Procedural.bat` inicia diez habitaciones, verticalidad moderada y detalle moderado. Usa `12345 light`, `12345 detail-intense` o `12345 none` para cambiar el perfil de detalle. `flat`, `intense`, `small`, `large`, `shapes`, `root` y `rectangle` mantienen sus recetas anteriores. `-procexport` tras la semilla o tras el modo escribe ambos mapas a medida que se generan en `build-procedural-generated/`.

| Opción de detalle con `-proclevel` | Rango y valor predeterminado |
|---|---|
| `-procdetail` | 0 desactivado (predeterminado en CLI), 1 ligero, 2 moderado, 3 intenso |
| `-procdetailfreq`, `-procdensity` | 0–100, ambos 100. Escalan probabilidad de selección y cantidad de detalles por sala |
| `-procdetaillight`, `-procoutdoors` | 0–100, ambos 100. Escalan contraste y probabilidad de sectores de cielo |
| `-procsectorbudget`, `-procvertexbudget`, `-proclinebudget` | Sectores 1–512 (512), vértices y líneas 4–30.000 (16.000 cada uno) |

`DetailOptions` define los presupuestos finales tipados. La edición de detalles descuenta celdas del presupuesto de trabajo y sectores del presupuesto de salida. Si la geometría final supera sus límites tras los reintentos disponibles, la generación falla con diagnóstico.

Las paredes de pilares y pilastras ocupan el espacio de celdas retiradas. Los vanos transitables de nichos y zonas laterales requieren 48 unidades de ancho y 64 de altura libre. Las ventanas son líneas de dos caras con hueco visible y bloqueo para el jugador. Pueden abrirse entre salas con muro común o hacia un hueco decorativo, incluso con cielo. Los patios usan `F_SKY1` y cambian de cota de muro y luz según su función. El prototipo comprueba la paleta provisional contra los recursos cargados de Doom II. Las pruebas y exportaciones están en [TESTING.md](TESTING.md).

Los ascensores se llaman con **Usar** frente a la plataforma y completan su ciclo con mecanismos de UZDoom.

| Opción experimental | Valor y significado |
|---|---|
| `-procvertical` | 0 plano (predeterminado en CLI), 1 moderado, 2 intenso |
| `-procrise` | 16–96 unidades de diferencia máxima entre habitaciones conectadas, 64 |
| `-procclearance` | 64–192 unidades de altura libre mínima en todo portal transitable, 80. Se respeta además la altura del perfil base |
| `-procstairs`, `-proclifts` | Pesos relativos de 0–100, 75 y 25. Los desniveles de hasta 24 unidades se resuelven como peldaños |
| `-procstep` | Altura máxima de peldaño de 12–24 unidades, 16 |
| `-proctread`, `-procliftdepth` | Profundidad en celdas de 48 unidades, 1–2. Predeterminados 1 y 2 |

Los anchos de pasillos de 96 y 144 unidades se conservan para peldaños, rellanos y plataformas. El grafo de sectores considera el paso por el ascensor condicionado a su llamada y a que llegue al rellano. Ambos lados permiten llamar a la misma plataforma. La validación usa radio 16, altura de pie 56 y escalón máximo 24 de Doom II, más un margen vertical de ocho unidades. El prototipo trabaja con un solo suelo y techo por posición XY, con volúmenes propios por sector.

En FASE 1.2.2, `-procedural -proclevel -seed 12345` activa el nivel multisector. El BAT inicia diez habitaciones por defecto. Los modos `small`, `large`, `shapes`, `root` y `rectangle` se pasan como segundo argumento. Se puede añadir `-procexport` después del modo.

| Opción del motor | Rango y valor predeterminado |
|---|---|
| `-procrooms` | 5–20 habitaciones, 10 |
| `-procroomsize` | Perfil de escala 1–3, 2 |
| `-procwidth` | 2–3 celdas de 48 unidades, 2 |
| `-procspacing` | 0–16 celdas de separación adicional, 8 |
| `-procbranches` | 0–100, 45. Con 0 se garantiza una cadena antes de añadir ciclos |
| `-procloops` | 0–100, 35 por enlace elegible. Con 0 se conserva un árbol |

`LevelOptions` agrupa la configuración tipada para un parser futuro. El límite es de 12 realizaciones por plano y 24 candidatos de ruta por enlace. Si se agotan, la petición devuelve un diagnóstico. Los recorridos de celdas y portales se comprueban antes de publicar. Cada mapa conserva un solo plano de suelo y de techo. El mapa exportado incorpora la receta en el nombre y el PWAD se puede cargar por separado con el IWAD correspondiente.

En FASE 1.2.1, `-procedural -procshapes -seed 12345` selecciona la gramática arquitectónica. Compone una base ortogonal y la transforma con reglas paramétricas de anexión y recorte. Las familias son rectangular, L, T, U, cruz, escalonada y asimétrica. Las reglas prueban el estado de ocupación de las celdas antes de modificarlo. Una edición fuera de límites, duplicada, sin efecto o que deje islas, huecos o vértices ambiguos se rechaza entera.

SplitMix64 elige la familia mediante pesos enteros fijos. También elige tamaños, giro, reflejo e iluminación. Cada eje usa una escala de 96, 112 o 128 unidades por celda. Se valida el contorno y la holgura de inicio y se reserva una trayectoria recta al interruptor de salida. El alcance actual es un sector plano por mapa, con espacios compuestos y candidatos a conexión.

`Jugar-Procedural.bat 12345 shapes -procexport` arranca esa gramática y exporta sus PWAD al generarlos, con prefijo `shapes-v1-`.

En FASE 1.2.0, `-procedural -procgrammar -seed 12345` activa `ROOT_L1` en BPR001 y BPR002. El patrón reserva 12 celdas de habitación de 128 × 128 unidades. Genera un sector ortogonal cóncavo con suelo y techo planos, inicio orientado a la salida y contorno sólido. SplitMix64 elige giro e iluminación con la semilla de cada mapa. El generador predeterminado conserva la habitación rectangular. `-procexport` escribe solo por petición explícita y usa el prefijo `root-l1-v1-` para esta geometría. [OBSIDIAN_AUDIT.md](OBSIDIAN_AUDIT.md).

Desde la raíz del repositorio, con el runtime local de esta fase:

```powershell
.\build-runtime-phase1.2\uzdoom.exe -iwad wads\Doom2.wad -noautoload -noautoexec -config build-runtime-phase1.2\config\procedural.ini -procedural -procgrammar -seed 12345
```

La suite C++ valida 64 semillas, los cuatro giros, el área y la concavidad del patrón, la publicación repetible y el rechazo de un contorno que se cruza. La prueba de motor recorrió BPR001 → BPR002 → MAP02 con la gramática. El modo en memoria no produjo WAD en el directorio de prueba. Dos ejecuciones con la misma semilla procedural y distinto `-rngseed` produjeron exportaciones con el mismo SHA-256 por mapa. Los registros locales están en `build-runtime-phase1.2/logs/`.

La FASE 1.1 reutiliza este modelo y los escritores. El lanzamiento actual genera BPR001 en memoria y publica BPR002 al activar la primera salida. BPR002 usa `semilla + 1` con aritmética modular de 64 bits. El segundo interruptor lleva a MAP02. `-procexport` escribe `build-procedural-generated/room-v2-<mapa>-<semilla>.wad`; por defecto no se escribe ningún WAD. Véase [ARCHITECTURE.md](ARCHITECTURE.md) para el recorrido y la propiedad de los lectores.

- `Vertex`, `Linedef`, `Sidedef`, `Sector`, `Thing`, `Map` y `RoomProfile` en `src/procedural/proc_map.h`; modelo sin punteros al nivel activo.
- `GenerateRoom`: 512 × 512 × 128 en el perfil inicial, contorno horario convexo, cuatro caras, inicio `(256,256)` mirando al norte, salida por uso `Exit_Normal`/243 en pared norte.
- Materiales del adaptador: STARTAN3, FLOOR0_1, CEIL1_1 y SW1BRCOM. La textura del interruptor se repite a lo largo de esa pared; toda la línea activa la misma salida. No se incluyen imágenes del IWAD.
- RNG SplitMix64 v1 local, aritmética uint64 definida; semilla decimal de 0 a 18446744073709551615, valor predeterminado 12345. Varía la iluminación entre 176 y 208 en pasos de 8. Las dimensiones permanecen fijas en este prototipo.
- `WriteUDMF`: orden fijo, enteros y locale clásico; comentario con versión/semilla. `WriteWAD`: PWAD little-endian con BPR001, TEXTMAP, ENDMAP y MAPINFO; salida MAP02, sin nodos precalculados.
- `ValidateRoom`: topología del subconjunto convexo, referencias, orientación, alturas, iluminación, nombres, holgura del jugador y una salida válida. No es un validador general de mapas arbitrarios.
- Activación en el motor: `-procedural -seed 12345`. `-rngseed` conserva su función original y no interviene en los bytes generados. Se rechazan opciones de red, demos, bots, carga o selección de mapa incompatibles con el prototipo.
- Exportación en `build-procedural-generated/room-v1-<semilla>.wad`, relativa al directorio de trabajo. Un archivo existente solo se reutiliza si sus bytes coinciden; no se sobrescribe un WAD distinto. No ejecutar simultáneamente dos generadores sobre el mismo destino.
- `src/procedural/tests/` compila un ejecutable de pruebas independiente con el mismo módulo. Puede exportar el artefacto de semilla 12345 pasando una ruta como único argumento.

La autorización de FASE 1.0 sustituye la propuesta anterior de usar solo un ejecutable separado: ahora existe activación dentro de UZDoom. Las secciones siguientes conservan el diseño futuro; no implican que catálogo, persistencia procedural, prefabs o red ya estén implementados.

La entrada de contenido es un IWAD válido y, opcionalmente, PWAD/PK3 cargados mediante UZDoom. BlooM original y BlooM Eternal son mods PK3 dependientes de un IWAD compatible. Ninguno es obligatorio para generar mapas. El catálogo procede del conjunto final cargado, no de todos los archivos disponibles en `wads/`.

### UZBloom Advanced Level Design Director (FASE 1.4)

Estado: **en curso**. Código en `src/procedural/obsidian/v20_director.h/.cpp`. Con el perfil clásico `Context::director` es nulo y ningún gancho se ejecuta.

#### 1.4.0 — Análisis del pipeline (hecho)

- v20 produce un **árbol** de habitaciones: cada brote del Grower crea una habitación nueva unida a otra existente, y `Connect_finalize` convierte esos enlaces en conexiones. El estilo `cycles` de `defs.lua` no lo usa ningún código, y `is_cycle` solo se consulta (alturas en `Room_floor_ceil_heights`, iluminación en `Layout_indoor_lighting`), nunca se asigna. El jugador vuelve siempre por el mismo camino.
- `Quest_make_quests` divide el árbol en quests cerrando una conexión (`Quest_eval_divide_at_conn` recorre los dos lados sin pasar por ella). Una conexión que cierre un ciclo antes de esa división rompería el reparto de llaves.
- Las habitaciones casi nunca se tocan: `Area_divvy_up_borders` reparte los seeds libres entre habitaciones como áreas `void` o `scenic`. En el corpus, la mayoría de los lados entre habitaciones distintas dan a esas áreas o a chunks (escaleras, armarios).
- Las alturas se deciden en `Room_floor_ceil_heights`, después de las puertas (`Room_reckon_doors`); las ventanas, en `Room_border_up`; los interruptores locales, en `Layout_add_traps`.
- Los directores de las fases 1.2.4b y 1.2.6 trabajan sobre el generador propio de BlooM, no sobre v20. Se reutilizan sus ideas (roles, intención validada, ahorro de retorno), no su código.

Puntos de intervención elegidos:

| Gancho | Momento | Decisión |
|---|---|---|
| `Director_begin_level` | antes de `Level_init` | patrón del mapa y flujo aleatorio propio (semilla, receta, nombre del nivel) |
| `Director_after_grower` | tras `Grower_create_rooms` | **puentes**: extiende un área de suelo sobre 1–2 seeds libres hasta tocar una habitación a 3 o más habitaciones de distancia en el árbol |
| `Director_after_quests` | tras `Quest_make_quests` | conexiones circulares (`is_cycle`, fuera de la división en quests) según la relación de cerraduras |
| `Director_after_heights` | tras `Room_set_sky_heights` | resuelve cada conexión con las alturas reales |
| `Director_after_borders` | tras `Room_border_up` | instala las ventanas de las conexiones no transitables |
| `Director_verify` | tras el backend CSG | comprueba los recorridos sobre el mapa Doom |

#### 1.4.1 — Circularidad (primera entrega)

Relación de cerraduras entre las dos habitaciones (cerraduras de quest en la ruta desde el inicio):

- mismas cerraduras: bucle libre;
- una cerradura de diferencia: bucle con la misma cerradura (segunda puerta con llave, que el jugador puede ver antes de tener la llave);
- una contenida en la otra: atajo con interruptor en el lado de más cerraduras (barrotes `intraroom` de v20, interruptor en un armario de esa habitación);
- otro caso: solo una caída desde el lado de más cerraduras o una ventana.

Con las alturas reales: escalón de hasta 24 → bucle con puerta o arco; diferencia de 25 a 96 entre habitaciones con las mismas cerraduras → bucle con escalones (el `edge_steps` de `render.lua`, que v20 nunca alcanza, portado); diferencia mayor → caída de un solo sentido si la habitación baja no está tras más cerraduras que la alta; resto → ventana (según `anticipation`) o nada. Se exige altura libre de 112 (puerta) o 128 (ventana). Las puertas con llave de v20 solo existen de 2 seeds, así que el director usa aberturas de 2 seeds cuando la pared compartida lo permite.

Patrones (`main_loop`, `hub`, `figure_eight`, `nested`, `spiral`, `parallel`, `vertical_return`) son **preferencias** de puntuación al elegir pares: longitud de la ruta cerrada, paso por el hub, solape con bucles ya elegidos (un cruce para la figura de ocho, contención para los anidados), retorno de habitaciones tardías a tempranas y preferencia por caídas. No se garantiza que el patrón elegido aparezca: depende de las habitaciones que se tocan.

No implementado todavía en 1.4.1: anidamiento y figura de ocho verificados como tales, retorno a una misma sala por una tercera entrada como objetivo, atajos con interruptor observados en el corpus (implementados, ninguno se materializó), pasillos nuevos más largos que 2 seeds.

#### Principios de Romero: fuentes

Reglas documentadas por John Romero:

1. Según la [Doom Wiki](https://www.doomwiki.org/wiki/John_Romero): cambiar la altura del suelo al cambiar su textura; texturas de borde entre segmentos de pared y puertas distintos; alineación estricta de texturas; contraste en todo el nivel (luz y oscuridad, espacios estrechos y abiertos); si el jugador ve el exterior, debe poder llegar a él; varias zonas secretas en cada nivel; que el nivel haga volver al jugador a las mismas zonas varias veces; puntos de referencia fáciles de reconocer.
2. En su autobiografía *Doom Guy: Life in First Person* (citada en [I Cast Light!, 2024](https://icastlight.blogspot.com/2024/01/lessons-from-hell-john-romeros-level.html)): inicio que ofrezca decisiones o impresione; inicio acorde a su propósito; reutilizar zonas para afianzar la comprensión del espacio; contraste en luz, sonido y acción; cambios de textura de pared o suelo acompañados de cambio de altura o textura de borde; al menos cuatro secretos; al resolver una parte, el jugador ya sabe adónde ir; aprovechar las capacidades del motor.

Principios de FPS clásicos añadidos por UZBloom (no atribuidos a Romero): compresión y expansión espacial, anticipación visual de objetivos, ritmo de exploración y combate, atajos desbloqueables desde el lado posterior. La aplicación de estas reglas (1.4.2) está **pendiente**; 1.4.1 cubre la reutilización y el retorno.

#### Pendiente (1.4.2–1.4.5)

1.4.2 reglas constructivas, espaciales y lumínicas; 1.4.3 relaciones visuales verificadas y landmarks con prefabs de v20; 1.4.4 transformaciones y ritmo de combate; 1.4.5 corpus diferencial, plantas y partidas completas.

## Contratos entre componentes

| Contrato propuesto | Entrada | Salida | Invariantes |
|---|---|---|---|
| `ProcContentCatalog` | Estado final de recursos de UZDoom y manifiesto de carga | Catálogo inmutable de materiales, clases y capacidades | Respeta prioridades y reemplazos; no carga nuevos mods; orden canónico por identificadores estables |
| `ProcProfileResolver` | Perfil externo, catálogo, parámetros y versión de esquema | `ProcResolvedProfile` o diagnósticos | Todas las referencias requeridas resueltas; roles explícitos; ninguna dependencia implícita de BlooM |
| `ProcPrefabLibrary` | Mapas UDMF y manifiestos de conectores | Prefabs normalizados e inmutables | Límites, referencias internas/externas y transformaciones permitidas conocidos |
| `ProcCampaignPlanner` | Definición de campaña, semilla raíz y estado persistente | `ProcMapRequest` y plan de transiciones | Identidades estables; no modifica el nivel activo; decide el siguiente destino antes de salir |
| `ProcGenerator` | `ProcMapRequest`, perfil, prefabs y RNG propio | `ProcMapIR` | Datos por valor e índices; sin punteros a `FLevelLocals`, actores o texturas del motor |
| `ProcValidator` | Modelo, perfil de movimiento y catálogo | `ProcValidationReport` | Fallos estructurales impiden publicar; reparaciones/reintentos limitados y deterministas |
| `ProcMapWriter` | Modelo validado y metadatos | `ProcMapArtifact` | UDMF/WAD canónico; mismos datos producen los mismos bytes; sin recursos comerciales embebidos |
| `ProcMapProvider` | Identidad de mapa y artefacto preparado | Adaptador compatible con apertura original | Resolver no genera ni consume RNG; propiedad de memoria explícita; identidad disponible antes de `P_CheckMapData` |
| `ProcCampaignStore` | Artefactos, manifiestos y estado de campaña | Estado persistente versionado | Permite reabrir el mapa exacto antes de restaurar guardados y hubs |
| `ProcCoopCoordinator` | Receta, participantes y hashes | Acuerdo de carga o rechazo | Todos confirman el mismo artefacto y configuración antes de simular; no altera partidas tradicionales |

Las interfaces C++ concretas, formato binario de persistencia y protocolo de red requieren diseño posterior. La tabla define responsabilidades, no clases que puedan invocarse hoy.

## Datos mínimos

### `ProcMapRequest`

Identificador de campaña y mapa; índice o ruta dentro de la campaña; semilla raíz y subsemilla del mapa; versión del generador y del algoritmo RNG; identificador/versión del perfil; parámetros normalizados; manifiesto ordenado y hashes de recursos; número y capacidades de jugadores; destino previsto de la salida.

No depender del reloj, rutas absolutas de la máquina, orden de tablas hash ni del estado del RNG de combate. No usar números de textura como identidad persistente.

### `ProcMapIR`

Vértices, sectores, caras, líneas y entidades mediante índices estables; materiales por identificadores; propiedades UDMF tipadas; conectores; tags/TIDs/IDs; posiciones de inicio; enlaces de salida. Validar rangos y referencias antes de convertirlos en punteros del motor.

Las coordenadas tendrán cuantización y límites explícitos. Para el primer prototipo se propone cuadrícula entera, planos horizontales y rotaciones de 90 grados cuando se incorporen prefabs. No prometer determinismo entre plataformas para operaciones flotantes arbitrarias.

### `ProcMapArtifact`

Bytes del mapa WAD con `TEXTMAP`, identidad lógica, versión de formato, hash de contenido propuesto SHA-256 y manifiesto de dependencias. Guardar sin marcas temporales variables en los bytes canónicos. La serialización UDMF debe fijar orden de elementos, propiedades, codificación y separador decimal.

El checksum original de `MapData` se conserva para compatibilidad; no reemplaza el manifiesto procedural. La exportación WAD solo incluye geometría, metadatos propios y referencias. Empaquetar activos de terceros requiere autorización y licencia, no es una consecuencia automática de exportar.

### `ProcValidationReport`

Cada diagnóstico contendrá código estable, gravedad, etapa, mapa/prefab, índice o identificador del elemento, referencia problemática y explicación. Categorías propuestas: `MissingResource`, `InvalidReference`, `InvalidGeometry`, `UnreachableExit`, `UnsupportedFeature`, `GenerationBudgetExceeded`, `ArtifactMismatch`, `IncompatibleVersion`.

Los avisos no deben ocultar errores fatales. Ante error, no publicar parcialmente ni sustituir silenciosamente materiales o actores. El estado anterior de campaña permanece válido. La política de fallback, si existe, debe ser explícita y formar parte de la receta.

## Orden y propiedad

1. UZDoom selecciona y valida IWAD y mods, compila scripts y resuelve recursos.
2. Se congela una vista del catálogo para la receta. Cualquier cambio de recursos invalida ese catálogo.
3. Se genera el modelo fuera del nivel activo. Un futuro trabajo en segundo plano solo utilizará datos inmutables; no se presupone que los subsistemas del motor sean seguros entre hilos.
4. Se valida y serializa. El artefacto se publica completo antes de consultar/cargar el destino.
5. El proveedor mantiene buffers y lectores vivos hasta que termine su uso; el almacén conserva el artefacto mientras pueda referenciarlo una partida, hub o transición.
6. Se utiliza el cargador y la creación de actores originales. No generar desde cada consulta de existencia.

Recomendada la retención de artefactos exactos en guardados o caché persistente verificable. Guardar solo semillas se considera insuficiente después de actualizar el generador. La política de espacio y migración de campañas infinitas queda pendiente.

## Catálogo y aparición de actores

Los perfiles asignarán roles, grupos, pesos y condiciones a clases efectivas. El descubrimiento por herencia o flags ofrece candidatos, no una prueba de balance ni de seguridad de aparición. Respetar `GetReplacement`, `ShouldSpawn`, dificultad, clases de jugador y filtros de cooperativo de `SpawnMapThing`.

En el parser actual, `UDMFParser::ParseThing` interpreta `type` como número de editor y consulta `DoomEdMap`. Para la primera versión, utilizar números existentes y válidos. La selección por nombre de clases sin DoomEdNum necesita un adaptador o asignación declarativa de alcance controlado; no inventar que UDMF ya lo permite ni modificar globalmente números de otros mods.

## Prefabs

Contrato inicial: mapa UDMF más manifiesto externo con ID, versión, dimensiones, origen, conectores, recursos y transformaciones autorizadas. Tras composición, reconstruir BSP y blockmap del mapa completo; no concatenar nodos de los prefabs.

Remapear tags/TIDs/IDs por su significado. No desplazar todos los argumentos numéricos de especiales: muchos no son referencias. ACS compilado, portales y polyobjects requieren contratos específicos; quedan fuera del primer subconjunto. No reinterpretar arbitrariamente propiedades `user_` de un mod.

## Determinismo y cooperativo

Identidad de una generación: semilla + versión de algoritmo/generador + perfil normalizado + prefabs + recursos ordenados + parámetros de partida que afecten al mapa. Subflujos independientes para topología, materiales, población y recompensas.

El RNG procedural usa SplitMix64. La receta v2 deriva las subsemillas mediante dominios e identificadores estables. La simulación conserva su propio `rngseed` y sus flujos.

La red existente sincroniza datos de partida y verifica recursos; se propone añadir receta, versión y hash procedural con barrera de carga. El anfitrión decide el resultado canónico. Generación local verificada y transferencia del artefacto son alternativas por evaluar. Ninguna variante autoriza distribuir activos comerciales. No habilitar procedural cooperativo hasta superar sus pruebas; el cooperativo tradicional permanece disponible.

## Primera prueba de concepto propuesta

### Alcance

Generar desde C++ una habitación rectangular UDMF con suelo, techo, cuatro paredes, un inicio de jugador y una salida activable. El núcleo recibe materiales y destino mediante un pequeño perfil de prueba externo al algoritmo. No requiere BlooM, nuevos lumps, campaña roguelike, prefabs ni red procedural.

Se recomienda inicialmente un ejecutable de prueba C++ separado, en una carpeta de compilación nueva, que invoque el módulo generador y escriba un WAD. No existe aún ese target. El artefacto se cargaría al iniciar UZDoom con `-iwad` y `-file`, evitando fingir que ya existe montaje dinámico. La posterior integración en memoria deberá reutilizar la misma generación.

### Geometría y recursos

- Dimensiones de ensayo propuestas: 512 × 512 unidades, suelo 0 y techo 128, cuatro vértices, cuatro líneas no degeneradas, caras orientadas hacia el sector y un sector cerrado.
- Inicio de jugador en el interior, con espacio libre y filtros de aparición correctos.
- Namespace UDMF `ZDoom`; materiales existentes resueltos desde el IWAD y recursos del motor. Nombres concretos se eligen en el perfil, no en el algoritmo.
- Una pared con activación por uso y especial `Exit_Normal`. El código actual contiene `LS_Exit_Normal` y la entrada 243 en [src/playsim/p_lnspec.cpp](src/playsim/p_lnspec.cpp). Debe probarse orientación, alcance y activación, no basta con escribir el número.
- Nombre propuesto de mapa de ensayo `BPR001`, comprobando colisiones con contenido cargado.
- WAD con marcador, `TEXTMAP` y `ENDMAP`; sin nodos precalculados para ejercitar el constructor interno. Metadatos mínimos mediante MAPINFO original, sin parser nuevo.
- Destino de salida explícito y existente, por ejemplo `MAP02` solo en un perfil de pruebas de Doom II. El motor universal no presupone ese nombre ni ese IWAD.

### Ejecución y aceptación futura

Ejemplo de invocación previsto, no ejecutado y con artefacto aún inexistente:

```bat
uzdoom.exe -iwad "..\wads\Doom2.wad" -file "generated\poc-room.wad" -noautoload +map BPR001
```

Aprobación técnica: carga sin errores estructurales ni recursos ausentes; BSP/blockmap construidos; jugador dentro del sector, movimiento y colisiones correctos; suelo, techo y paredes visibles; salida carga el destino real; mismos parámetros producen el mismo hash; WAD abre en UDB; IWAD ausente se rechaza por el flujo original; no requiere `bloom.pk3`; el modo tradicional supera regresión. Exportar una habitación por sí solo no demuestra campañas, guardados ni cooperativo procedural.
