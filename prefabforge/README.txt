Prefab Forge 1.0 (2026-12-04): editor de scripts ACS

Detalle y teclas en el manual (F1), apartado 17 «El editor de scripts (ACS)».

- F10 o el botón de la barra abren un editor de scripts como el de Ultimate Doom Builder: una pestaña con el SCRIPTS del mapa de origen, otra con los scripts de la pieza activa (no se cierran) y las de los archivos .acs abiertos o nuevos.
- Colores de sintaxis; lista de palabras al escribir y con Ctrl+Espacio (palabras clave, funciones, especiales, constantes y palabras del texto); número de argumentos al abrir el paréntesis; sangrado automático; Tab y Mayús+Tab sobre varias líneas; buscar y reemplazar (Ctrl+F, F3, Mayús+F3); ir a una línea (Ctrl+G); lista de scripts y funciones; F2 abre la palabra en el ZDoom wiki.
- Compilar (F9) con ACC 1.60, el compilador oficial de ZDoom, convertido a WebAssembly: los errores salen abajo con su pestaña y su línea, la línea se marca y un clic lleva a ella. Los #include encuentran zcommon.acs y las otras pestañas abiertas.
- ACC procede del código de Raven Software, que no tiene licencia GPL: no va dentro de index.html. Es el archivo uzb-acc.js, que genera src/procedural/tests/build_acc_wasm.py en build-phase16/acc/web y copia junto a esta página (prefabforge/uzb-acc.js, excluido de Git). Si falta, la página lo pide una vez y el navegador lo guarda.
- Los scripts de cada pieza se guardan en el proyecto y van en prefabs.wad como BEHAVIOR y SCRIPTS tras su TEXTMAP. Desde el 2026-12-07 (FASE 1.6, parte 2) el motor los ejecuta: cada copia de la pieza tiene sus scripts y sus variables, y dentro de ellos se usan los números de la pieza (manual, apartado 17). El validador recibe los scripts compilados; si ACC está a mano, la pieza se compila sola antes de validarla.
- Namespace: las piezas con "dsda" (lo escribe Ultimate Doom Builder si se guardan con la configuración de DSDA-Doom, como la MAP01 de prefabs/prefabs.wad de bloom.pk3) se cambian solas a "zdoom" al cargarlas; con otro namespace distinto de zdoom, la consola de validación ofrece un botón. Para que quede, guarda el proyecto o exporta el WAD.
- Longitud de las líneas: en modo líneas, la línea bajo el ratón y las elegidas muestran su longitud en el mapa, y el resumen de la selección da la longitud o la suma; al mover vértices, líneas o sectores se ve la de las líneas que cambian (manual, apartado 8).
- Copiar y pegar como Ultimate Doom Builder (manual, apartados 9 y 13): en la vista 3D, Ctrl+C copia la textura de la cruz, el botón central (o Ctrl+V) la pega, Mayús+botón central rellena, Mayús+C / Mayús+V copian y pegan el desplazamiento (y el giro de suelos y techos). En 2D y 3D, Ctrl+Mayús+C copia las propiedades, Ctrl+Alt+V las pega y Ctrl+Mayús+V pregunta cuáles.
- Al abrir un WAD o PK3 con piezas se abre el panel 2 (Colección PFX); los conectores se marcan en las piezas, no en los mapas de origen del panel 1 (manual, apartados 4 y 5).
- Vista del mapa 2D (manual, apartado 9): la lista junto a la rejilla elige Líneas, Luz, Suelos o Techos, como los botones de vista de Ultimate Doom Builder. En Suelos y Techos cada sector lleva su textura colocada como en el juego (desplazamiento, escala y giro) y oscurecida por su luz.
- Rejilla como TrenchBroom (manual, apartados 9 y 16): las teclas 1 a 9 eligen 1, 2, 4, 8, 16, 32, 64, 128 o 256 unidades y 0 la oculta o la muestra (los puntos se siguen pegando a ella). Líneas más marcadas cada 64 unidades, eje X rojo y eje Y verde. Solo en el mapa 2D.
- Crear sector (M): el área cerrada bajo el ratón se convierte en un sector nuevo (botón izquierdo; el derecho abre además sus propiedades). Sirve para líneas cerradas sin sector o con el sector equivocado.
- Guardar en el PK3: con el PK3 de la colección abierto, escribe el prefabs.wad dentro de él, en lugar del suyo; las demás entradas no cambian. En Chrome y Edge pide la carpeta del PK3, guarda una copia (nombre.antes-forge-fecha) la primera vez y lo sobrescribe; en otros navegadores lo descarga (manual, apartado 15).
- Cielo en la vista 3D: suelos, techos, escalones y paredes que muestran el cielo pintan la textura del cielo (RSKY1 o SKY1) según hacia dónde se mira (manual, apartado 13). En la partida, las paredes de una cara sin textura de los sectores de cielo reciben Line_Horizon y muestran el cielo (apartado 10).
- Grupos de conectores y portales (manual, apartado 7): los conectores que no se alcanzan entre sí ya no son un error. Forman grupos, la consola da el aviso ConnectorGroups y en el mapa 2D cada conector lleva un disco de color con el número de su grupo. En la partida, el jugador entra por un grupo y UZBloom une cada uno de los demás con un portal de ida y vuelta (Line_SetPortal) a un conector libre abierto, de una sola línea, de la misma pieza, aunque el suelo esté a otra altura. Desde 2026-12-05 la pieza solo se coloca donde todos sus grupos quedan unidos, y si eso no es posible de ninguna manera la consola da el aviso UnjoinableGroups: el motor no la usará nunca. Desde 2026-12-06 el aviso también sale cuando la propia pieza ocupa el sitio (48 unidades) que cada portal necesita detrás de su conector. Ya no aparece el botón «Desmarcar conectores aislados».
- Alturas con la rueda en la vista 3D (manual, apartados 13 y 16), como en Ultimate Doom Builder: rueda arriba o abajo sube o baja 8 unidades los suelos y techos elegidos o, si no hay ninguno elegido, el que está en la cruz; con Mayús, 1. En una rampa se mueve el plano entero. RePág y AvPág hacen lo mismo, ahora también sin nada elegido. En el mapa 2D la rueda sigue acercando y alejando.
- El menú del navegador (copiar, pegar, guardar imagen) ya no sale al pulsar el botón derecho en la página ni sobre la ventana de propiedades; sí sale en los campos de texto y en el editor de scripts.
- Propiedades en el panel (2026-12-05, manual, apartado 10): son el apartado 5 del acordeón de la izquierda y solo aparecen con algo elegido en el modo en uso. Cada cambio se aplica al momento y se deshace con Ctrl+Z. «Texturas» pasa a ser el apartado 6.
- Papel automático (2026-12-05): una sala o sección con una línea de salida pasa a ser sala de salida, y una con un inicio de jugador, sala de inicio; la marca «línea de salida» ya no hace falta para eso. El motor pone al jugador donde está ese inicio.
- Vista 3D (2026-12-05): Ctrl+A (o Ctrl+D, que hace lo mismo) alinea los suelos o techos elegidos con el de la cruz; las flechas mueven la textura de la cruz si no hay nada elegido; la cruz apunta también a los 3D floors. En modo vértices el botón derecho parte la línea, y un vértice solo se añade sobre una línea.
- Salida que no se puede pisar (BlockedExit, 2026-12-05): una salida que se activa al cruzarla y que una pared o un pilar a menos de 16 unidades deja fuera del alcance del jugador es un error. El botón de la consola de validación hace que se active también al usarla.
- Un conector sin usar con textura propia la conserva en la partida (2026-12-05).
- Alineado automático de paredes en la vista 3D (2026-12-05, manual, apartado 13): Ctrl+A alinea en horizontal y en vertical, desde la pared de la cruz, las paredes unidas con la misma textura (o solo las elegidas, si hay dos o más); Ctrl+Mayús+A, solo en vertical. En Ultimate Doom Builder es A, que aquí mueve la cámara. Desde 2026-12-05 es la misma tecla para paredes, suelos y techos: hace una cosa u otra según lo que haya en la cruz, y Ctrl+D hace lo mismo.
- Altura libre del sector (2026-12-05, manual, apartado 10): junto a «Altura suelo» y «Altura techo», la diferencia entre las dos; si se escribe, el techo se pone a esa distancia del suelo.
- «Exportar mapa» descarga el mapa de origen como WAD UDMF con su TEXTMAP, su BEHAVIOR (el original si el texto no cambió; si no, recompilado), su SCRIPTS y sus otros lumps (DIALOGUE...).

Prefab Forge 0.9 (2026-12-04): controles de Ultimate Doom Builder

Detalle en el manual (F1), apartados 8 y 9.

- Ratón como en UDB con su configuración de serie: el botón izquierdo elige (clic: añade o quita; arrastrar: rectángulo; Mayús amplía, Ctrl quita, las dos intersecan); el derecho edita (clic: propiedades; arrastrar: mover; en el vacío: dibujar o, en modo cosas, añadir una cosa); el central pinta la selección; Espacio mantenido desplaza la vista.
- Teclas de UDB: Ctrl+D dibuja y Ctrl+Mayús+D dibuja un rectángulo; Insert inserta; Supr borra y Retroceso disuelve; J une y Mayús+J fusiona sectores; F voltea líneas y Mayús+F intercambia sus caras; E edita la selección (mover, estirar y girar con una caja); Ctrl+C, Ctrl+X y Ctrl+V copian, cortan y pegan; Ctrl+Y rehace; C vacía la selección; Inicio encaja la vista; W (y Q) abren la vista 3D.
- Al mover, lo arrastrado se pega a un vértice quieto a menos de 20 píxeles, si no a una línea en los cruces de la rejilla, y si no a la rejilla (Mayús quita la rejilla y Ctrl el pegado). Las líneas que se cruzan se parten. Esc devuelve todo a su sitio.
- Las rampas por plano (floorplane, ceilingplane) de los sectores que se mueven enteros acompañan al moverlos, girarlos, estirarlos y pegarlos.
- Límites: pegar cosas en modo sectores no está; la caja de editar la selección no tiene botones de espejo; Ctrl o Mayús con la rueda no cambian alturas.

Prefab Forge 0.8 (2026-12-04): editor de mapas, etapa 2 (geometría)

Detalle y teclas en el manual (F1), apartado 9 «Editar la geometría».

- Mover con el ratón vértices, líneas, sectores (con las cosas que tienen dentro) y cosas, una o varias a la vez, ajustando a la rejilla ([ y ] la cambian; Mayús mueve sin rejilla). Al soltar se unen los vértices que coinciden, un vértice sobre una línea la parte y dos líneas superpuestas quedan en una de dos caras: así se pegan dos salas.
- Dibujar (D) líneas y sectores y rectángulos (R): fuera de los sectores crea un sector nuevo; dentro de uno, un sector interior; de pared a pared, parte el sector en dos; lo que cruza otras líneas las parte.
- Insertar (Insert) vértices (sobre una línea la parte) y cosas; borrar (Supr) vértices (dos líneas se unen en una), líneas (los dos sectores que separaban se unen) y sectores (con sus paredes y las cosas que tenían dentro, menos la 32740).
- Botones del visor para dibujar, rectángulo, insertar, borrar y la rejilla.
- Ctrl+Z deshace también en el mapa de origen, mientras no se cambie de mapa.
- Esc cierra solo la ventana de encima (por ejemplo, el navegador de texturas abierto desde las propiedades) y vuelve al editor.
- Q abre la vista 3D con el ratón ya capturado, sin hacer clic; al cerrar una ventana en 3D, o al pulsar W A S D, se vuelve a capturar.
- Límite: al mover, las líneas que se cruzan sin tocarse en un vértice no se parten.

Prefab Forge 0.7 (2026-12-03): interfaz Forge y editor de mapas, etapa 1

El manual completo está dentro del programa: botón de ayuda (?) de la barra de arriba o F1, en castellano y en inglés. Ya no hay explicaciones repartidas por la interfaz; las secciones de más abajo son el historial de cambios y, donde no coincidan con lo que sigue, manda esto y el manual.

- Estética de las herramientas Forge (la de Modeler Forge): barra de arriba con iconos y nombre al pasar el ratón, lateral izquierdo con cinco paneles en acordeón (uno abierto a la vez, con resumen al cerrarse): Archivo de origen, Colección PFX, Pieza activa, Selección y Reemplazar texturas.
- Validación abajo, como consola: errores en rojo, avisos en naranja, lo correcto en verde; los botones de arreglo siguen ahí. Un clic en su cabecera la pliega.
- Modos de edición, como en los editores de mapas: P prefab (lo de siempre: recortar y marcar conectores), V vértices, L líneas, S sectores, T cosas. Clic, Mayús+clic, Ctrl+clic, rectángulo, Esc, Ctrl+A.
- Ventana de propiedades (doble clic o Intro) de líneas, caras, sectores, cosas y vértices: texturas con miniatura, desplazamientos, escalas, alturas, luz, acciones con sus argumentos, etiquetas, ids y banderas; con varios elementos, solo cambia lo que tocas. Pestaña «Campos UDMF» con todos los campos tal cual.
- Navegador de texturas con miniaturas de los recursos cargados (botón Texturas), filtro con comodín * y pestañas: en la pieza, paredes, planos, todas.
- Reemplazar una textura por otra en la pieza o en todas las piezas, y «Texturizar bordes de corte».
- Vista 3D: un clic elige la superficie de la cruz (parte de pared, suelo o techo); Ctrl+C/Ctrl+V copian y pegan texturas, B abre el navegador, flechas mueven la textura, RePág/AvPág la altura, +/− la luz, Supr quita la textura, R reinicia el desplazamiento.
- Todo cambio pasa por los bloques UDMF de la pieza: se conservan las marcas del prefab (user_conn, user_cut, cosas 32740-32743 y los campos user_*), cada cambio se puede deshacer (Ctrl+Z) y la pieza se vuelve a validar sola.
- STARTAN3 de BLM01: las paredes con STARTAN3 de una sola cara se tratan como bordes de corte (user_cut) y en la partida toman la textura de la pared vecina. Si les pones una textura media en la cara frontal (por propiedades, panel Selección, 3D o reemplazo), pierden la marca y se queda la tuya.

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

Zona de la pieza (user_zone): desde el 2026-12-08 es cualquier palabra sin espacios ni comas, no solo doom, blood o neutral; los nombres los decide el mod. La lista del editor ofrece las zonas de las piezas de la colección y las del PROCINFO del archivo abierto (el lump PROCINFO de un WAD o el procinfo.txt de la raíz de un PK3: sus «zones» y sus claves «overlay.<zona>»); «otra…» deja escribir una nueva (Intro la acepta, Escape la cancela). Una pieza nueva toma la zona de la última pieza de la colección; si no hay ninguna, la primera del PROCINFO, y si tampoco, neutral.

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

Líneas en la vista 3D (desde 2026-12-03): con Q entras en la vista 3D; haz clic para capturar el ratón y, ya capturado, cada clic selecciona la pared que está en la cruz del centro (se ve resaltada). Mayús+clic coge también las líneas de paso entre sectores (las que tienen una acción, como una salida, se cogen siempre). Con la línea elegida: 1 = conector (pared → abierto → puerta), 2 = línea de salida, 3 = unir trozos o quitar un especial, 4 = abrir un conector de 128, 0 = soltarla. La barra de abajo dice qué es la línea. Las acciones funcionan dentro de una pieza.

Línea de salida (desde 2026-12-03): en los mapas de BlooM la salida la hace un script (ACS), que las piezas no pueden llevar, así que al recortar desaparece. Para ponerla: en la lista de marcas de abajo elige «línea de salida» y haz clic en una pared (será un interruptor que el jugador pulsa) o en una línea de paso (el nivel termina al pisarla). Otro clic la quita. La pieza pasa a ser sala de salida.

Sectores cerrados (desde 2026-12-03): puertas que en el mapa de origen abría un script quedan cerradas para siempre en la pieza y cortan el camino. En VALIDACIÓN aparece el botón «Convertir en puertas los sectores cerrados que nada abre»: los convierte en puertas normales (se abren con la tecla de usar); si una línea ya tenía otra acción encadenada, la sustituye y lo avisa.

Bordes recortados (desde 2026-12-03): al cortar, los bordes que eran abiertos reciben una textura provisional (STARTAN3) y quedan marcados; en el juego toman la textura de la pared de al lado, continuando su desplazamiento. Las piezas hechas antes se marcan solas al abrir el proyecto: ábrelo, guarda y exporta de nuevo.

Ascensores (desde 2026-12-03): un escalón demasiado alto para subirlo (más de 24 unidades) que en el mapa de origen movía un script se convierte en ascensor con Ctrl+clic en la línea entre el sector bajo y el alto (también con la tecla 3 en la vista 3D): la línea pasa a ser un ascensor normal de Doom (Plat_DownWaitUpStay); el jugador la usa desde abajo, el suelo baja y lo sube.

Colección (desde 2026-12-03): las secciones de la derecha se pliegan con un clic en su título. Las piezas se eligen en un desplegable (✓ válida, ✗ con el número de errores), con ◀ ▶ para pasar a la anterior o la siguiente, «Abrir» y «Quitar».

Paredes partidas (desde 2026-12-03): si una pared está cortada en varios trozos (porque por dentro hay varios sectores pegados a ella), marca cualquiera de los trozos con clic: los trozos marcados que van seguidos en línea recta son UN SOLO conector, y un clic en cualquiera de ellos cambia toda la fila a la vez (pared, abierto o puerta). Al pasar el ratón, la etiqueta dice «un solo conector de N trozos seguidos». En el juego se abren todos juntos.

Salto (desde 2026-12-02): el selector «Salto» de la barra de arriba dice al validador hasta qué altura sube el jugador saltando (48 en BlooM, 32 en Doom, o sin saltos). Pon el mismo valor que «jump» en el PROCINFO. Las pasarelas o suelos que suben más de 24 unidades de golpe (los que en BlooM se suben saltando) ya no cortan el camino.

Piezas de cielo (desde 2026-12-02): selecciona los sectores del skybox de un mapa (la sala cerrada con la cámara de cielo, cosa 9080), añádelos y elige el tipo «cielo (skybox)». Se quitan los conectores y, si no tenía cámara, se añade una en el centro a media altura. En cada mapa el motor sortea una pieza de cielo, la pone aparte del mapa y todo el cielo del mapa muestra esa escena. En PROCINFO, config "skybox" = 0.5 hace que solo la mitad de los mapas lleve una (1 = todos).

Conectores elegidos por ti (desde 2026-12-02): un clic en cualquier pared exterior la hace conector (pared → abierto → puerta → pared) y se respeta; si algo puede fallar (estrecho, muy ancho, con especial, techo bajo, foso sin pasarela, una línea demasiado cerca por fuera) la etiqueta y el validador lo avisan, pero no lo impiden. Solo las líneas interiores no pueden ser conector. En gris discontinuo siguen las paredes que cumplen todas las reglas (son las que usa «Elegir conectores automáticamente»). Ctrl+clic hace los arreglos: unir los trozos rectos de una pared, sean del largo que sean, o quitar un especial (con confirmación). Si no se pueden unir, la barra de abajo dice por qué (otra línea llega a ese punto, el trozo siguiente es de otro sector, hace esquina o tiene un especial). Alt+clic abre un conector de 128 en una pared de 160 unidades o más. Los especiales se describen en castellano (por ejemplo, «Exit_Normal: salida del nivel»).

Conectores en el mapa: dentro de un prefab, las paredes que pueden ser conector se ven en gris discontinuo, los conectores abiertos en cian y las puertas en naranja. Un clic en una pared la cambia: pared → abierto → puerta → pared. Al pasar el ratón se resalta y dice a qué % del suelo lleva. El clic solo cambia conectores con el selector de marcas en «sin marca»; con una marca elegida, el doble clic la coloca. Ya no hay lista de líneas en el editor. Al pasar el ratón por una pared que no puede ser conector, la etiqueta dice por qué (línea interior, longitud fuera de 64-512, poca altura libre, especial, foso mortal delante o una línea a menos de 32 unidades por fuera).

Paredes partidas: si una pared recta del borde está partida en trozos (uno de menos de 64 unidades no puede ser conector), al pasar el ratón por un trozo la etiqueta ofrece unirla con los trozos rectos contiguos. Un clic los une en una sola línea del prefab (el mapa original no cambia) y la marca como conector. Solo se unen trozos del borde exterior, del mismo sector, en línea recta, sin especiales y con esquinas que no comparte ninguna otra línea; la pared unida debe medir de 64 a 512 unidades y cumplir el resto de reglas. Los números de línea del prefab cambian al unir. No hay deshacer: si no te convence, quita el prefab y vuelve a añadirlo.

Paredes largas: en una pared de más de 512 unidades, un clic abre en ese punto un conector de 128 unidades (la pared se parte en el prefab; el mapa original no cambia).

Quitar un especial: en una pared con un especial que, sin él, podría ser conector (por ejemplo un interruptor), la etiqueta lo ofrece; el clic pide confirmación diciendo qué especial es (y si es la salida de la sala) y lo quita. Nunca se ofrece en los especiales que construyen el mapa (3D floors, transferencias, pendientes, horizontes, 3D midtex) ni en las líneas de los sectores de control.

Avisos que no bloquean: un conector con techo bajo (menos de 72; menos de 56, el jugador se agacha) o delante de un foso mortal sin pasarela se puede marcar; la etiqueta y el validador lo avisan.

Elegir conectores automáticamente (botón del editor): marca un momento todos los bordes que pueden ser conector, pregunta al validador integrado cuáles se alcanzan entre sí y cuánto suelo alcanza cada uno, y se queda con el mejor grupo (más suelo; a igualdad, más conectores). Cada línea de la lista muestra el % del suelo al que lleva. Si el mejor grupo llega a menos del 20 %, avisa: los bordes cortados dan a franjas finas (hiedra, marcos) o a zonas cerradas por líneas infranqueables o por puertas que abría un ACS; añade los sectores que faltan o recorta por otro sitio. La línea morada discontinua marca dónde termina la zona que se puede recorrer.

Conectores aislados: al recortar, cada borde cortado que cumple las reglas básicas se marca como conector. Hasta el 2026-12-04, si desde unos conectores no se llegaba a otros, el validador rechazaba la pieza («Unreachable») y el botón «Desmarcar conectores aislados» dejaba el grupo más grande. Desde entonces son grupos de conectores con el aviso ConnectorGroups (véase arriba), y el botón ya no aparece. Si no quieres un grupo, desmárcalo a mano en la lista de líneas del editor (hasta que diga «pared»).

ACS y polyobjects: la validación básica dice qué líneas y cosas llevan un especial no admitido (portal, FraggleScript) o una puerta con llave, y las marca en rojo en el mapa aunque el validador no esté conectado. Desde el 2026-12-07, los polyobjects se admiten, y las líneas que arrancan scripts también si la pieza tiene los suyos; en una pieza sin scripts, esas líneas se marcan y el botón «Quitar ACS y cosas no admitidas» quita sus especiales (lo que hacía el script ya no ocurrirá) y las marcas de cámara.

Pendientes (Plane_Align): al recortar, la pendiente se convierte en un plano explícito con el mismo cálculo que hace el motor al cargar el mapa, así que se conserva aunque el sector de referencia quede fuera.

3D floors y transferencias:
- Al seleccionar un sector, la herramienta se lleva los sectores de control de las líneas Sector_Set3dFloor (160), Transfer_Heights (209), transferencias de luz (210, 211) y ExtraFloor_LightOnly (50) que apuntan a él. Conservan su especial y van con vértices propios en una fila 256 unidades por debajo de la pieza; UZBloom los lleva bajo el mapa final.
- Si un sector de control tiene la pendiente hecha con alturas de vértice o Plane_Align, moverlo la cambia: la herramienta avisa.

Exportación:
- Los bordes cortados se escriben como líneas de una cara sin "sideback = -1".
- Un conector candidato necesita libre de líneas la franja de 32 unidades por fuera.
- La validación rechaza puertas con llave (las pone UZBloom), referencias a sectores fuera del prefab y, desde el 2026-12-07, scripts que la pieza no tiene y polyobjects incompletos.
- Al abrir un WAD de prefabs exportado, la herramienta ofrece cargarlo en la colección: conserva los nombres y los nuevos siguen la numeración (renumerar cambiaría los mapas generados y anularía las partidas guardadas).

Comprobado con 37 extracciones de 3D floors reales de los mapas de BlooM y en Chrome (vista 3D, WASD, ratón, validador), sin errores de consola.
