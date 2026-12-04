# Configuración procedural: PROCINFO y responsabilidades

## Estado

**Existente y verificado (FASE 1.3):** el lump `PROCINFO` configura la partida procedural de UZBloom. Su parser, la integración en el menú *New Game*, la generación mapa a mapa, el hub con `UZBloomProc`, el jefe por episodio y el guardado están implementados y probados con Doom II; las comprobaciones están en [TESTING.md](TESTING.md).

**Propuesto:** `PROCCAMP`, `PROCTHEME`, `PROCPREF`, `PROCACTOR`, `PROCBOSS`, `PROCRULE` y `PROCSKILL` siguen siendo nombres iniciales, sin parser ni sintaxis. Parte de lo que se les atribuía (episodios, hub, jefe, parámetros de generación) lo cubre ya `PROCINFO` en su forma mínima.

Las definiciones acompañan a los mods WAD/PK3 o al motor. BlooM original y BlooM Eternal siguen siendo mods PK3 que requieren un IWAD compatible. `PROCINFO` no convierte un mod en IWAD ni elude la selección y validación originales. El motor trae su propio `PROCINFO` para Doom II, de modo que la partida procedural funciona con solo el IWAD y los recursos del motor.

## PROCINFO

### Ubicación y prioridad

- El motor lleva un `PROCINFO` por IWAD compatible en `uzbloom.pk3`, en carpetas `filter/`: `filter/doom.id.doom2/procinfo.txt` sirve para Doom II y, mientras no tengan uno propio, para TNT y Plutonia (sus nombres `doom.id.doom2.tnt` y `doom.id.doom2.plutonia` empiezan por `doom.id.doom2`).
- Un mod incluye `procinfo.txt` en la raíz de su PK3 (o un lump `PROCINFO` en su WAD). Se usa el último `PROCINFO` cargado y **sustituye entero** al anterior; no se mezclan claves (decisión del responsable, 2026-12-01).
- Un `PROCINFO` con errores de sintaxis se rechaza con un mensaje en consola que indica archivo y línea; la partida procedural queda desactivada y el juego clásico sigue disponible.

### Sintaxis

Texto con comentarios `//` y `/* */`. Valores entre comillas o palabras sueltas. Los `;` al final de una propiedad son opcionales.

```
procedural
{
	enabled = true                 // muestra la elección Procedural / Clásico en New Game
	generator = "obsidian-v20"     // o "prefabs" (FASE 1.5)
	seed = random                  // random (también 0 o -1) o un número
	menu = "Procedural"            // texto de la opción procedural ($ para LANGUAGE)
	normalmenu = "Classic Doom II" // texto de la opción clásica
	hub = "BLMHUB"                 // opcional: mapa manual que inicia la partida procedural
	profile = "classic"            // classic (Obsidian v20 tal cual, por defecto) o advanced (FASE 1.4)
}

defaults                           // opciones de Obsidian comunes a todos los episodios
{
	config "bosses" = "medium"     // OB_CONFIG: theme, bosses, traps, secrets, health, ammo...
	param "float_size" = "Progressive" // PARAM (opciones de módulo): float_size, límites...
	director "circularity" = 0.6   // solo con profile = "advanced": intensidades de 0 a 1 y patrón
}

episode
{
	name = "Procedural Hell"       // texto del menú de episodios
	key = "h"                      // atajo del menú
	maps = 7                       // 1 a 30
	prefix = "PE3M"                // nombres de mapa: prefijo + número (máximo 8 caracteres)
	levelnum = 9301                // levelnum del primer mapa (Teleport_NewMap)
	next = "endcast"               // tras el último mapa: hub, end o un valor next de MAPINFO
	boss = "Cyberdemon"            // clase del jefe del último mapa
	intermission = true            // pantalla de estadísticas entre mapas (false: nointermission)
	music = "D_RUNNIN", "D_STALKS" // música por mapa, en ciclo; si falta, la de MAP01–MAP32 del IWAD
	config "theme" = "hell"        // opciones propias del episodio (sustituyen a defaults)
	profile = "advanced"           // opcional: perfil de este episodio
	director "pattern" = "hub"     // opcional: opciones del director de este episodio
}
```

Valores por defecto de un episodio: nombre «Episode N», 7 mapas, prefijo `PEnM` (por ejemplo `PE1M1`), `levelnum` 9000 + 100·N + 1, y `next` al hub si existe o fin del juego (`EndTitle`) si no. Máximo 9 episodios. El parser rechaza nombres de mapa o `levelnum` repetidos y un hub que coincida con un mapa procedural.

`config` y `param` pasan tal cual a `OB_CONFIG` y `PARAM` del port de Obsidian v20; el texto numérico de `param` se guarda como número, igual que los deslizadores de los módulos. Cualquier opción de v20 del perfil Doom II/Boom es válida. Una opción que el port no tenga portada produce un error de generación con su nombre.

### Perfiles de generación (FASE 1.4)

- `profile = "classic"` (por defecto): el port de Obsidian v20 sin cambios. Un `PROCINFO` sin `profile` sigue generando los mismos mapas y conserva el digest de sus partidas guardadas.
- `profile = "advanced"`: UZBloom Advanced Level Design Director sobre el mismo port (véase [PROCEDURAL_SPEC.md](PROCEDURAL_SPEC.md)). Se puede fijar en `procedural` o por episodio.
- `director "nombre" = valor` en `defaults` o en un episodio. Intensidades de 0 a 1 (valores fuera del rango se recortan):

  | Opción | Por defecto | Controla |
  |---|---|---|
  | `circularity` | 0,6 | número de cierres planificados por mapa |
  | `reuse` | 0,5 | preferencia por volver a habitaciones tempranas, al hub y a los landmarks |
  | `shortcuts` | 0,5 | atajos desbloqueables y retornos desde zonas tardías |
  | `vertical` | 0,5 | retornos desde otra altura (caídas, escalones) |
  | `anticipation` | 0,5 | vistas: ventanas en lugar de cierres no realizables, hacia exteriores y metas |
  | `landmarks` | 0,5 | landmarks (1, o 2 desde 0,7) con monumento, techo alto y luz |
  | `spatial_contrast` | 0,5 | compresión y expansión de techos |
  | `light_contrast` | 0,5 | alternancia de luz entre habitaciones |
  | `secrets` | 0,5 | número de secretos (estilo de v20) y pistas en sus puertas |
  | `transformations` | 0,5 | encuentros al regresar y en la arena |
  | `pacing` | 0,5 | roles de ritmo de las habitaciones (presión de monstruos, recompensas) |
  | `romero` | 1 | escala común de las reglas de Romero (contraste espacial y lumínico, secretos) |

  Además, `pattern` y `pattern2` fijan el patrón principal y el secundario (`main_loop`, `hub`, `hub_web`, `figure_eight`, `nested`, `spiral`, `parallel`, `vertical_return`, `visible_goal`, `shortcut_route`, `perspectives` o `arena`); sin ellos se eligen por mapa a partir de la semilla. Un nombre desconocido o un valor no numérico produce un error de generación. Un mod existente no necesita ninguna de estas opciones.
- `-procprofile classic|advanced` sustituye el perfil de todos los episodios del `PROCINFO` cargado, para pruebas.

### Generador `prefabs` (FASE 1.5)

**Existente y verificado (2026-12-02).** `generator = "prefabs"` usa el ensamblador de prefabs con los WAD de `prefabs/` de los PK3 cargados (contrato en [PREFAB_SPEC.md](PREFAB_SPEC.md)). Funciona con cualquier IWAD; si no hay ningún WAD de prefabs, la partida procedural se desactiva con un mensaje. El catálogo se lee una vez, al empezar la partida, y sus errores van a la consola.

Las opciones del ensamblador son las `config` de `defaults` o del episodio. Ninguna trae contenido por defecto: el mod declara materiales, llaves y poblaciones.

| Opción | Valor | Por defecto |
|---|---|---|
| `rooms` | `"min-max"` o un número de salas | 4 + mapa + 0–3 |
| `zones` | `"zona:peso,..."`, grupos de material que se reparten | los de los prefabs |
| `zonecluster` | 0–1, probabilidad de que una sala conserve la zona de la anterior | 0,75 |
| `hallways` | 0–1, probabilidad de pasillo tras una sala | 0,3 |
| `events` | eventos aleatorios (FASE 1.6): `guion:peso[:mapa mínimo],…`, scripts ACS con nombre de una biblioteca cargada con `LOADACS`. El motor trae `uzbevents` (`UZB_Ambush`, `UZB_Quake`, `UZB_QuakeAmbush`, `UZB_Swarm`); un mod puede añadir los suyos con la misma firma `(int spots, int tag, int level)` | ninguno |
| `eventchance` | 0–1, probabilidad de evento en cada sala (no en la de inicio ni en las piezas que genera el ensamblador) | 0,3 |
| `eventspots` | 1–16, puntos de mapa (9001) que se reparten por la sala del evento | 4 |
| `exactwidths` | anchos de conector que solo se unen con otro igual (±2 unidades), por ejemplo `"64,128"`: uno de 64 solo con otro de 64 y uno de 128 solo con otro de 128; los demás anchos se unen con cualquiera | ninguno |
| `repeat` | veces que puede salir la misma pieza en un mapa (salas, pasillos y cruces; no cuentan los pasillos y cuartos de salida que genera el ensamblador). 0 = sin límite. Con pocas piezas el mapa sale más pequeño en lugar de repetir: el número de salas se limita a las piezas distintas disponibles | 0 |
| `doors` | sin uso desde 2026-12-03: hay puerta donde el autor marca `user_conn = "door"` y en ningún otro sitio (se acepta para no romper PROCINFO antiguos) | — |
| `corridors` | 0/1, pasillos generados donde no cabe ninguna pieza | 1 |
| `crouch` | 0/1, el jugador puede agacharse: los pasos de 28 unidades cuentan como camino (con 0, solo los de 56) | 1 |
| `keys` | `"tipo:cerradura[:textura],..."`, llaves y su número de cerradura (`LOCKDEFS`) | ninguna |
| `maxkeys` | máximo de llaves por mapa (además, 1 + (mapa − 1) / 2) | 3 |
| `door`, `doortrack` | texturas de las puertas y de sus guías | sin puertas |
| `monsters`, `items` | `"tipo:peso[:mapa mínimo],..."` | ninguno |
| `monsterdensity`, `itemdensity` | multiplicadores | 1 |
| `overlay.<zona>` | texturas transparentes que invaden las paredes de esa zona | ninguna |
| `overlaydensity`, `overlaymax` | 0–1 y máximo por mapa | 0,35 y 600 |
| `decordensity`, `autoslots` | 0–1; 0/1 crea huecos en zonas amplias si la sala no tiene | 0,6 y 1 |
| `invasion`, `invasioncell` | intensidad base 0–1 y tamaño de celda del campo de invasión | 0,5 y 768 |
| `exitwall`, `exitswitch`, `exitfloor`, `exitceiling` | materiales del cuarto de salida cuando no cabe ninguna sala de salida | sin cuarto |
| `sky`, `title` | cielo del mapa y prefijo del título | los de MAPINFO |
| `skyspeed` | velocidad de desplazamiento del cielo, en las unidades de `sky1` de MAPINFO (BlooM usa `0.05`); `0` = quieto | 0 |
| `lightning` | `1` = relámpagos en el mapa, como `lightning` de MAPINFO | 0 |
| `skybox` | probabilidad (0–1) de que un mapa lleve una de las piezas de cielo (`user_kind = "skybox"`) | 1 |
| `jump` | altura máxima (0–128) de un escalón que el jugador sube saltando; el validador y el ensamblador lo cuentan como camino si encima hay 56 unidades libres. 32 corresponde al salto de Doom (`JumpZ` 8, unas 36 unidades); BlooM usa 48 (`JumpZ` 10, unas 55); 0 = sin saltos, solo escalones de 24. Como `crouch`, el catálogo usa el valor menor de los episodios | 32 |

Ejemplo con Doom II: `src/procedural/tests/make_prefab_sample.py`. En BlooM las llaves sustituyen a las tarjetas con otras cerraduras (`LOCKDEFS` de BlooM: azul 1, amarilla 2, roja 3), así que su `PROCINFO` declararía `config "keys" = "5:1,6:2,13:3"`. Un mapa queda determinado por la semilla, el `PROCINFO`, la receta del ensamblador (`AssemblerRecipe`, hoy 1) y el catálogo de prefabs cargado; los tres últimos entran en el digest de las partidas guardadas.

### Mapas y MAPINFO

Al cargar los recursos, el motor convierte `PROCINFO` en entradas ZMAPINFO (`levelnum`, `next`, `music`) y las procesa con el parser de MAPINFO del motor después de todos los MAPINFO cargados, de modo que heredan los valores por defecto del juego (intermisión, cielo y demás). Si un mapa de `PROCINFO` ya está definido en el contenido cargado, la partida procedural se desactiva con un mensaje.

Cada mapa se genera en memoria la primera vez que la partida lo necesita: al empezar la partida (primer mapa) o al cruzar la salida del anterior. El título generado por Obsidian sustituye al provisional de MAPINFO. El cielo generado se registra como textura propia (`UZBSemmm`).

### Semilla y determinismo

- `seed = random` genera la semilla en C++ al empezar cada partida (entre 1 y 4.294.967.295) y la escribe en consola. `-procgame -seed N` la fija desde la línea de comandos.
- La semilla de un episodio se deriva de la semilla de la partida y del número de episodio. Dentro del episodio, v20 planifica los N mapas (temas, nombres, progresión de tamaño y monstruos, como con `length = few`) y construye solo el mapa pedido, con un flujo aleatorio propio derivado de la semilla del episodio y del número de mapa. Así cada mapa se genera bajo demanda y siempre igual.
- Un mapa queda determinado por la semilla, la configuración (`PROCINFO`), la versión del generador y los recursos del motor.

### Hub y ZScript

Con `hub`, la partida procedural empieza en ese mapa manual del mod. Sus portales llevan a los episodios por `levelnum` (`Teleport_NewMap`) o por nombre (`ChangeLevel`). El último mapa de un episodio vuelve al hub (`next = hub`) y el episodio queda completado. La estructura `UZBloomProc` de ZScript permite al hub consultar el estado:

| Función | Resultado |
|---|---|
| `UZBloomProc.Active()` | Hay una partida procedural en curso |
| `UZBloomProc.EpisodeCount()` | Episodios de `PROCINFO` |
| `UZBloomProc.EpisodeDone(e)` | El episodio `e` (desde 1) se completó en esta partida |
| `UZBloomProc.EpisodesDone()` | Número de episodios completados |
| `UZBloomProc.EpisodeMap(e, m)` | Nombre del mapa `m` del episodio `e` |
| `UZBloomProc.Seed()` | Semilla de la partida en curso |

Desde ACS: `ScriptCall("UZBloomProc", "EpisodeDone", 1)`. El cierre de portales y el desbloqueo del portal final son lógica del mod; el motor solo informa del estado. El mod de muestra `src/procedural/tests/make_uzbloom_hub_sample.py` cierra el portal de cada episodio completado.

### Jefe

`boss` sustituye, en el último mapa del episodio, al monstruo con más salud inicial (a igual salud, el más alejado del inicio del jugador). El jefe aparece en todas las dificultades. La clase necesita un número de editor (DoomEdNum), por ejemplo declarado en el MAPINFO del mod; si no lo tiene o no existe, se avisa en consola y el mapa se genera sin jefe. Los reemplazos de clase del mod se aplican al aparecer, como en cualquier mapa.

### Guardado

Las partidas procedurales se pueden guardar. La partida guardada incluye la semilla, un resumen (digest) de `PROCINFO`, la versión de la campaña y los episodios completados. Al cargar, el motor regenera el mapa de la partida guardada antes de aplicar su estado. Se rechaza la carga si `PROCINFO` o la versión de la campaña han cambiado. El digest incluye el perfil y las opciones del director cuando existen y, si algún episodio usa el perfil avanzado, la versión de la receta del director (`DirectorRecipe`, hoy 2: la 1 era la primera entrega de 1.4.1): otra receta generaría otros mapas con la misma semilla, así que la partida se rechaza en lugar de cargarse en un mapa distinto.

## Separación de responsabilidades

| Nombre | Estado | Responsabilidad | Reutilizar en UZDoom; no duplicar |
|---|---|---|---|
| `PROCINFO` | Existente | Activación, generador, semilla, textos del menú, hub, episodios, opciones del generador, jefe por episodio | Identificación/carga de IWAD, GAMEINFO, MAPINFO (los mapas procedurales son entradas MAPINFO normales) |
| `PROCCAMP` | Propuesto | Grafos de campaña más ricos que episodios lineales con hub: ramas, condiciones y campañas infinitas | MAPINFO para mapas, episodios, clusters, intermisiones y destinos concretos |
| `PROCTHEME` | Propuesto | Paletas de materiales, estilo, pesos y restricciones arquitectónicas | TEXTURES y resolución de `TexMan` |
| `PROCPREF` | Sustituido por la carpeta `prefabs/` (FASE 1.5) | Mapas UDMF de prefab con sus marcas `user_*` ([PREFAB_SPEC.md](PREFAB_SPEC.md)); las opciones van en `PROCINFO` | Parser UDMF y especiales existentes |
| `PROCACTOR` | Propuesto | Roles, grupos, disponibilidad, costes y pesos de población | ZScript/DECORATE para clases; DoomEdNums/SpawnNums y reemplazos |
| `PROCBOSS` | Propuesto | Selección ponderada de jefes y arenas; `PROCINFO` ya fija un jefe por episodio | Estados y comportamiento de actores existentes |
| `PROCRULE` | Propuesto | Restricciones de topología, distribución, conectividad y presupuestos | Especiales, ACS y eventos |
| `PROCSKILL` | Propuesto | Curvas de presupuesto por dificultad | Skills de MAPINFO, CVars y filtros de aparición originales |

## Resolución

1. Se mantiene el orden de carga de UZDoom para IWAD y mods.
2. `PROCINFO`: el último cargado sustituye entero a los anteriores (existente).
3. Propuesto para los demás nombres: procesar en orden de carga, diagnosticar duplicados en el mismo paquete y permitir reemplazo explícito de definiciones completas.
4. Evitar mezcla implícita de listas y pesos; cualquier extensión será explícita y determinista.
5. Errores de sintaxis, generadores desconocidos, IWAD no compatible, recursos ausentes o mapas ya definidos producen diagnósticos y desactivan la partida procedural sin afectar al juego clásico (existente).

La configuración no cambia las prioridades de texturas, clases y reemplazos. Un jefe que nombra una clase reemplazada aparece con el reemplazo del mod.

## Campañas y caso BlooM Eternal

`PROCINFO` ya expresa el hub manual, varios episodios procedurales con su número de mapas, su progresión y su jefe, y la vuelta al hub. El cierre persistente de cada portal y el desbloqueo del cuarto se hacen en el mod con `UZBloomProc`. Los siete mapas por episodio y sus jefes son parámetros de contenido, no constantes del motor. Sigue abierta la decisión «jefe en el mapa 7 o mapa adicional»; con `PROCINFO` cualquiera de las dos se expresa (un episodio de 7 mapas con `boss`, o uno de 8).

Los personajes y recursos se definen en los PK3 de contenido. `PROCINFO` no carga `bloom.pk3` ni incorpora sus activos al motor.

## Pendiente

- Generadores y `PROCINFO` para otros IWAD (Doom, Heretic, Hexen, Strife).
- Grafos de campaña más ricos que episodios con hub, campañas infinitas y retención de mapas visitados.
- Jefes ponderados, arenas dedicadas y actores sin DoomEdNum.
- Textos del menú localizados en `LANGUAGE` del motor.
- Cooperativo: la semilla aleatoria tendrá que elegirla el anfitrión y transmitirse.

Los contratos de datos y errores del generador están en [PROCEDURAL_SPEC.md](PROCEDURAL_SPEC.md).
