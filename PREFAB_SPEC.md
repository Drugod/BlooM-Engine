# Prefabs de UZBloom: formato y convenciones (versión 1)

Estado: **objetivo aprobado** (FASE 1.5, autorizada el 2026-12-02). Este documento es el contrato entre las herramientas que crean prefabs (por ejemplo, Prefab Forge) y el ensamblador de UZBloom. Si una herramienta y este documento discrepan, manda este documento. Lo que el motor comprueba lo comprueba también el validador (`uzb_prefab check`).

Un **prefab** es una pieza de arquitectura hecha a mano que el ensamblador coloca, gira, une con otras y puebla para construir un mapa procedural. Puede ser una sala, varias salas, un pasillo, una pieza de decoración con geometría o un grupo de actores.

## 1. Archivos

- Cada prefab es **un mapa UDMF** (`namespace = "zdoom";`) dentro de un WAD. Un WAD puede contener muchos prefabs; el nombre del mapa (`PF0001`, `HALL_A`…) es libre, de hasta 8 caracteres, y es único dentro del WAD.
- Los WAD de prefabs van en la carpeta **`prefabs/`** de un PK3 (en cualquier subcarpeta: `prefabs/doom/techbase.wad`, `prefabs/decoration/furniture.wad`…). **No** van en `maps/`, que UZDoom trata como niveles jugables.
- El catálogo se construye con los recursos cargados, en su orden de carga. Un prefab se identifica por la ruta de su WAD y el nombre del mapa. Si dos archivos cargados tienen la misma ruta, gana el último cargado, como cualquier otro recurso.
- Se leen `TEXTMAP`, `ENDMAP` y, desde la FASE 1.6 (parte 2, 2026-12-07), el `BEHAVIOR` que haya entre los dos: los scripts compilados de la pieza (§6b). Se ignoran `ZNODES`, `BLOCKMAP`, `REJECT`, `SCRIPTS` y `DIALOGUE`: los nodos se construyen al cargar el mapa final, y `SCRIPTS` es solo el código fuente.
  - Prefab Forge escribe `BEHAVIOR` y `SCRIPTS` tras el `TEXTMAP` de las piezas que tienen scripts.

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
- **Conector sin usar con textura propia** (desde 2026-12-05, receta 8): si la línea del conector tiene textura media, se queda con ella, con sus desplazamientos; el autor elige así cómo se ve la pared cuando no se usa. Un borde de corte (`user_cut`) no cuenta como textura propia.
- **Paredes que deja un conector** (desde 2026-12-03): un conector sin usar y sin textura propia, o el trozo que sobra junto a una junta, toma la textura de la pared de al lado (la anterior, o si no la siguiente, por largo que sea el tramo de líneas selladas), con el desplazamiento horizontal que la continúa, su desplazamiento vertical, su escala y su anclaje. Las paredes laterales de la junta usan esa misma textura. Lo mismo vale para las líneas marcadas `user_cut = true`: Prefab Forge las marca al recortar un borde que era abierto, porque les pone una textura provisional (STARTAN3). Un contorno cerrado de líneas selladas, sin pared que continuar, toma la textura de pared más usada en los sectores que lo forman (si no hay, la de sus escalones, y si no, la más usada del mapa), con el desplazamiento continuado a lo largo del contorno.
- **Paredes que muestran el cielo** (desde 2026-12-04, receta 6 del ensamblador): una pared de una sola cara sin especial, en un sector con el techo o el suelo `F_SKY1`, que no tiene textura media o es un borde de corte (`user_cut`) o un conector sin usar, recibe `Line_Horizon` (9) y no recibe textura. El motor dibuja entonces el suelo y el techo del sector hasta el horizonte: con los dos de cielo se ve solo cielo, como donde el mapa de origen seguía. Es el comportamiento de UZDoom con `Line_Horizon`; una pared de una cara sin textura y sin esa acción no muestra el cielo en UZDoom. Las paredes con otro especial o con textura propia no cambian. El informe del ensamblador las cuenta («N sky walls»).
- **Pendientes por vértice** (desde 2026-12-03): las cosas 1504 y 1505 (altura del suelo o del techo en el vértice donde están) llevan altura absoluta; cuando el ensamblador sube o baja la pieza, su altura se mueve lo mismo que los sectores. Las demás cosas de pendiente (9500–9503, 1500, 1501) miden desde el plano del sector y no necesitan nada.
- **Paredes marcadas seguidas = un conector** (desde 2026-12-03): las líneas marcadas que van una detrás de otra en línea recta, en el mismo sentido y compartiendo vértice, forman un solo conector aunque las corten los sectores de detrás. Es el caso de una pared partida por un escalón o una franja junto a ella. Desde 2026-12-05, solo si sus suelos distan 24 unidades como mucho (un escalón que el jugador sube): una repisa y el foso de debajo, en la misma pared, son dos conectores. Si una de ellas es `door`, todo el conector es puerta. Su sector, alturas y textura son los del trozo del centro; la junta abre todos los trozos que cubre. Prefab Forge cambia la fila entera con un solo clic.
- Longitud recomendada **de 64 a 512 unidades**, mejor múltiplo de 64. Dos conectores se unen por el ancho del menor, centrado; el ensamblador acepta uniones desde 32 unidades (el ancho del jugador).
- Altura libre donde se pisa delante del conector: **72 unidades o más** sin aviso; entre la altura de paso y 72, aviso `LowConnector` (por debajo de 56 el jugador se agacha); por debajo de la altura de paso, error. La altura de paso es 28 si el jugador puede agacharse (lo normal en el motor) y 56 con `crouch = 0` en `PROCINFO`. Desde la receta 12 del ensamblador (2026-12-07), un conector con aviso `LowConnector` se une igual que los demás: hasta la receta 11 el ensamblador exigía 72 en las juntas, los pasillos y los cuartos de salida, y no lo usaba nunca. Un pasillo que sale de un conector de menos de 72 tiene 128 de alto. Los portales entre grupos siguen necesitando 72. Si un 3D floor sólido (también uno de tipo Vavoom) cubre el suelo de ese sector, cuenta su cara superior: el ensamblador une los conectores a esa altura.
- Si el sector de delante es mortal (`Damage_InstantDeath`, especial de sector 115) y tiene un 3D floor sólido encima, el conector se apoya en esa pasarela; sin pasarela es un aviso `DeadlyConnector` (la junta quedaría en el fondo) y decide el autor.
- Camino dentro de la pieza: escalones de hasta 24 unidades, y desde 2026-12-02 también escalones que se suben saltando, hasta la altura `jump` de `PROCINFO` (32 por defecto; BlooM, 48), si encima quedan 56 unidades libres. Prefab Forge tiene el selector «Salto» con ese mismo valor.
- Recomendado: alineados con los ejes y con los extremos en una rejilla de 16. Un conector diagonal solo se une con otro de la dirección opuesta exacta.
- **Grupos de conectores y portales** (desde 2026-12-04, receta 7 del ensamblador): los conectores que se alcanzan entre sí en los dos sentidos forman un **grupo**. Una pieza puede tener varios grupos (por ejemplo, un conector abajo y tres en lo alto de una cornisa a la que no se sube): ya no es un error sino el aviso `ConnectorGroups`. El jugador entra en la sala por un grupo (el del conector por el que se une; en la sala inicial, el del inicio). Cada otro grupo queda cerrado hasta que el ensamblador lo une con un **portal de línea de ida y vuelta** (`Line_SetPortal`, 156): uno de sus conectores y un conector libre que el jugador ya alcanza. Los dos conectores deben ser `open` (no `door`), de una sola línea, con 72 unidades de altura libre y sitio detrás de cada uno para un sector de 48 de fondo, que el motor necesita para que el portal se pueda cruzar y que el jugador nunca pisa. Desde la receta 10 (2026-12-05), la pareja es siempre un conector libre de **la misma pieza**, que puede tener otro ancho (el portal toma el menor, 48 como mínimo) y otro suelo. Con el mismo suelo, el portal es interactivo (tipo 2); con suelos distintos, los dos extremos son portales de teletransporte alineados a los suelos (tipo 1, ancla 1), que dejan al jugador en el suelo del otro lado. Una pieza solo se coloca donde todos sus grupos quedan unidos; si no, se prueba otra posición o pieza. Por eso cada grupo necesita un conector `open` de una línea, y el grupo por el que se entra necesita uno libre además del de la junta. Como red de seguridad, el mapa se rechaza (y se genera otro intento) si el jugador puede llegar a un grupo cerrado, por ejemplo saltando a un foso, y desde allí no alcanza la salida. La receta 9 buscaba pareja también en otras salas, y hasta ella un grupo sin pareja quedaba cerrado (sus conectores, pared). Una vez unido un grupo, sus demás conectores quedan libres para unir más salas. El informe del ensamblador cuenta «N portals (X in the same piece, Y between heights)» y, si alguna vez quedara uno, «N connector groups closed». Prefab Forge dibuja junto a cada conector el número de su grupo cuando hay dos o más.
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

Los inicios de jugador (tipos 1–4 y 11) y las llaves colocadas a mano se eliminan; para indicar sitios se usan estos puntos. Desde el 2026-12-05 (receta 8), si la pieza no tiene ningún punto `start`, el primer inicio del jugador 1 (o, si no hay, el primer inicio de jugador) sirve como punto `start`, con su sitio y su ángulo, antes de quitarlo. Prefab Forge pone además `user_role = "start"` a la sala (§10, nota de Prefab Forge). Los monstruos y objetos colocados a mano se eliminan salvo que la ficha diga `user_keepthings = true`. La decoración (lámparas, árboles, cadáveres, luces, sonidos ambientales…) siempre se conserva.

El ángulo de la cosa se respeta. Las cosas 32740–32742 nunca llegan al mapa final.

## 6. Contenido admitido

- **Geometría:** cualquier campo UDMF de vértices, líneas, caras y sectores se copia tal cual (escalas, offsets, luz, color, brillo, alturas de vértice `zfloor`/`zceiling`, planos `floorplane_*`/`ceilingplane_*`, flags…). Los campos desconocidos también se copian.
- **3D floors, `Transfer_Heights`, `Plane_Copy` y similares:** admitidos. Sus sectores de control van **dentro del mismo prefab**, en cualquier posición. Si no comparten vértices con la sala y el jugador no puede pisarlos, el ensamblador los traslada a una fila por debajo del mapa, donde no estorban. Una herramienta que recorta salas debe llevarse los sectores de control cuyo especial apunta a la etiqueta de un sector recortado; por ejemplo, la hiedra o la hierba sobre un suelo Doom hecha con un 3D floor fino. Prefab Forge lo hace y los aparta 256 unidades por debajo de la pieza.
- **Líneas de una cara:** `sideback = -1` equivale a no tener cara trasera (corregido el 2026-12-02; antes el validador lo tomaba como línea de dos caras).
- **Pendientes:** `Plane_Align` (181) es válido si la línea y sus dos sectores están en el prefab. Prefab Forge debería convertir las pendientes cuyo sector vecino quede fuera en planos explícitos.
- **Tags, IDs de línea y TID:** coherentes dentro del prefab. El ensamblador los renumera al unir piezas. Toda referencia debe apuntar a algo del mismo prefab.
- **Especiales:** solo los de la tabla de referencias del motor (`src/procedural/prefab/prefab_specials.cpp`): puertas, suelos, techos, ascensores, escaleras, luces, scroll, 3D floors, transferencias, teletransportes, cosas, salidas, etc. Un especial desconocido con argumentos no nulos es un error.
- **Polyobjects** (desde la FASE 1.6, parte 2): especiales 1–8, 59, 86–93 y 283, y cosas 9300 (ancla) y 9301–9303 (punto de inicio). El número del polyobject es el ángulo de esas cosas y el primer argumento de sus especiales; el ensamblador lo renumera en cada copia desde 1000 y no gira esas cosas. El punto de `Polyobj_MoveTo` (88 y 89) se mueve con la pieza. Cada número necesita un ancla, un punto de inicio y sus líneas (`Polyobj_StartLine` o `Polyobj_ExplicitLine`); una pieza usa números del 1 al 999.
- **`SkyPicker`** (9081): su `arg0` es el TID de un `SkyViewpoint` de la pieza y se renumera con ella.
- **Scripts ACS de la pieza** (especiales 80, 83, 84, 85 y 226; también 81 y 82): véase §6b.
- **No admitidos en la versión 1:**
  - `FS_Execute` (158, FraggleScript) y `arg0str` en un especial que no arranca scripts. Las bibliotecas ACS globales del mod (`LOADACS`) sí siguen activas en el mapa final;
  - portales de sector y de línea estáticos (51, 57 y 301). `Line_SetPortal` (156) dentro de la pieza se admite, y desde 2026-12-04 el validador lo sigue al calcular el alcance (tipos 1–3, con sector detrás de la línea, solo desde su cara frontal; el de tipo 1 alineado al suelo deja al jugador en el suelo del otro lado y los demás conservan la altura);
  - especiales con cerradura (`locknumber`, o el argumento de cerradura de 13 y 202): las cerraduras y las llaves las pone el ensamblador en las juntas;
  - interpolación de cámara (9070–9075).
- **Alturas:** libres. El ensamblador sube o baja la pieza entera para igualar los suelos de los conectores que une.
- **Decoración con geometría** (`decor` con sectores): el suelo de alrededor se toma como altura 0 y el techo es el del sector anfitrión. Su contorno exterior son líneas de una cara que el ensamblador convierte en dos caras sobre el sector anfitrión. Se coloca entera dentro de un solo sector, a 16 unidades o más de cualquier línea.
- **Sectores peligrosos:** el modelo de progresión nunca pasa por el suelo de un sector mortal (`Damage_InstantDeath` o `damageamount` de 1000 o más). Como en el motor (`P_ActorInSpecialSector` solo daña sobre `LowestFloorAt`), un 3D floor sólido sobre ese sector es camino seguro: las pasarelas de BlooM sobre sus abismos. Un conector delante de un sector así se apoya en la pasarela. Los sectores dañinos (nukage, lava…) sí son camino, pero en ellos no se colocan el inicio, las llaves, los objetos, los monstruos ni la decoración.

## 6b. Scripts ACS de cada pieza (FASE 1.6, parte 2)

Estado: **existente/verificado** (2026-12-07). Una pieza puede llevar sus propios scripts: su `BEHAVIOR` compilado (ACC 1.60 u otro compilador de ZDoom) entre `TEXTMAP` y `ENDMAP`, y su `SCRIPTS` como código fuente.

- **Una copia, un módulo.** Cada copia de la pieza en el mapa se carga como un módulo ACS propio, con sus propias variables de mapa, después del `BEHAVIOR` del mapa y antes de las bibliotecas (`LOADACS`).
- **Números de la copia.** Los scripts con número de la copia pasan a 20000 en adelante, uno por cada script numerado de la pieza en el orden de su directorio (también los `OPEN` y demás); los de nombre pasan a `NOMBRE@n` (n es el número de la copia). Las líneas de la pieza que arrancan scripts se renumeran igual.
- **Traducción.** Mientras corre código de la copia, el motor traduce los números de la pieza que use el script: etiquetas de sector, ID de línea, TID, polyobjects y números y nombres de script, en las búsquedas del nivel (iteradores de etiqueta, ID de línea y TID, `SingleActorFromTID`, `IsTIDUsed`, el TID que se asigna a una cosa, `GetPolyobj`) y al arrancar, suspender, terminar o esperar scripts. Solo se traducen los números de la pieza; los demás quedan igual.
- **Números del mapa montado.** Por eso el ensamblador da a todo el mapa etiquetas, ID de línea y TID desde 10000, y polyobjects desde 1000. Un número que el script obtiene del mapa (`ActivatorTID`, una etiqueta de otra sala) nunca se confunde con uno de la pieza. Una pieza con scripts usa etiquetas, ID de línea y TID del 1 al 9999, polyobjects del 1 al 999 y scripts con número por debajo de 20000.
- **Arranque.** Solo arrancan los scripts que llaman las líneas, las cosas u otros scripts. Los `OPEN`, `ENTER`, `RETURN` y demás tipos se cargan como cerrados: no arrancan solos.
- **Progresión.** Al activarse una línea que arranca un script de la pieza (80, 83, 84, 85 y 226), el modelo de progresión da por movidos todos los sectores con etiqueta de esa copia: supone que el script abre o sube lo que la pieza etiqueta. La copia de una línea o un sector va en el campo `user_uzbacs` (0: sin scripts).
- **Partidas guardadas.** La misma semilla construye las mismas copias, así que la partida encuentra los mismos módulos con las mismas variables.
- **Límites:** no se traducen las coordenadas ni los ángulos que escribe el script (la pieza puede estar girada), los valores que devuelven las funciones, los números que el script pase a funciones de otra biblioteca ni un TID que el script se invente y que no esté en la pieza (sería el mismo en todas las copias).

## 7. Transformaciones

- **Traslación:** cualquiera. Los flats se mantienen alineados ajustando `xpanning*`/`ypanning*`.
- **Giro:** 0°, 90°, 180° o 270°, salvo `user_norotate`. Se ajustan `rotationfloor`/`rotationceiling`, los ángulos de las cosas y los planos de las pendientes.
- **Espejo:** no en la versión 1, porque cambiaría el sentido de las texturas de pared.
- **Desplazamiento vertical:** se suma a las alturas de los sectores, a las alturas de vértice y a los planos.

## 8. Lo que hace el ensamblador (resumen)

1. Elige la sala inicial (una con sitio para el jugador junto a sus conectores y, si las hay, con dos o más conectores alineados con los ejes) y va añadiendo salas, pasillos y cruces por sus conectores, sin solapes, hasta el tamaño del nivel. Mientras quedan pocos conectores libres solo elige piezas que abren camino. Donde no cabe ninguna pieza del catálogo puede construir un pasillo recto a medida (opción `corridors`).
2. Cada unión es una **junta** de 16 unidades: paso abierto o puerta, que puede llevar llave. Una sala con varios grupos de conectores se une por uno; los demás grupos se unen al mapa con un portal de ida y vuelta o se cierran (§3).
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
- `UnsupportedSpecial`, `UnsupportedThing`: FraggleScript (158), `arg0str` en un especial que no arranca scripts, portales, especiales desconocidos, especiales con cerradura y cámaras (9070–9075);
- `DanglingReference`: tag, ID, TID o polyobject sin destino en el prefab (también el `arg0` de un `SkyPicker`);
- `ScriptMissing` (desde 2026-12-07): una línea o una cosa arranca un script que la pieza no tiene: no tiene `BEHAVIOR`, o el script (por número o por nombre) no está en él;
- `ScriptOtherMap`: una línea arranca un script de otro mapa; una pieza solo arranca los suyos (mapa 0);
- `ScriptNumber`: un script con número de 20000 o más (los de las copias);
- `IdTooHigh`: en una pieza con scripts, una etiqueta, un ID de línea o un TID de 10000 o más, o un polyobject de 1000 o más; en cualquier pieza, un polyobject de 1000 o más;
- `BadPolyobject`: un número de polyobject sin un ancla, un punto de inicio y sus líneas, todos con ese número;
- `BadBehavior`: el `BEHAVIOR` no es un objeto ACS compilado que el motor pueda leer;
- `Unreachable`: un conector sin sector delante, o un punto o la salida que no se alcanzan desde ningún conector, con las reglas de movimiento de Doom (escalones de 24, 56 de altura libre, caídas, puertas, ascensores, teletransportes, pendientes, alturas de vértice, 3D floors sólidos y agua nadable);
- `BadGeometry`: líneas que se cruzan;
- `BlockedExit` (desde 2026-12-05): una salida que solo se activa al cruzarla (`playercross` sin `playeruse`, `playerpush` ni `impact`) en la que el jugador no puede ponerse: en todos los puntos de la línea, un cuadrado de 32 × 32 centrado en ella toca una línea que bloquea (de una cara, o con `blocking`, `blockplayers` o `blockeverything`). Se arregla haciendo que se active también al usarla o moviéndola;
- `NoConnector`: sala sin conectores, o pasillo o cruce con menos de dos.

Avisos (no excluyen el prefab):
- `LowConnector`: conector con techo bajo (menos de 72; menos de 56, agachado);
- `DeadlyConnector`: conector ante un sector mortal sin pasarela;
- `OpenSector`: sector sin contorno cerrado;
- `ConnectorGroups` (desde 2026-12-04; antes era el error `Unreachable`): hay conectores que no se alcanzan entre sí; el mensaje lista los grupos («líneas 30, 31 | 52»). El jugador entra por un grupo y el ensamblador une los demás a la pieza con portales (§3; hasta la receta 9 podía cerrarlos). El inicio de la sala se busca en un sector desde el que se alcanzan todos los conectores de un grupo y que se alcanza desde ellos; si hay un punto `start`, manda el grupo de ese punto;
- `UnjoinableGroups` (desde 2026-12-05): los grupos de conectores no se pueden unir entre sí con portales, entre el jugador por donde entre, así que el ensamblador no coloca nunca la pieza. El validador prueba cada conector de 32 o más como entrada (en una sala de salida, solo los que llegan a la salida) y, si la pieza puede ser la inicial, su grupo de inicio sin conector gastado y dejando uno libre para que el mapa crezca. Los grupos se unen uno a uno con las reglas del ensamblador (conectores abiertos de una línea y 32 de ancho, 72 de altura libre, 48 de ancho si difieren). Desde 2026-12-06 también el sitio de detrás: el pequeño sector de 48 de fondo que va detrás de cada conector del portal no puede tocar las líneas de la propia pieza ni los sectores de los portales anteriores, y los dos de un portal no pueden tocarse; si solo falla eso, el mensaje lo dice. Lo que dejan libre las demás piezas depende de dónde se coloque y lo mide la prueba masiva, pieza a pieza. Ejemplos: un conector en cada grupo, o un grupo con solo puertas. Es un aviso: la pieza sigue siendo válida;
- `UnreachableArea`: menos de la mitad del suelo es alcanzable desde los conectores (sala pobre);
- `ScriptNotStarted` (desde 2026-12-07): un script `OPEN`, `ENTER` u otro tipo que no arranca en el mapa procedural (§6b);
- `RemovedThing`: inicios de jugador o llaves que el ensamblador quitará; el mensaje dice si el inicio marca dónde empieza el jugador o si se usa el punto `start`;
- `LaterKind`: categoría que la versión 1 aún no usa.

Papel automático en Prefab Forge (desde 2026-12-05, solo en la herramienta): una sala o sección con una línea de salida (74, 75, 243 o 244) pasa a `user_role = "exit"`; si no tiene salida y tiene un inicio de jugador (1–4), pasa a `start`. Se comprueba al abrir la pieza, tras cada cambio y al cargar una colección, y nunca se quita sola. El motor no cambia el papel: una pieza hecha a mano sigue necesitando `user_role = "exit"` para ser sala de salida.

`uzb_prefab json <wad>` da el veredicto de cada prefab en JSON. Es la misma respuesta que la de `uzb_prefab serve` y la del validador WebAssembly integrado en Prefab Forge (`CheckJson`, en `src/procedural/prefab/prefab_check.cpp`).

Un prefab con errores no entra en el catálogo. El motor informa del motivo en la consola. Otras órdenes de la herramienta: `uzb_prefab explain <wad> <mapa>` muestra por qué un prefab no es válido (alcance de cada conector y líneas que bloquean) y `uzb_prefab fix <entrada.wad> <salida.wad>` quita las marcas de conector que el validador rechaza (pensado para material de prueba).
