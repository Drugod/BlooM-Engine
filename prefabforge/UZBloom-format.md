# Prefab Forge: formato de salida para UZBloom

**Destinatario:** quien desarrolle Prefab Forge, la herramienta que crea prefabs para el ensamblador procedural de UZBloom.
**Versión del formato:** 1 (UZBloom FASE 1.5, receta del ensamblador `AssemblerRecipe = 1`).
**Autoridad:** si este documento y `PREFAB_SPEC.md`, del repositorio de UZBloom, discrepan, manda `PREFAB_SPEC.md`. El validador `uzb_prefab` aplica exactamente las mismas reglas que el motor.

---

## 1. Qué es un prefab y cómo lo usa el motor

Un prefab es una pieza de mapa de Doom hecha a mano. Puede ser:
- una sala o varias salas unidas;
- un pasillo o un cruce;
- una decoración: un grupo de actores, o una pequeña isla de geometría como una tumba o una consola.

Al empezar una partida procedural, UZBloom lee todos los prefabs y monta cada mapa así:
1. Une salas por sus **conectores**, sin solapes. Entre cada par de salas pone una **junta** de 16 unidades: un paso abierto o una puerta, que puede llevar llave.
2. Gira las piezas en múltiplos de 90° y las sube o baja para igualar los suelos.
3. Coloca el inicio, la salida, las llaves, los monstruos y los objetos.
4. Reparte zonas de material (en BlooM, `doom` y `blood`), coloca la decoración en los huecos y pone overlays en las paredes.
5. Comprueba que el mapa se puede terminar.

**Prefab Forge solo tiene que producir las piezas con sus marcas.** El montaje es cosa del motor.

---

## 2. Archivo de salida

### 2.1 Un único WAD con un mapa por prefab

- **Formato:** un **PWAD** estándar (cabecera `PWAD`, número de lumps y offset del directorio, todo little-endian).
- **Prefabs:** cada uno es un **mapa UDMF** dentro de ese WAD. Puede haber tantos como se quiera.
- **Lumps de cada mapa**, en este orden:

  ```
  MAP01     (marcador, 0 bytes)
  TEXTMAP   (el mapa en UDMF, texto UTF-8)
  ENDMAP    (0 bytes)
  MAP02
  TEXTMAP
  ENDMAP
  ...
  ```

- **No hacen falta** `ZNODES`, `BLOCKMAP`, `REJECT` ni `BEHAVIOR`. Si están, el motor los ignora: construye los nodos del mapa final al cargarlo.
- **Nombres de mapa:**
  - de 1 a 8 caracteres en mayúsculas (`A–Z`, `0–9`, `_`), únicos dentro del WAD;
  - `MAP01`, `MAP02`… `MAP99`, `MAP100`… hasta `MAP99999` es válido;
  - el nombre no da ningún significado: el tipo de pieza va en la ficha (§4).

### 2.2 Dónde se pone el WAD

- Va dentro del PK3 del mod, en la carpeta **`prefabs/`** o en cualquier subcarpeta, por ejemplo `bloom.pk3/prefabs/bloom_prefabs.wad`.
- **Nunca en `maps/`**: el motor trataría `MAP01`… como niveles jugables y sustituirían a los del juego.
- **No cargar el WAD de prefabs suelto** con `-file`, por la misma razón.

### 2.3 Estabilidad: importante para las partidas guardadas

- **Identidad de un prefab:** la ruta de su WAD más el nombre del mapa, por ejemplo `prefabs/bloom_prefabs.wad:MAP17`.
- **Huella del catálogo:** se calcula con la identidad y el contenido de cada prefab, **en orden**. Una partida guardada solo se carga con el mismo catálogo.
- **Por tanto, la herramienta debe:**
  - **no renumerar** los prefabs existentes al añadir o borrar uno: los nuevos van al final con el siguiente número libre;
  - mantener el orden de los lumps;
  - tratar como esperado que cualquier cambio de contenido cambie los mapas generados para una misma semilla.

---

## 3. UDMF

- **Primera línea:** `namespace = "zdoom";`.
- **Campos estándar:** se usan los del namespace `zdoom` de UZDoom/GZDoom para `vertex`, `linedef`, `sidedef`, `sector` y `thing`. El ensamblador **copia tal cual** todos los campos, incluidos los que no conoce: escalas, offsets, luz, color, `zfloor`/`zceiling` de vértices, `floorplane_*`/`ceilingplane_*` y flags.
- **Campos propios del contrato:** empiezan por `user_`. Su tipo debe ser exacto, porque el validador lee cadenas entre comillas como texto y números sin comillas como números:
  - **cadena:** `user_kind = "room";`
  - **número:** `user_weight = 2.0;` o `user_size = 48;`
  - **entero:** `user_count = 2;`
  - **booleano:** `user_norotate = true;`
- **Otros requisitos:**
  - el analizador acepta comentarios `//` y `/* */`;
  - escribir los números con punto decimal (`64.0`);
  - escribir `offsetx`/`offsety` de los sidedefs y `angle` de las cosas como **enteros**.
- **Coordenadas:** las que se quiera. El motor traslada la pieza. Conviene centrarla cerca de (0,0) y alinear los vértices a la rejilla de 8 o 16.

---

## 4. Ficha del prefab: cosa `32740` (`UZBPrefabInfo`)

**Exactamente una por prefab** (si falta o hay dos, error `NoInfo`). En una sala puede ir en cualquier punto. En una decoración es el **punto de anclaje**, el que se hace coincidir con el centro del hueco.

| Campo | Tipo | Valores | Por defecto |
|---|---|---|---|
| `user_kind` | cadena | `room`, `section`, `hallway`, `junction`, `decor` | **obligatorio** |
| `user_zone` | cadena | zona de material del arte de la pieza: `doom`, `blood`, `neutral`… (los nombres los fija el `PROCINFO` del mod). Sin comas ni espacios | `neutral` |
| `user_target` | cadena | solo en `decor`: zonas donde se puede poner, separadas por comas, o `any` | `any` |
| `user_role` | cadena | `start` (sala de inicio), `exit` (sala de salida), `any` | `any` |
| `user_weight` | número > 0 | frecuencia relativa en el sorteo | 1 |
| `user_minlevel`, `user_maxlevel` | entero | rango de mapas del episodio en que puede salir (1 = primer mapa) | 1, 99 |
| `user_keepthings` | booleano | conservar monstruos y objetos colocados a mano | `false` |
| `user_norotate` | booleano | no girar la pieza | `false` |
| `user_size` | número | solo en `decor`: radio que ocupa, en unidades | calculado |

Las cosas de marca (32740, 32741 y 32742) nunca llegan al mapa final. Conviene marcarlas en todas las dificultades (`skill1`…`skill5 = true`) y con `single = true`.

### 4.1 Categorías

| `user_kind` | Qué es | Requisitos |
|---|---|---|
| `room` | una sala | al menos 1 conector; **recomendado de 2 a 4**, porque una sala con uno solo es un callejón sin salida |
| `section` | varias salas unidas | como `room` |
| `hallway` | pasillo | al menos 2 conectores, normalmente en lados opuestos |
| `junction` | cruce o bifurcación | al menos 2 conectores; lo normal son 3 o 4 |
| `decor` | decoración | sin conectores (§8) |

- **`entrance`, `wall`, `corner`, `window`, `stair`, `lift`, `courtyard`, `arena`, `landmark`, `secret`:** se aceptan y el validador da el aviso `LaterKind`, pero la versión 1 del ensamblador no las usa. Se activarán más adelante.
- **Sala de salida (`user_role = "exit"`):** debe contener una línea con especial de salida (**74** `Teleport_NewMap`, **75** `Teleport_EndGame`, **243** `Exit_Normal` o **244** `Exit_Secret`) alcanzable desde sus conectores. Si no, error `BadKind`.
- **Sala de inicio (`user_role = "start"`):** debe tener un sitio seguro y alcanzable para el jugador. Es mejor marcarlo con un punto `start` (§7). Una sala `any` también puede servir de inicio.

### 4.2 Las cuatro familias de BlooM, expresadas con la ficha

| Familia | `user_kind` | `user_zone` | `user_target` |
|---|---|---|---|
| Piezas Doom (Doom 1/2) | `room`/`hallway`/`junction` | `doom` | — |
| Piezas Blood | `room`/`hallway`/`junction` | `blood` | — |
| «Doom Decoration» (arte Blood para zonas Doom) | `decor` | `blood` | `doom` |
| «Blood Decoration» (arte Doom para zonas Blood) | `decor` | `doom` | `blood` |
| Decoración neutra | `decor` | `neutral` | `any` |

---

## 5. Conectores

Un conector es una **pared por la que el motor puede abrir paso hacia otra pieza**. Se marca en el linedef:

- `user_conn = "open"`: el motor elige entre paso abierto y puerta.
- `user_conn = "door"`: siempre una puerta.

Reglas recomendadas. Desde 2026-12-02 el validador respeta los conectores que marca el autor: solo rechaza una línea interior, una línea sin sector o un `user_conn` erróneo, y el resto de incumplimientos son avisos (`NarrowConnector`, `WideConnector`, `ConnectorSpecial`, `CrowdedConnector`, `LowConnector`, `DeadlyConnector`). Un conector de menos de 32 de ancho o por el que no cabe nadie se queda marcado, pero el motor no lo usa.

1. **Línea de una sola cara** (solo `sidefront`; si se escribe `sideback`, debe ser `-1`, aunque es mejor omitirlo), en el **borde exterior** de la pieza. La sala queda en su **lado frontal**, a la derecha de `v1 → v2`, como cualquier pared de Doom. En la práctica, al recorrer el contorno de la sala en **sentido horario**, cada pared tiene la sala a su derecha.
2. **Longitud de 64 a 512.** Recomendado: múltiplos de 64 y **el mismo ancho en todo el catálogo** (por ejemplo 128). Dos conectores de distinto ancho se unen por el ancho del menor, centrado.
3. **Recomendado: horizontales o verticales**, con los extremos en la rejilla de 16. Un conector diagonal solo se une con otro de la dirección exactamente opuesta, así que casi nunca se usará.
4. **Altura libre** donde se pisa delante del conector: 72 o más sin aviso; menos de 72, aviso (por debajo de 56 el jugador se agacha); por debajo de 28 (o de 56 si el mod no deja agacharse), error. Si un 3D floor sólido (también Vavoom) cubre ese suelo, cuenta su cara superior.
5. **Sector de delante mortal** (especial 115 `Damage_InstantDeath`, o `damageamount` ≥ 1000): con un 3D floor sólido encima (pasarela) el conector se apoya en ella; sin pasarela es un aviso y decide el autor.
6. **Franja libre de 32 unidades por fuera:** ninguna otra línea del prefab puede quedar a menos de 32 unidades **por el lado exterior** del conector, porque ahí va la junta. Tampoco conviene poner cosas ahí. En particular, las paredes que salen de los extremos del conector deben ir **hacia dentro** de la sala, nunca hacia fuera.
7. **Sin especial:** debe ser una pared normal. Si el motor no usa el conector, queda como la pared que es, así que su `texturemiddle` debe ser una pared corriente.
8. **Todos los conectores deben alcanzarse entre sí** con las reglas de movimiento (§10). Si no, error `Unreachable`.

```
            (pared normal)
   v3 ●────────────────────● v4
      │                    │
      │        sala        │ ← conector (user_conn), con la sala a su derecha
      │      (sector 0)    │   v4 → v5 recorre la pared de arriba abajo
      │                    ● v5
   v0 ●────────────────────●
            ... sentido horario ...         | franja libre de 32 hacia fuera
```

---

## 6. Huecos de decoración: cosa `32741` (`UZBPrefabSlot`)

Opcionales. Indican dónde puede ir una pieza `decor`.

| Campo | Tipo | Valores | Por defecto |
|---|---|---|---|
| `user_place` | cadena | `floor`, `wall`, `ceiling` | `floor` |
| `user_size` | número | radio libre en unidades | 32 |
| `user_zone` | cadena | fuerza la zona del hueco | la de la sala |

- En `wall`, el ángulo de la cosa apunta hacia el interior de la sala.
- Los huecos `wall` y `ceiling` solo reciben grupos de actores; las islas de geometría van en huecos de suelo.
- Si una sala no tiene huecos, el motor puede crearlos en zonas amplias (opción `autoslots`).
- Un `user_place` no válido da el error `BadSlot`.

---

## 7. Puntos de juego: cosa `32742` (`UZBPrefabSpot`)

Opcionales. Si no hay ninguno, el motor elige los sitios.

| `user_spot` | Uso | Extra |
|---|---|---|
| `start` | inicio del jugador (en salas `start` o `any`) | el ángulo de la cosa es la orientación |
| `key` | sitio posible de una llave | |
| `monster` | sitio posible de un monstruo o de un grupo | `user_count` (entero, por defecto 1) |
| `item` | sitio posible de un objeto | |

- Un valor no válido da el error `BadSpot`.
- Cada punto debe estar en suelo alcanzable, con al menos 16 unidades libres alrededor.

### 7.1 Otras cosas del prefab

| Cosa | Qué hace el motor |
|---|---|
| Inicios de jugador (1–4, 11) y llaves (5, 6, 13, 38, 39, 40) | **las quita** (aviso `RemovedThing`): para indicar sitios se usan los puntos de juego |
| Monstruos y objetos | **los quita**, salvo `user_keepthings = true` en la ficha |
| Decoración (lámparas, árboles, cadáveres, luces, sonidos ambientales…) | **la conserva siempre** |
| Polyobjects (9300–9303) y cámaras (9070–9075) | **error** `UnsupportedThing` |

Los ángulos de las cosas se respetan y se giran con la pieza.

En el motor, cada cosa se clasifica por la clase real de su actor con el mod cargado (llave, inventario, monstruo, decoración), así que los actores propios de BlooM se reconocen. `uzb_prefab`, sin el mod, solo conoce los números de Doom; un actor de BlooM que no sea de Doom figura allí como decoración.

---

## 8. Decoración (`user_kind = "decor"`)

Hay dos formas:

1. **Grupo de actores**, sin sectores: la ficha 32740 es el ancla y las cosas de decoración se colocan alrededor, con sus coordenadas relativas. Opcional: `user_size` con el radio que ocupa.
2. **Isla de geometría**, con sectores: por ejemplo una tumba, un pedestal o una consola.
   - El **contorno exterior** son líneas de una cara mirando hacia dentro de la isla. El motor las convierte en líneas de dos caras sobre el sector anfitrión.
   - El suelo alrededor se toma como **altura 0**; las alturas de la isla son relativas a ese suelo.
   - El techo es el del sector anfitrión.
   - Se coloca entera dentro de un solo sector, a 16 unidades o más de cualquier línea.

---

## 9. Contenido admitido

- **Geometría:** cualquier campo UDMF.
- **Alturas:** libres; el motor sube o baja la pieza entera.
- **Pendientes:**
  - planos explícitos (`floorplane_a/b/c/d`…), alturas de vértice y `Plane_Align` (181) **si la línea y sus dos sectores están dentro del prefab**;
  - si una pendiente dependía de un sector que queda fuera, la herramienta debe convertirla en plano explícito.
- **3D floors** (`Sector_Set3dFloor` 160), `Transfer_Heights` (209), `Plane_Copy` (118) y similares:
  - sus **sectores de control van dentro del mismo prefab**, en cualquier posición, mejor apartados y sin compartir vértices con la sala;
  - el motor los traslada a una fila bajo el mapa.
- **Tags, IDs de línea y TID:**
  - coherentes **dentro del prefab**: toda referencia debe apuntar a algo del mismo prefab; si no, error `DanglingReference`;
  - el motor los renumera al unir piezas.
- **Especiales admitidos:**
  - puertas (10–14, 105, 106, 202, 249, 274);
  - suelos, techos, ascensores, escaleras, pilares y aplastadores;
  - luces, scroll, fricción, empuje y transferencias;
  - teletransportes dentro del prefab (39, 70, 71, 154, 215);
  - acciones sobre cosas;
  - salidas (74, 75, 243, 244).

  Un especial desconocido con argumentos no nulos da el error `UnsupportedSpecial`. La lista exacta está en `src/procedural/prefab/prefab_specials.cpp`; ante la duda, el validador decide.
- **No admitidos en la versión 1** (error `UnsupportedSpecial` o `UnsupportedThing`):
  - **FraggleScript** (158) y `arg0str` en un especial que no arranca scripts. Desde la FASE 1.6, parte 2 (2026-12-07), los polyobjects y los scripts ACS de la propia pieza sí se admiten (véase `PREFAB_SPEC.md`, §6 y §6b). Las bibliotecas ACS globales del mod (`LOADACS`) también funcionan en el mapa final;
  - **portales:** especiales 51, 57 y 301;
  - **cámaras:** cosas 9070–9075;
  - **puertas o especiales con cerradura** (`Door_LockedRaise` 13 con cerradura, `Generic_Door` 202 con cerradura, o `locknumber`): las cerraduras y las llaves las pone el motor en las juntas. Dentro de un prefab, las puertas van sin llave.
- **Sectores peligrosos:**
  - **mortales** (115 o `damageamount` ≥ 1000): nunca son camino;
  - **dañinos** (nukage, lava: especiales con daño o `damageamount` > 0): son camino, pero no se ponen en ellos el inicio, las llaves, los objetos, los monstruos ni la decoración.
- **Overlays de invasión:** no los pone la herramienta; los añade el motor según la zona. La herramienta puede incluir midtextures transparentes propias como geometría normal.

---

## 10. Reglas de movimiento (para que las piezas se puedan recorrer)

El validador recorre cada pieza como un jugador de Doom:

- **Escalón máximo:** 24 unidades hacia arriba.
- **Caídas:** permitidas, pero lo que solo se alcanza bajando debe tener vuelta, porque todos los conectores tienen que alcanzarse entre sí.
- **Altura libre mínima para pasar:** 56; delante de un conector, 72.
- **Elementos que conectan alturas:** puertas, ascensores, suelos móviles, teletransportes, pendientes, alturas de vértice, 3D floors sólidos (se puede ir por encima y por debajo) y agua nadable (se sale por la superficie o por el fondo).
- **Zonas inalcanzables:** si menos de la mitad del suelo se alcanza desde los conectores, aviso `UnreachableArea`.

---

## 11. Transformaciones que aplica el motor

La herramienta **no** tiene que generar variantes giradas: el motor gira cada pieza 0°, 90°, 180° o 270°, salvo `user_norotate`, y la traslada y la sube o baja. Al hacerlo:
- mantiene alineados los flats y las pendientes;
- gira las cosas;
- **no aplica espejo** en la versión 1.

---

## 12. Validación: `uzb_prefab check`

**Herramienta:** el motor incluye la herramienta de línea de órdenes `uzb_prefab.exe`. Prefab Forge debería ejecutarla después de exportar y mostrar el resultado al usuario.

**Uso:**

```
uzb_prefab check <archivo.wad> [<otro.wad> ...]
```

**Código de salida:**
- **0:** todos los prefabs son válidos.
- **1:** alguno tiene errores.
- **2:** el WAD no se pudo leer, o los argumentos son incorrectos.

**Salida:** una línea por diagnóstico y un resumen.

```
ERROR <archivo.wad>:<MAPA> [<Código>] <mensaje>
warning <archivo.wad>:<MAPA> [<Código>] <mensaje>
3 prefabs: 3 valid, 0 with errors, 3 usable by the assembler; digest 3e793bef0f30dc7a
  decor/blood: 1
  room/doom: 2
```

Ejemplos reales:

```
ERROR blm01.wad:BLM01000 [NoConnector] a room needs at least one connector
warning blm02.wad:BLM02008 [UnreachableArea] only 6 % of the floor area is reachable from the connectors
warning blm02.wad:BLM02009 [RemovedThing] thing 11: key removed (the assembler places keys)
```

**Errores** (el prefab no entra en el catálogo):

| Código | Causa |
|---|---|
| `ParseError` | el `TEXTMAP` no es UDMF válido |
| `BadNamespace` | el namespace no es `zdoom` |
| `NoInfo` | falta la ficha 32740 o hay más de una |
| `BadKind` | `user_kind` o `user_role` no válidos, `user_weight` ≤ 0, o una sala `exit` sin especial de salida |
| `BadZone` | `user_zone` vacío o con comas o espacios |
| `BadSlot` | `user_place` no válido |
| `BadSpot` | `user_spot` no válido |
| `BadConnector` | conector de dos caras, fuera de 64–512, sin 72 de altura libre, delante de un sector mortal, con un especial, con una línea en la franja de 32, o `user_conn` distinto de `open`/`door` |
| `UnsupportedSpecial` | FraggleScript (158), `arg0str` en un especial que no arranca scripts, portal, especial desconocido, o puerta con cerradura |
| `UnsupportedThing` | cámara (9070–9075) |
| `ScriptMissing` | una línea o cosa arranca un script que la pieza no tiene en su `BEHAVIOR` |
| `ScriptOtherMap` | una línea arranca un script de otro mapa (la pieza solo arranca los suyos, mapa 0) |
| `ScriptNumber` | un script con número de 20000 o más |
| `IdTooHigh` | etiqueta, ID de línea o TID de 10000 o más en una pieza con scripts; polyobject de 1000 o más |
| `BadPolyobject` | un polyobject sin su ancla, su punto de inicio o sus líneas |
| `BadBehavior` | el `BEHAVIOR` no se puede leer |
| `ScriptNotStarted` (aviso) | un script `OPEN`, `ENTER` u otro tipo que no arranca solo en el mapa procedural |
| `DanglingReference` | tag, ID de línea o TID sin destino dentro del prefab |
| `Unreachable` | un conector no alcanza a los demás, o un punto o la salida no se alcanzan |
| `BadGeometry` | líneas que se cruzan |
| `NoConnector` | sala sin conectores, o pasillo o cruce con menos de 2 |

**Avisos** (el prefab se usa igual):

| Código | Causa |
|---|---|
| `OpenSector` | sector sin contorno cerrado |
| `UnreachableArea` | menos del 50 % del suelo alcanzable desde los conectores |
| `RemovedThing` | inicios de jugador o llaves que el motor quitará |
| `LaterKind` | categoría que la versión 1 aún no usa |

**Validador integrado (WebAssembly):** `src/procedural/tests/build_prefab_wasm.py` compila con Emscripten el mismo código del motor (`src/procedural/prefab/`, entrada `uzb_check` en `prefab_wasm.cpp`) y lo incrusta en `prefabforge/index.html`. Su respuesta JSON es la misma que la de `uzb_prefab serve` y `uzb_prefab json`: las tres usan `CheckJson` (`prefab_check.cpp`).

**Validación al momento (`uzb_prefab serve`):**
- `uzb_prefab serve [--port 8765] [--root <carpeta>]` abre un servidor HTTP solo en `127.0.0.1`. Sirve los archivos de la carpeta, como `index.html`, y responde a `POST /check?name=<MAPA>` (cuerpo: el `TEXTMAP`) con el veredicto del motor en JSON.
- **Respuesta:** `valid`, `usable`, `kind`, `zone`, `diags` (con `error`, `code` y `message`), `connectors` (líneas aceptadas), `controlSectors`, `unreached` (sectores que no se alcanzan desde el primer conector), `boundary` (líneas entre lo alcanzado y lo demás) y `reach` (para cada conector, en el orden de `connectors`, los índices de los conectores que se alcanzan desde él, con la misma regla del validador) y `area` (para cada conector, el % del suelo que alcanza, medido como el aviso `UnreachableArea`).
- **Seguridad:** rechaza peticiones con otro `Host` y rutas fuera de la carpeta.
- **Uso en Prefab Forge:** la herramienta lo usa para validar cada prefab mientras se edita y marcar en el mapa las líneas que fallan.

**Otras órdenes útiles:**
- `uzb_prefab explain <wad> <MAPA>`: qué alcanza cada conector y qué líneas bloquean el paso.
- `uzb_prefab assemble ...` y `uzb_prefab mass ...`: montan mapas de prueba con el catálogo.

---

## 13. Recomendaciones para un buen catálogo

- **Un mismo ancho de conector** en todo el catálogo (128, o 128 y 256) y siempre en los ejes.
- **Variedad de conexiones:** muchas salas con **2–4 conectores** en lados distintos. Es lo que deja crecer el mapa.
- **Composición mínima por zona** para probar:
  - 2 salas de inicio;
  - 2 salas de salida;
  - 8–10 salas normales;
  - 3–4 pasillos o cruces;
  - unas cuantas decoraciones.
- **Tamaño:** cualquiera. Las salas muy grandes, de más de 2.048 unidades, encajan con más dificultad.
- **Huecos y puntos de juego:** marcarlos da más control que dejar que el motor los elija.
- **Zonas:** que los nombres de `user_zone` coincidan con los de `config "zones"` del `PROCINFO` del mod. En BlooM: `doom` y `blood`.
- **Texturas:** solo las de los recursos que se cargarán (IWAD y mod). La herramienta debería avisar de las desconocidas.

---

## 14. Si la herramienta recorta salas de mapas existentes

Si Prefab Forge extrae piezas de otros mapas, además de lo anterior debe:
1. **Cerrar los bordes cortados** con paredes de una cara, y marcar como conector solo los que cumplan §5.
2. **Copiar los sectores de control** de 3D floors y transferencias que use la pieza, y **quitar o resolver** las referencias a cosas que quedan fuera (`DanglingReference`). Ejemplo típico de BlooM: un trozo de suelo Doom con hiedra o hierba hecho con un 3D floor fino.
   - **Cómo funciona:** el sector del suelo lleva una etiqueta (`id`). El 3D floor lo define otro sector, el de control, normalmente apartado en el mapa, con una línea `Sector_Set3dFloor` (160) en su lado frontal cuyo `arg0` es esa etiqueta. Lo mismo vale para `Transfer_Heights` (209), las transferencias de luz (210, 211) y `ExtraFloor_LightOnly` (50).
   - **Al seleccionar el sector del suelo:** la herramienta debe añadir esos sectores de control con sus líneas y conservar el especial.
   - **Colocación:** debe darles vértices propios, sin compartir ninguno con la sala, y apartarlos de la pieza, por ejemplo en una fila 256 unidades por debajo.
   - **Lo que hace el motor:** los detecta y los traslada bajo el mapa final. Moverlos no cambia nada en el juego, porque actúan por etiqueta.
   - **Excepción:** si la pendiente del sector de control depende de alturas de vértice o de `Plane_Align`, moverlo la cambia. En ese caso conviene usar `floorplane_*`/`ceilingplane_*`.
3. **Convertir en planos explícitos** las pendientes que dependan de sectores de fuera.
4. **Quitar** inicios de jugador, llaves y, si procede, monstruos y objetos, o bien poner `user_keepthings`.
5. **No distribuir** geometría de mapas comerciales cuyos derechos no se tengan.

---

## 15. Requisitos mínimos de la herramienta

1. Escribir el WAD de §2: un mapa por prefab, `MAP01…` en orden, sin renumerar los existentes.
2. Escribir el UDMF de §3 con los campos `user_*` con su tipo exacto.
3. Permitir fijar la ficha (§4), marcar conectores (§5) y colocar huecos y puntos de juego (§6, §7).
4. Comprobar antes de exportar lo más evidente: una sola ficha, conectores de una cara y de 64–512, franja de 32 libre y texturas existentes.
5. Ejecutar `uzb_prefab check` sobre el WAD exportado y mostrar los errores por prefab.

---

## 16. Ejemplos verificados

Los tres mapas siguientes forman `ejemplos.wad` y pasan `uzb_prefab check` sin errores: `3 prefabs: 3 valid, 0 with errors, 3 usable by the assembler`.

### MAP01: sala con dos conectores, puntos de juego y un hueco

```
namespace = "zdoom";

// MAP01: sala 256x256 con dos conectores de 128 (oeste y este)
vertex { x = 0.0; y = 0.0; }      // 0
vertex { x = 0.0; y = 64.0; }     // 1
vertex { x = 0.0; y = 192.0; }    // 2
vertex { x = 0.0; y = 256.0; }    // 3
vertex { x = 256.0; y = 256.0; }  // 4
vertex { x = 256.0; y = 192.0; }  // 5
vertex { x = 256.0; y = 64.0; }   // 6
vertex { x = 256.0; y = 0.0; }    // 7

// recorrido en sentido horario: la sala queda a la derecha (lado frontal)
linedef { v1 = 0; v2 = 1; sidefront = 0; blocking = true; }
linedef { v1 = 1; v2 = 2; sidefront = 1; blocking = true; user_conn = "open"; }
linedef { v1 = 2; v2 = 3; sidefront = 2; blocking = true; }
linedef { v1 = 3; v2 = 4; sidefront = 3; blocking = true; }
linedef { v1 = 4; v2 = 5; sidefront = 4; blocking = true; }
linedef { v1 = 5; v2 = 6; sidefront = 5; blocking = true; user_conn = "door"; }
linedef { v1 = 6; v2 = 7; sidefront = 6; blocking = true; }
linedef { v1 = 7; v2 = 0; sidefront = 7; blocking = true; }

sidedef { sector = 0; texturemiddle = "STARTAN2"; }
sidedef { sector = 0; texturemiddle = "STARTAN2"; }
sidedef { sector = 0; texturemiddle = "STARTAN2"; }
sidedef { sector = 0; texturemiddle = "STARTAN2"; }
sidedef { sector = 0; texturemiddle = "STARTAN2"; }
sidedef { sector = 0; texturemiddle = "STARTAN2"; }
sidedef { sector = 0; texturemiddle = "STARTAN2"; }
sidedef { sector = 0; texturemiddle = "STARTAN2"; }

sector { heightfloor = 0; heightceiling = 128; texturefloor = "FLOOR4_8"; textureceiling = "CEIL3_5"; lightlevel = 160; }

// ficha
thing { x = 128.0; y = 128.0; type = 32740; angle = 0; skill1 = true; skill2 = true; skill3 = true; skill4 = true; skill5 = true; single = true;
        user_kind = "room"; user_zone = "doom"; user_role = "any"; user_weight = 1.0; }
// puntos de juego y un hueco de decoración
thing { x = 64.0; y = 128.0; type = 32742; angle = 0; skill1 = true; skill2 = true; skill3 = true; skill4 = true; skill5 = true; single = true; user_spot = "start"; }
thing { x = 192.0; y = 192.0; type = 32742; angle = 180; skill1 = true; skill2 = true; skill3 = true; skill4 = true; skill5 = true; single = true; user_spot = "monster"; user_count = 2; }
thing { x = 192.0; y = 64.0; type = 32742; angle = 0; skill1 = true; skill2 = true; skill3 = true; skill4 = true; skill5 = true; single = true; user_spot = "item"; }
thing { x = 128.0; y = 200.0; type = 32741; angle = 270; skill1 = true; skill2 = true; skill3 = true; skill4 = true; skill5 = true; single = true; user_place = "floor"; user_size = 32.0; }
```

### MAP02: sala de salida

```
namespace = "zdoom";

// MAP02: sala de salida 192x192 con un conector al oeste y un interruptor de salida al este
vertex { x = 0.0; y = 0.0; }      // 0
vertex { x = 0.0; y = 32.0; }     // 1
vertex { x = 0.0; y = 160.0; }    // 2
vertex { x = 0.0; y = 192.0; }    // 3
vertex { x = 192.0; y = 192.0; }  // 4
vertex { x = 192.0; y = 128.0; }  // 5
vertex { x = 192.0; y = 64.0; }   // 6
vertex { x = 192.0; y = 0.0; }    // 7

linedef { v1 = 0; v2 = 1; sidefront = 0; blocking = true; }
linedef { v1 = 1; v2 = 2; sidefront = 1; blocking = true; user_conn = "open"; }
linedef { v1 = 2; v2 = 3; sidefront = 2; blocking = true; }
linedef { v1 = 3; v2 = 4; sidefront = 3; blocking = true; }
linedef { v1 = 4; v2 = 5; sidefront = 4; blocking = true; }
// Exit_Normal (243) al pulsar
linedef { v1 = 5; v2 = 6; sidefront = 5; blocking = true; special = 243; playeruse = true; }
linedef { v1 = 6; v2 = 7; sidefront = 6; blocking = true; }
linedef { v1 = 7; v2 = 0; sidefront = 7; blocking = true; }

sidedef { sector = 0; texturemiddle = "STARTAN2"; }
sidedef { sector = 0; texturemiddle = "STARTAN2"; }
sidedef { sector = 0; texturemiddle = "STARTAN2"; }
sidedef { sector = 0; texturemiddle = "STARTAN2"; }
sidedef { sector = 0; texturemiddle = "STARTAN2"; }
sidedef { sector = 0; texturemiddle = "SW1EXIT"; }
sidedef { sector = 0; texturemiddle = "STARTAN2"; }
sidedef { sector = 0; texturemiddle = "STARTAN2"; }

sector { heightfloor = 0; heightceiling = 128; texturefloor = "FLOOR4_8"; textureceiling = "CEIL5_1"; lightlevel = 192; }

thing { x = 96.0; y = 96.0; type = 32740; angle = 0; skill1 = true; skill2 = true; skill3 = true; skill4 = true; skill5 = true; single = true;
        user_kind = "room"; user_zone = "doom"; user_role = "exit"; }
```

### MAP03: decoración «Doom Decoration» (grupo de actores)

```
namespace = "zdoom";

// MAP03: decoración «Doom Decoration» (arte Blood para zonas Doom): grupo de actores sin geometría.
// La ficha es el punto de anclaje; el resto se coloca alrededor.
thing { x = 0.0; y = 0.0; type = 32740; angle = 0; skill1 = true; skill2 = true; skill3 = true; skill4 = true; skill5 = true; single = true;
        user_kind = "decor"; user_zone = "blood"; user_target = "doom"; user_size = 48.0; }
thing { x = -24.0; y = 0.0; type = 2028; angle = 0; skill1 = true; skill2 = true; skill3 = true; skill4 = true; skill5 = true; single = true; }
thing { x = 24.0; y = 0.0; type = 2028; angle = 0; skill1 = true; skill2 = true; skill3 = true; skill4 = true; skill5 = true; single = true; }
```

En un caso real, los actores de MAP03 serían de Blood, por ejemplo una tumba o un montón de tierra de BlooM.
