# Prefabs de UZBloom: formato y convenciones (versión 1)

Estado: **objetivo aprobado** (FASE 1.5, autorizada el 2026-12-02). Este documento es el contrato entre las herramientas que crean prefabs (por ejemplo, Prefab Forge) y el ensamblador de UZBloom. Si una herramienta y este documento discrepan, manda este documento. Lo que el motor comprueba lo comprueba también el validador (`uzb_prefab check`).

Un **prefab** es una pieza de arquitectura hecha a mano que el ensamblador coloca, gira, une con otras y puebla para construir un mapa procedural. Puede ser una sala, varias salas, un pasillo, una pieza de decoración con geometría o un grupo de actores.

## 1. Archivos

- Cada prefab es **un mapa UDMF** (`namespace = "zdoom";`) dentro de un WAD. Un WAD puede contener muchos prefabs; el nombre del mapa (`PF0001`, `HALL_A`…) es libre, de hasta 8 caracteres, y es único dentro del WAD.
- Los WAD de prefabs van en la carpeta **`prefabs/`** de un PK3 (en cualquier subcarpeta: `prefabs/doom/techbase.wad`, `prefabs/decoration/furniture.wad`…). **No** van en `maps/`, que UZDoom trata como niveles jugables.
- El catálogo se construye con los recursos cargados, en su orden de carga. Un prefab se identifica por la ruta de su WAD y el nombre del mapa. Si dos archivos cargados tienen la misma ruta, gana el último cargado, como cualquier otro recurso.
- Solo se leen `TEXTMAP` y `ENDMAP`. Se ignoran `ZNODES`, `BLOCKMAP`, `REJECT`, `BEHAVIOR`, `SCRIPTS` y `DIALOGUE`: los nodos se construyen al cargar el mapa final y las salas no usan ACS propio (véase §6).
  - Prefab Forge 1.0 escribe `BEHAVIOR` y `SCRIPTS` tras el `TEXTMAP` de las piezas que tienen scripts. El motor los ignora hasta la parte 2 de la FASE 1.6 (scripts propios de cada pieza).

## 2. Ficha del prefab

Cada prefab tiene **exactamente una** cosa de tipo **32740** (`UZBPrefabInfo`). En una sala puede ir en cualquier punto; en una decoración marca el **punto de anclaje** que el ensamblador hace coincidir con el hueco. Sus campos propios:

| Campo | Tipo | Valores | Por defecto |
|---|---|---|---|
| `user_kind` | cadena | `room`, `section`, `hallway`, `junction`, `decor`, `skybox` (véase la tabla de categorías) | obligatorio |
| `user_zone` | cadena | grupo de material del arte de la pieza (`doom`, `blood`, `neutral`…; los nombres los define el mod) | `neutral` |
| `user_target` | cadena | solo en `decor`: zonas donde se puede colocar, separadas por comas, o `any` | `any` |
| `user_role` | cadena | `start`, `exit`, `any` | `any` |
| `user_weight` | número | frecuencia relativa en el sorteo (> 0) | 1 |
| `user_minlevel`, `user_maxlevel` | entero | rango de mapas del episodio en que puede salir | 1, 99 |
| `user_keepthings` | booleano | conservar los monstruos y objetos colocados a mano | `false` |
| `user_norotate` | booleano | no girar la pieza | `false` |
| `user_size` | número | solo en `decor`: radio que ocupa, en unidades | calculado |

Categorías (`user_kind`):

| Valor | Qué es | Uso en la versión 1 |
|---|---|---|
| `room` | Una sala | Sí |
| `section` | Varias salas unidas | Sí (como `room`) |
| `hallway` | Pasillo | Sí (une salas) |
| `junction` | Cruce o bifurcación | Sí (une salas) |
| `decor` | Decoración: grupo de actores o isla de geometría | Sí, en huecos |
| `skybox` | Escena del cielo: sectores cerrados con una cámara de cielo `SkyViewpoint` (9080) | Sí: una por mapa, aparte |

Las demás categorías de Prefab Forge (`entrance`, `wall`, `corner`, `window`, `stair`, `lift`, `courtyard`, `arena`, `landmark`, `secret`) se aceptan en `user_kind`, pero el ensamblador de la versión 1 las ignora con un aviso. Se activarán en versiones posteriores.

`skybox` (desde 2026-12-02): la escena que se ve en el cielo, como el skybox de un mapa hecho a mano. Reglas: sin conectores (error `BadConnector`), con sectores y con al menos una cosa `SkyViewpoint` (9080; sin ella, error `NoSkyViewpoint`; con varias, aviso y se usa la primera); sin especial de salida. El ensamblador sortea una por mapa entre las de ese nivel (por `user_weight`, `user_minlevel` y `user_maxlevel`; la zona no cuenta), con la probabilidad de la opción `skybox` de `PROCINFO` (1 por defecto). La pone entera a 1024 unidades al este del mapa (al oeste si no cabe), sin unirla a nada; deja su primera `SkyViewpoint` con tid 0, que la hace el cielo de todo el nivel, y quita las cosas que no son decoración (monstruos, objetos, llaves, inicios). El sorteo va al final, así que el resto del mapa es idéntico con o sin piezas de cielo. Los techos `F_SKY1` de las salas muestran la escena; los techos de cielo de la propia escena muestran el cielo de `sky`.

`decor` en el modelo de BlooM: «Doom Decoration» son piezas de arte Blood para zonas Doom (`user_zone = "blood"`, `user_target = "doom"`); «Blood Decoration» son piezas de arte Doom para zonas Blood (`user_zone = "doom"`, `user_target = "blood"`); la decoración neutra lleva `user_target = "any"`.

## 2b. Eventos aleatorios (FASE 1.6)

Las piezas no necesitan nada para tener eventos: el ensamblador los pone si `PROCINFO` declara `events`. En una sala elegida coloca:
- un disparador `UZBEventTrigger` (32743) en el sector por el que se entra, que ejecuta una vez el script con nombre (`ACS_Execute` por nombre) con los argumentos `(spots, tag, level)`;
- de 1 a `eventspots` puntos de mapa (9001) con el tid `spots`, repartidos por los sectores alcanzables de la sala;
- la etiqueta `tag` en todos los sectores de la sala (en `moreids` si ya tenían una).

Un mod escribe sus propios eventos con esa firma en una biblioteca ACS (`#library`, cargada con `LOADACS`) y los nombra en `events`.

## 3. Conectores

Un conector es una **línea de una sola cara** (pared) del borde de la sala marcada con:

- `user_conn = "open"`: paso abierto; nunca lleva puerta (desde 2026-12-03);
- `user_conn = "door"`: el ensamblador pone siempre una puerta. Las puertas con llave solo van en conectores `door` del camino a la salida; sin ninguno, el mapa no tiene llave.
- Un conector `open` solo se une con otro `open` y uno `door` con otro `door`. Los pasillos y cuartos de salida que genera el propio ensamblador se adaptan al conector al que se unen.

Reglas:

- La sala queda al **lado frontal** de la línea (a la derecha de `v1 → v2`, como en cualquier mapa de Doom). El ensamblador abre la conexión hacia el otro lado.
- **Los conectores que marca el autor se respetan.** Solo son error una línea interior (de dos caras), una línea sin sector delante o un valor de `user_conn` distinto de `open`/`door`. Lo demás son avisos: `NarrowConnector` (menos de 64; por debajo de 32 el jugador no cabe y el conector no se usa), `WideConnector` (más de 512), `ConnectorSpecial` (el especial se quita en el trozo que se abre), `CrowdedConnector` (una línea a menos de 32 unidades por fuera: si la unión choca, el ensamblador prueba otra combinación), `LowConnector` y `DeadlyConnector`.
- **Paredes que deja un conector** (desde 2026-12-03): un conector sin usar, o el trozo que sobra junto a una junta, toma la textura de la pared de al lado (la anterior, o si no la siguiente, por largo que sea el tramo de líneas selladas), con el desplazamiento horizontal que la continúa, su desplazamiento vertical, su escala y su anclaje. Las paredes laterales de la junta usan esa misma textura. Lo mismo vale para las líneas marcadas `user_cut = true`: Prefab Forge las marca al recortar un borde que era abierto, porque les pone una textura provisional (STARTAN3). Un contorno cerrado de líneas selladas, sin pared que continuar, toma la textura de pared más usada en los sectores que lo forman (si no hay, la de sus escalones, y si no, la más usada del mapa), con el desplazamiento continuado a lo largo del contorno.
- **Pendientes por vértice** (desde 2026-12-03): las cosas 1504 y 1505 (altura del suelo o del techo en el vértice donde están) llevan altura absoluta; cuando el ensamblador sube o baja la pieza, su altura se mueve lo mismo que los sectores. Las demás cosas de pendiente (9500–9503, 1500, 1501) miden desde el plano del sector y no necesitan nada.
- **Paredes marcadas seguidas = un conector** (desde 2026-12-03): las líneas marcadas que van una detrás de otra en línea recta, en el mismo sentido y compartiendo vértice, forman un solo conector aunque las corten los sectores de detrás. Es el caso de una pared partida por un escalón o una franja junto a ella. Si una de ellas es `door`, todo el conector es puerta. Su sector, alturas y textura son los del trozo del centro; la junta abre todos los trozos que cubre. Prefab Forge cambia la fila entera con un solo clic.
- Longitud recomendada **de 64 a 512 unidades**, mejor múltiplo de 64. Dos conectores se unen por el ancho del menor, centrado; el ensamblador acepta uniones desde 32 unidades (el ancho del jugador).
- Altura libre donde se pisa delante del conector: **72 unidades o más** sin aviso; entre la altura de paso y 72, aviso `LowConnector` (por debajo de 56 el jugador se agacha); por debajo de la altura de paso, error. La altura de paso es 28 si el jugador puede agacharse (lo normal en el motor) y 56 con `crouch = 0` en `PROCINFO`. Si un 3D floor sólido (también uno de tipo Vavoom) cubre el suelo de ese sector, cuenta su cara superior: el ensamblador une los conectores a esa altura.
- Si el sector de delante es mortal (`Damage_InstantDeath`, especial de sector 115) y tiene un 3D floor sólido encima, el conector se apoya en esa pasarela; sin pasarela es un aviso `DeadlyConnector` (la junta quedaría en el fondo) y decide el autor.
- Camino dentro de la pieza: escalones de hasta 24 unidades, y desde 2026-12-02 también escalones que se suben saltando, hasta la altura `jump` de `PROCINFO` (32 por defecto; BlooM, 48), si encima quedan 56 unidades libres. Prefab Forge tiene el selector «Salto» con ese mismo valor.
- Recomendado: alineados con los ejes y con los extremos en una rejilla de 16. Un conector diagonal solo se une con otro de la dirección opuesta exacta.
- Si el ensamblador no usa un conector, queda como la pared que es. Por eso su textura central debe ser una pared normal.
- Ningún otro elemento del prefab puede quedar a menos de 32 unidades **por fuera** de un conector (ahí va la junta).

## 4. Huecos de decoración

Cosa de tipo **32741** (`UZBPrefabSlot`):

| Campo | Valores | Por defecto |
|---|---|---|
| `user_place` | `floor`, `wall`, `ceiling` | `floor` |
| `user_size` | radio libre en unidades | 32 |
| `user_zone` | fuerza la zona del hueco | la de la sala |

En `wall`, el ángulo de la cosa apunta hacia el interior de la sala. Los huecos `wall` y `ceiling` solo reciben grupos de actores. Si una sala no tiene huecos, el ensamblador puede crear huecos de suelo en zonas amplias, lejos de conectores y de rutas estrechas (§8).

## 5. Puntos de juego

Cosa de tipo **32742** (`UZBPrefabSpot`) con `user_spot`:

- `start`: inicio del jugador (solo en salas con `user_role = "start"` o `any`);
- `key`: posible sitio de una llave;
- `monster`: posible sitio de un monstruo o de un grupo (`user_count`, por defecto 1);
- `item`: posible sitio de un objeto.

Los inicios de jugador (tipos 1–4 y 11) y las llaves colocadas a mano se eliminan; para indicar sitios se usan estos puntos. Los monstruos y objetos colocados a mano se eliminan salvo que la ficha diga `user_keepthings = true`. La decoración (lámparas, árboles, cadáveres, luces, sonidos ambientales…) siempre se conserva.

El ángulo de la cosa se respeta. Las cosas 32740–32742 nunca llegan al mapa final.

## 6. Contenido admitido

- **Geometría:** cualquier campo UDMF de vértices, líneas, caras y sectores se copia tal cual (escalas, offsets, luz, color, brillo, alturas de vértice `zfloor`/`zceiling`, planos `floorplane_*`/`ceilingplane_*`, flags…). Los campos desconocidos también se copian.
- **3D floors, `Transfer_Heights`, `Plane_Copy` y similares:** admitidos. Sus sectores de control van **dentro del mismo prefab**, en cualquier posición. Si no comparten vértices con la sala y el jugador no puede pisarlos, el ensamblador los traslada a una fila por debajo del mapa, donde no estorban. Una herramienta que recorta salas debe llevarse los sectores de control cuyo especial apunta a la etiqueta de un sector recortado; por ejemplo, la hiedra o la hierba sobre un suelo Doom hecha con un 3D floor fino. Prefab Forge lo hace y los aparta 256 unidades por debajo de la pieza.
- **Líneas de una cara:** `sideback = -1` equivale a no tener cara trasera (corregido el 2026-12-02; antes el validador lo tomaba como línea de dos caras).
- **Pendientes:** `Plane_Align` (181) es válido si la línea y sus dos sectores están en el prefab. Prefab Forge debería convertir las pendientes cuyo sector vecino quede fuera en planos explícitos.
- **Tags, IDs de línea y TID:** coherentes dentro del prefab. El ensamblador los renumera al unir piezas. Toda referencia debe apuntar a algo del mismo prefab.
- **Especiales:** solo los de la tabla de referencias del motor (`src/procedural/prefab/prefab_specials.cpp`): puertas, suelos, techos, ascensores, escaleras, luces, scroll, 3D floors, transferencias, teletransportes, cosas, salidas, etc. Un especial desconocido con argumentos no nulos es un error.
- **No admitidos en la versión 1:**
  - polyobjects: especiales 1–8, 59, 86–93 y 283, y cosas 9300–9303;
  - ACS por sala: especiales 80–85, 158 y 226, `arg0str`, lumps `BEHAVIOR`/`SCRIPTS`. Las bibliotecas ACS globales del mod (`LOADACS`) sí siguen activas en el mapa final;
  - portales (51, 57 y 301);
  - especiales con cerradura (`locknumber`, o el argumento de cerradura de 13 y 202): las cerraduras y las llaves las pone el ensamblador en las juntas;
  - interpolación de cámara (9070–9075).
- **Alturas:** libres. El ensamblador sube o baja la pieza entera para igualar los suelos de los conectores que une.
- **Decoración con geometría** (`decor` con sectores): el suelo de alrededor se toma como altura 0 y el techo es el del sector anfitrión. Su contorno exterior son líneas de una cara que el ensamblador convierte en dos caras sobre el sector anfitrión. Se coloca entera dentro de un solo sector, a 16 unidades o más de cualquier línea.
- **Sectores peligrosos:** el modelo de progresión nunca pasa por el suelo de un sector mortal (`Damage_InstantDeath` o `damageamount` de 1000 o más). Como en el motor (`P_ActorInSpecialSector` solo daña sobre `LowestFloorAt`), un 3D floor sólido sobre ese sector es camino seguro: las pasarelas de BlooM sobre sus abismos. Un conector delante de un sector así se apoya en la pasarela. Los sectores dañinos (nukage, lava…) sí son camino, pero en ellos no se colocan el inicio, las llaves, los objetos, los monstruos ni la decoración.

## 7. Transformaciones

- **Traslación:** cualquiera. Los flats se mantienen alineados ajustando `xpanning*`/`ypanning*`.
- **Giro:** 0°, 90°, 180° o 270°, salvo `user_norotate`. Se ajustan `rotationfloor`/`rotationceiling`, los ángulos de las cosas y los planos de las pendientes.
- **Espejo:** no en la versión 1, porque cambiaría el sentido de las texturas de pared.
- **Desplazamiento vertical:** se suma a las alturas de los sectores, a las alturas de vértice y a los planos.

## 8. Lo que hace el ensamblador (resumen)

1. Elige la sala inicial (una con sitio para el jugador junto a sus conectores y, si las hay, con dos o más conectores alineados con los ejes) y va añadiendo salas, pasillos y cruces por sus conectores, sin solapes, hasta el tamaño del nivel. Mientras quedan pocos conectores libres solo elige piezas que abren camino. Donde no cabe ninguna pieza del catálogo puede construir un pasillo recto a medida (opción `corridors`).
2. Cada unión es una **junta** de 16 unidades: paso abierto o puerta, que puede llevar llave.
3. Coloca la sala de salida, las llaves antes de sus puertas, los monstruos y los objetos.
4. Reparte las zonas de material en grupos de salas (`zones`, `zonecluster`) y decora los huecos según la zona y un campo de intensidad de invasión.
5. Pone overlays de pared según la zona de cada sala.
6. Comprueba el mapa final: geometría, sectores cerrados y progresión desde el inicio hasta la salida con las llaves.

Si no hay ninguna sala de salida que quepa, crea un cuarto de salida mínimo alineado con un conector libre; si tampoco cabe, retira las últimas salas colocadas. Si una decoración no cabe, se omite. Si a una llave no le encuentra sitio, quita la cerradura de su puerta: el mapa sigue siendo completable. Un intento con menos de la mitad de las salas previstas (mínimo 3) se rechaza y se genera otro desde el mismo flujo de la semilla; el último intento acepta un mapa pequeño. Cada intento cuesta milisegundos. Los parámetros se fijan en `PROCINFO` (véase [LUMP_SPEC.md](LUMP_SPEC.md)).

## 9. Derechos

No se distribuye geometría extraída de mapas comerciales que el autor no pueda distribuir. Los prefabs por referencia (extraídos en tiempo de ejecución del IWAD cargado) quedan **pendientes** para una versión posterior.

## 10. Validador

`uzb_prefab check <archivo.wad> [...]` revisa cada prefab y lista sus errores y avisos con un código estable:

- `ParseError`, `BadNamespace`: el `TEXTMAP` no es UDMF válido o su namespace no es `zdoom`;
- `NoInfo`: falta la ficha o hay más de una;
- `BadKind`, `BadZone`: valor no válido en la ficha (incluye `user_weight` ≤ 0 y una sala `exit` sin especial de salida 74, 75, 243 o 244);
- `BadSlot`, `BadSpot`: `user_place` o `user_spot` no válidos;
- `BadConnector`: conector de dos caras, fuera de 64–512, sin altura libre, delante de un sector mortal, con especial o con una línea en la franja exterior de 32;
- `UnsupportedSpecial`, `UnsupportedThing`: polyobjects, ACS, portales, especiales desconocidos o especiales con cerradura;
- `DanglingReference`: tag, ID o TID sin destino en el prefab;
- `Unreachable`: un conector no se alcanza desde cada uno de los demás, o un punto o la salida no se alcanzan, con las reglas de movimiento de Doom (escalones de 24, 56 de altura libre, caídas, puertas, ascensores, teletransportes, pendientes, alturas de vértice, 3D floors sólidos y agua nadable);
- `BadGeometry`: líneas que se cruzan;
- `NoConnector`: sala sin conectores, o pasillo o cruce con menos de dos.

Avisos (no excluyen el prefab):
- `LowConnector`: conector con techo bajo (menos de 72; menos de 56, agachado);
- `DeadlyConnector`: conector ante un sector mortal sin pasarela;
- `OpenSector`: sector sin contorno cerrado;
- `UnreachableArea`: menos de la mitad del suelo es alcanzable desde los conectores (sala pobre);
- `RemovedThing`: inicios de jugador o llaves que el ensamblador quitará;
- `LaterKind`: categoría que la versión 1 aún no usa.

`uzb_prefab json <wad>` da el veredicto de cada prefab en JSON. Es la misma respuesta que la de `uzb_prefab serve` y la del validador WebAssembly integrado en Prefab Forge (`CheckJson`, en `src/procedural/prefab/prefab_check.cpp`).

Un prefab con errores no entra en el catálogo. El motor informa del motivo en la consola. Otras órdenes de la herramienta: `uzb_prefab explain <wad> <mapa>` muestra por qué un prefab no es válido (alcance de cada conector y líneas que bloquean) y `uzb_prefab fix <entrada.wad> <salida.wad>` quita las marcas de conector que el validador rechaza (pensado para material de prueba).
