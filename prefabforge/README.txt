Prefab Forge 0.6 — prototype
Open index.html in current Chrome/Edge. Load WAD/IWAD or PK3/ZIP containing WADs. Select whole sectors, Add to PFX. Click a collection item to edit its kind, zone, role, connectors and markers. Double-click to place selected marker. Select source map again to extract another piece. Export WAD; place under prefabs/ in mod PK3, never maps/.
Doom classic binary geometry and basic flags, limited action conversion; untranslated specials block export. Hexen binary reading is experimental. UDMF preserved for known block types. IDs are monotonic within current session. No persistent project yet. Connector candidates are automatically marked if basic width and height pass; manually cycle wall/open/door. Official validator not bundled: run uzb_prefab check prefabs.wad separately. No slope baking, external reference resolution, ACS support, texture checks or reachability validation (run the official validator for reachability). Browser version only.

Controls v0.6: Arrow keys pan continuously; right mouse drag pans. Click or drag replaces selection; Shift+click or Shift+drag adds sectors. Clear selection resets all.

Ctrl+click removes the clicked sector without affecting the rest of the selection. Ctrl+drag removes sectors within the selection rectangle; the rectangle is red. The right-click context menu is disabled over the map.

Cambios para UZBloom (2026-12-02)

Cómo abrirla: doble clic en index.html (Chrome o Edge). El validador de UZBloom va dentro de la página: es el mismo código del motor compilado a WebAssembly, así que cada prefab se comprueba exactamente como lo hará el motor, sin servidor ni .bat.

Texturas: la primera vez pulsa «Texturas…» y elige Doom2.wad y bloom.pk3; la herramienta los recuerda y en las siguientes sesiones los carga sola (o tras un clic en «Texturas…» si el navegador vuelve a pedir permiso). El IWAD se lee siempre primero, aunque lo elijas en otro orden.

PrefabForge.bat sigue funcionando y es opcional: abre la herramienta con un validador HTTP que además le pasa Doom2.wad y bloom.pk3 sin elegirlos.

Para regenerar el validador integrado tras cambiar el código del motor: python src/procedural/tests/build_prefab_wasm.py (necesita Emscripten; está instalado en C:\Users\angon\emsdk).

Si el validador se cierra (su ventana minimizada), la página lo dice y se reconecta sola en unos segundos cuando vuelves a abrir PrefabForge.bat; no hace falta recargarla ni pierdes la colección.

Validación al momento:
- Cada prefab se comprueba con las reglas del motor (incluido si se puede recorrer) al añadirlo y con cada cambio: tipo, zona, rol, conectores, marcas.
- El panel VALIDATION muestra el veredicto (VÁLIDO o RECHAZADO), qué significa cada error y cómo corregirlo.
- En el mapa: en rojo, las líneas que nombra el validador (conectores no válidos, líneas que se cruzan, conectores aislados); en morado discontinuo, dónde se corta el camino del jugador.
- La colección muestra «UZBloom: válido» o «RECHAZADO» en cada prefab, y al exportar avisa de los rechazados.
- Validar-prefabs.bat sigue sirviendo para comprobar un WAD ya exportado (arrástralo encima).

Vista 3D (tecla Q):
- Q cambia entre la vista cenital y la 3D; al volver, la vista cenital se centra donde estaba la cámara.
- WASD para moverse (como el noclip de Doom, en la dirección en que miras), ratón para mirar (haz clic en la vista para capturarlo; Esc lo suelta; también se puede arrastrar con el botón izquierdo), Espacio/C para subir y bajar, Mayús para ir rápido, flechas para girar.
- T muestra u oculta las cosas.
- Texturas reales: con PrefabForge.bat se cargan solas (Doom2.wad y bloom.pk3, por este orden; las rutas se cambian al principio del .bat). Sin él, usa el botón «Texturas…» para elegir el IWAD y el mod. El archivo abierto como origen también cuenta. Se leen como el motor: PLAYPAL, PNAMES/TEXTURE1/TEXTURE2, TEXTURES, los espacios F_/P_/TX_ de los WAD y las carpetas textures/, flats/, patches/ y graphics/ de los PK3 (PNG, JPEG, gráficos de Doom, flats). Solo se decodifican las texturas que usa el mapa, y el PK3 no se carga entero.
- Se respetan los desplazamientos, las escalas, el anclaje (unpegged), el desplazamiento y el giro de los flats, y las texturas transparentes. Una textura que no se encuentra se muestra con un color fijo.
- También se ven pendientes, 3D floors (por ejemplo, la hiedra o la hierba sobre el suelo), cosas (verde; marcas de prefab en naranja, rosa y azul), conectores (tinte cian), sectores seleccionados (tinte naranja) y las marcas del validador.

Idioma: el botón «Idioma» cambia entre castellano e inglés (se recuerda en el navegador). Los errores del validador se traducen y cada uno trae una explicación de cómo corregirlo.

Proyectos: «Guardar proyecto» (o Ctrl+S) guarda un archivo .pfproj con toda la colección tal como está: cada prefab con sus marcas, conectores, tipo, zona y avisos, de qué archivo, mapa y sectores salió, y el siguiente número libre. «Abrir proyecto» la recupera para seguir arreglando y volver a exportar el WAD. En Chrome y Edge, Ctrl+S sobrescribe el mismo archivo; en otros navegadores se descarga. Si cierras la página con cambios sin guardar, avisa. El proyecto no guarda el WAD o PK3 de origen: para recortar más piezas, ábrelo con «Abrir WAD / PK3».

Texturas de los prefabs: cada archivo que abres con «Abrir WAD / PK3» se suma a los recursos de texturas (antes, abrir el WAD de prefabs exportado sustituía a bloom.pk3 y los prefabs se veían sin texturas).

Quitar sectores de una pieza: dentro de un prefab de la colección, clic en un sector (no sobre una pared) lo selecciona, Mayús+clic añade más y arrastrar selecciona varios. Supr (o el botón «Quitar de la pieza los sectores seleccionados») los quita: la pieza se vuelve a recortar de sí misma sin ellos, las paredes que quedan al aire pasan a ser borde, las cosas de esos sectores se van y los sectores de control de los 3D floors que siguen actuando se conservan. Ctrl+Z deshace el último cambio de la pieza (hasta 30): quitar sectores, conectores, unir, partir, quitar especiales y los botones de arreglo.

Especiales que actúan fuera de la pieza: si una línea (también una interior, como las que se activan al pisarlas) tiene un especial que actúa sobre un sector que no está en la pieza, el validador la rechaza («DanglingReference»). En VALIDACIÓN aparece el botón «Quitar los especiales que actúan fuera de la pieza», y Ctrl+clic en esa línea también lo quita (con confirmación).

Exportar: si algún prefab tiene errores, la herramienta pregunta si exportar igualmente (el motor no usa los prefabs con errores y usa el resto).

Conectores elegidos por ti (desde 2026-12-02): un clic en cualquier pared exterior la hace conector (pared → abierto → puerta → pared) y se respeta; si algo puede fallar (estrecho, muy ancho, con especial, techo bajo, foso sin pasarela, una línea demasiado cerca por fuera) la etiqueta y el validador lo avisan, pero no lo impiden. Solo las líneas interiores no pueden ser conector. En gris discontinuo siguen las paredes que cumplen todas las reglas (son las que usa «Elegir conectores automáticamente»). Ctrl+clic hace los arreglos: unir trozos rectos, abrir un conector de 128 en una pared larga (desde 160 unidades) o quitar un especial (con confirmación). Los especiales se describen en castellano (por ejemplo, «Exit_Normal: salida del nivel»).

Conectores en el mapa: dentro de un prefab, las paredes que pueden ser conector se ven en gris discontinuo, los conectores abiertos en cian y las puertas en naranja. Un clic en una pared la cambia: pared → abierto → puerta → pared. Al pasar el ratón se resalta y dice a qué % del suelo lleva. El clic solo cambia conectores con el selector de marcas en «sin marca»; con una marca elegida, el doble clic la coloca. Ya no hay lista de líneas en el editor. Al pasar el ratón por una pared que no puede ser conector, la etiqueta dice por qué (línea interior, longitud fuera de 64-512, poca altura libre, especial, foso mortal delante o una línea a menos de 32 unidades por fuera).

Paredes partidas: si una pared recta del borde está partida en trozos (uno de menos de 64 unidades no puede ser conector), al pasar el ratón por un trozo la etiqueta ofrece unirla con los trozos rectos contiguos. Un clic los une en una sola línea del prefab (el mapa original no cambia) y la marca como conector. Solo se unen trozos del borde exterior, del mismo sector, en línea recta, sin especiales y con esquinas que no comparte ninguna otra línea; la pared unida debe medir de 64 a 512 unidades y cumplir el resto de reglas. Los números de línea del prefab cambian al unir. No hay deshacer: si no te convence, quita el prefab y vuelve a añadirlo.

Paredes largas: en una pared de más de 512 unidades, un clic abre en ese punto un conector de 128 unidades (la pared se parte en el prefab; el mapa original no cambia).

Quitar un especial: en una pared con un especial que, sin él, podría ser conector (por ejemplo un interruptor), la etiqueta lo ofrece; el clic pide confirmación diciendo qué especial es (y si es la salida de la sala) y lo quita. Nunca se ofrece en los especiales que construyen el mapa (3D floors, transferencias, pendientes, horizontes, 3D midtex) ni en las líneas de los sectores de control.

Avisos que no bloquean: un conector con techo bajo (menos de 72; menos de 56, el jugador se agacha) o delante de un foso mortal sin pasarela se puede marcar; la etiqueta y el validador lo avisan.

Elegir conectores automáticamente (botón del editor): marca un momento todos los bordes que pueden ser conector, pregunta al validador integrado cuáles se alcanzan entre sí y cuánto suelo alcanza cada uno, y se queda con el mejor grupo (más suelo; a igualdad, más conectores). Cada línea de la lista muestra el % del suelo al que lleva. Si el mejor grupo llega a menos del 20 %, avisa: los bordes cortados dan a franjas finas (hiedra, marcos) o a zonas cerradas por líneas infranqueables o por puertas que abría un ACS; añade los sectores que faltan o recorta por otro sitio. La línea morada discontinua marca dónde termina la zona que se puede recorrer.

Conectores aislados: al recortar, cada borde cortado que cumple las reglas básicas se marca como conector. Si desde unos conectores no se llega a otros, el validador rechaza la pieza («Unreachable») y marca esos conectores en rojo. El botón «Desmarcar conectores aislados», en VALIDACIÓN, se queda con el grupo más grande de conectores que se alcanzan entre sí y desmarca los demás de una vez. También puedes desmarcarlos a mano en la lista de líneas del editor (hasta que digan «pared»).

ACS y polyobjects: la validación básica dice qué líneas y cosas llevan un especial no admitido (ACS, polyobject, portal) o una puerta con llave, y las marca en rojo en el mapa aunque el validador no esté conectado. El botón «Quitar ACS y cosas no admitidas» quita del prefab los especiales ACS (lo que hacía el script ya no ocurrirá) y las marcas de polyobject y de cámara. Las líneas de un polyobject no se quitan: deja su sector fuera de la selección.

Pendientes (Plane_Align): al recortar, la pendiente se convierte en un plano explícito con el mismo cálculo que hace el motor al cargar el mapa, así que se conserva aunque el sector de referencia quede fuera.

3D floors y transferencias:
- Al seleccionar un sector, la herramienta se lleva los sectores de control de las líneas Sector_Set3dFloor (160), Transfer_Heights (209), transferencias de luz (210, 211) y ExtraFloor_LightOnly (50) que apuntan a él. Conservan su especial y van con vértices propios en una fila 256 unidades por debajo de la pieza; UZBloom los lleva bajo el mapa final.
- Si un sector de control tiene la pendiente hecha con alturas de vértice o Plane_Align, moverlo la cambia: la herramienta avisa.

Exportación:
- Los bordes cortados se escriben como líneas de una cara sin "sideback = -1".
- Un conector candidato necesita libre de líneas la franja de 32 unidades por fuera.
- La validación rechaza polyobjects (incluido 283), ACS con nombre (arg0str), puertas con llave (las pone UZBloom) y referencias a sectores fuera del prefab.
- Al abrir un WAD de prefabs exportado, la herramienta ofrece cargarlo en la colección: conserva los nombres y los nuevos siguen la numeración (renumerar cambiaría los mapas generados y anularía las partidas guardadas).

Comprobado con 37 extracciones de 3D floors reales de los mapas de BlooM y en Chrome (vista 3D, WASD, ratón, validador), sin errores de consola.
