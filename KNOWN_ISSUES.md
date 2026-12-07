# Riesgos, limitaciones y decisiones pendientes

## Interpretación

Los riesgos de diseño se registran aparte de los fallos reproducidos. «Verificado» indica lectura de código o ejecución con evidencia. La autorización actual cubre la FASE 1.2.9.

BlooM original y BlooM Eternal son mods PK3 que requieren un IWAD compatible. Esta dependencia de contenido no debe trasladarse al núcleo de UZBloom. El futuro catálogo usará los recursos finales cargados y respetará reemplazos. La habitación básica con Doom II sin BlooM está implementada; el catálogo general no.

## Observaciones verificadas

| ID | Observación | Tratamiento y alcance |
|---|---|---|
| K01 | Primera configuración CMake aislada no identificó compiladores; fuera del aislamiento funcionó | No registrar MSVC como ausente ni instalarlo de nuevo por ese síntoma |
| K02 | Primer build paralelo avisó de `gitinfo.h` ausente en pasos PK3 | Segunda pasada incremental exitosa; no se reparó el grafo CMake original |
| K03 | Advertencias de compilación de dependencias sobre codificación, pragmas, conversiones y recursos | No corregidas; ausencia en build incremental no equivale a corregir fuentes |
| K04 | Runtime inicial omitió bancos musicales y falló el patch set de FluidSynth | Se copiaron `soundfonts` y `fm_banks`; desapareció el aviso en la prueba posterior |
| K05 | `+logfile` con ruta completa no creó el log esperado | Usar nombre simple; comportamiento confirmado en `execLogfile` |
| K06 | BlooM emitió `Key already bound to "bumplight"` | Aviso no fatal observado; no se modificó el mod ni se auditó el mapa completo de controles |
| K07 | La FASE 1.2.4a verificó el arranque de los IWAD locales y Deathkings sobre Hexen | La prueba automatizada registra carga y posición inicial. El inventario y sus resultados figuran en TESTING.md |
| K08 | Captura automática fallida en Doom II; posteriormente hubo captura de BlooM MAP01; Escape detuvo control visual | Mantener separado lo visto, lo registrado y lo confirmado por el usuario |

- FASE 1.4 (director avanzado): la circularidad depende de que las habitaciones de v20 se toquen o queden a 1–2 seeds; los mapas pequeños del principio de un episodio a veces no tienen ningún par válido y solo reciben las reglas de diseño (luz, techos, ritmo, landmark, secretos). Los patrones se comprueban y se reintentan (3 intentos), pero pueden no construirse con las alturas reales; el informe lo dice. No se crean pasillos nuevos de más de 2 seeds: el director extiende suelo de habitaciones existentes porque un pasillo nuevo sería un tipo de habitación que la división en quests de v20 no prevé.
- El modelo de navegación (`v20_director_nav.h`) no simula el movimiento real (radio del jugador, empujes, saltos sobre huecos), aproxima pendientes y suelos 3D sólidos como rangos de altura, y no modela suelos 3D no sólidos, agua profunda (`Transfer_Heights`) ni ACS. En algunos mapas de v20, de ambos perfiles, no demuestra la progresión hasta la salida: el informe dice «not proven by the model» y esos mapas requieren comprobación en el juego. La ruta original de un bucle se marca «no modelada» cuando el modelo no alcanza sus dos lados sin la puerta nueva; el paso por la puerta sí se exige siempre.
- La coherencia constructiva se mide (cambios de textura de suelo sin cambio de altura), pero el director no corrige texturas: v20 ya acompaña los cambios de material con cambios de altura o prefabs de marco, y el director no introduce materiales nuevos. La alineación de texturas depende del backend CSG de v20.
- FASE 1.4, evaluación del responsable (2026-12-02): la circularidad del perfil avanzado **no se percibe jugando** (1–3 cierres por mapa, casi siempre pequeños, porque las salas de v20 rara vez se tocan). Con reintentos, la carga era inadmisible (hasta un minuto). En el juego se genera un solo intento y alrededor de la mitad de los mapas avanzados no cumple alguna comprobación obligatoria del evaluador (sobre todo el patrón); se entregan igualmente con el informe. Mejorar la percepción de la circularidad exigiría intervenir antes, en el Grower de v20. **Decisión del responsable (2026-12-06):** se aplaza hasta que el proyecto esté casi terminado.
- El jugador automático (`proc_autoplay.cpp`) juega con los controles reales, pero no terminó ningún mapa en las pruebas: se atasca en tramos concretos. No sirve como prueba de que un mapa sea completable.
- Los landmarks del perfil avanzado no superaron, en la prueba masiva, la visibilidad de la habitación mayor del clásico; el cambio posterior (el landmark principal es la habitación mayor, con grandes ventanas) no se ha medido a escala.
- FASE 1.5, ensamblador de prefabs:
  - **Modelo de progresión:** no representa los escalones finos de menos de 32 unidades (el motor deja al jugador sobre el suelo más alto), los suelos falsos de `Transfer_Heights`, los 3D floors que se mueven ni los actores sólidos que estorban el paso (decoración de un mod). Trata un sector movido por un especial como transitable a cualquier altura, igual que el verificador de 1.4.
  - **Transformaciones:** sin espejo. La alineación de los flats al girar y trasladar se dedujo de `hw_flats.cpp` (renderizador por hardware) y se comprobó numéricamente; con el renderizador por software no está comprobada.
  - **Decoración:** las islas de geometría solo van en huecos de suelo, con el techo del sector anfitrión; en huecos de pared y techo solo grupos de actores.
  - **Prefabs por referencia** (geometría extraída en tiempo de ejecución del IWAD cargado): pendientes.
  - **Material de prueba de BlooM:** las salas recortadas automáticamente con `cut_prefabs.py` no representan la calidad de los prefabs de Prefab Forge (conectores diagonales, salas grandes, fosos). Sirven para probar el ensamblador con UDMF real y no se distribuyen.
  - **Validaciones humanas:** pendientes la revisión en Ultimate Doom Builder y las partidas del responsable.
  - `bloom_proc_tests` (objetivo antiguo de `src/procedural/tests`) no enlaza: incluye `proc_provider.cpp`, que depende de v20 desde la fase 1.2.9. El ejecutable más reciente es del 2026-11-30. No afecta a esta fase.
- Prefab Forge 1.0, editor de scripts ACS:
  - **Licencia de ACC:** el código de ACC procede del de Raven Software, publicado en 1999 con una licencia restrictiva y nunca vuelto a publicar con licencia GPL. Por eso el compilador en WebAssembly (`uzb-acc.js`) no va dentro de `prefabforge/index.html` ni en Git. **Decisión del responsable (2026-12-06):** UZBloom no distribuye ACC; cada usuario consigue el suyo o usa el que ya tenga (por ejemplo, generándolo con `build_acc_wasm.py`).
  - **Scripts de las piezas** (FASE 1.6, parte 2, 2026-12-07): el motor los ejecuta, el validador los comprueba y Prefab Forge los compila antes de validar. Límites:
    - no se traducen las coordenadas ni los ángulos que escribe el script, y la pieza puede estar girada;
    - un TID que el script se invente y que no esté en la pieza es el mismo en todas las copias;
    - no se traducen los valores que devuelven las funciones ni los números que el script pase a funciones de otra biblioteca (el contexto es el del código que corre: dentro de una función de otro módulo no hay traducción);
    - el modelo de progresión supone que el script de una línea mueve los sectores con etiqueta de su copia; si el script abre algo distinto, o nada, el ensamblador puede dar por bueno un mapa que no se completa;
    - las llaves que compruebe el script (`CheckInventory`) no las ve el modelo de progresión;
    - las líneas de un polyobject en el vacío cuentan como parte de la pieza en las pruebas de solape por cruce de líneas, pero, según el código (sin prueba que lo reproduzca), un polyobject que quede entero dentro de otra sala sin cruzar ninguna línea no se detecta;
    - en el validador de Prefab Forge solo cuentan los últimos scripts compilados; sin ACC a mano, una pieza con scripts da `ScriptMissing`;
    - el responsable no lo ha probado todavía en una partida.
  - **Fuera de ACC:** no hay compiladores alternativos (BCC, GDCC) ni la configuración de otros lenguajes que tiene UDB (DECORATE, ZScript...).
  - **Ayuda:** la pista de argumentos solo da cuántos admite cada especial o función interna. Sus nombres solo salen si la función está definida en el propio texto.
  - **Mapa de origen exportado:** se escribe siempre en UDMF; un mapa de formato Doom o Hexen sale convertido.
  - **Sin prueba manual:** el responsable no lo ha probado y el motor no ha cargado ningún mapa exportado con «Exportar mapa».
- Prefab Forge 1.0, texturas en el mapa 2D (2026-12-04):
  - **Solo suelos y techos:** como en Ultimate Doom Builder, el mapa 2D no muestra texturas de pared.
  - **Luz simplificada:** el oscurecimiento por la luz es propio (factor 0,35 + 0,65 · luz / 255, el mismo que el color de reserva de la vista 3D); no imita la curva de luz del juego.
  - **Sin teclas:** la vista se cambia con la lista; Ultimate Doom Builder tampoco les da tecla por defecto.
  - **Sin prueba manual:** el responsable no lo ha probado.
- Prefab Forge 1.0, rejilla como TrenchBroom (2026-12-04):
  - **Aspecto aproximado:** se imita el aspecto de la rejilla 2D de TrenchBroom (líneas más marcadas cada 64 unidades, eje X rojo, eje Y verde, menos líneas al alejarse) sin haber consultado su código; colores e intensidades son propios.
  - **Teclas solo en el mapa 2D:** en la vista 3D, `1`–`4` y `0` conservan su uso y la rejilla no se dibuja sobre las superficies, a diferencia de TrenchBroom.
  - **Pegado con la rejilla oculta:** `0` solo la oculta; los puntos se siguen pegando a ella, como en TrenchBroom. No hay tecla para desactivar el pegado de forma permanente (`Mayús` lo quita mientras se arrastra o se dibuja).
  - **Sin prueba manual:** el responsable no lo ha probado.
- Prefab Forge 1.0, copiar y pegar propiedades y «Crear sector» (2026-12-04):
  - **Diferencias con Ultimate Doom Builder:** `Mayús+C`/`Mayús+V` en suelos y techos copian y pegan el desplazamiento y el giro (UDB no hace nada en ellos). El indicador de dos caras y las marcas `user_conn`/`user_cut` de las líneas no se copian (UDB copia todos los indicadores y campos propios). La ventana de `Ctrl+Mayús+V` agrupa los campos de otra manera.
  - **Relleno de paredes** (`Mayús`+botón central): cambia toda parte de pared con esa textura unida por vértices, aunque no se vea (UDB mira solo las partes visibles).
  - **«Crear sector»:** las áreas se calculan con las líneas tal como están; líneas que se cruzan sin vértice común dan áreas equivocadas. El exterior del dibujo no es un área.
  - **Sin prueba manual:** el responsable no lo ha probado. El botón central en la vista 3D necesita el ratón capturado; la prueba automática llama a la función que usa, y no pulsa el botón de verdad.
- Prefab Forge 1.0, cielo y «Guardar en el PK3» (2026-12-04):
  - **Cielo en la vista 3D:** es una aproximación. La textura (`RSKY1` o `SKY1` de los recursos) da cuatro vueltas y el horizonte se coloca fijo; no lee el cielo del `MAPINFO` ni del `PROCINFO`. Las superficies de cielo no se tiñen al elegirlas.
  - **Paredes con `Line_Horizon` en la vista 3D:** con techo y suelo de cielo se ven como cielo. Con uno solo, la otra mitad se pinta con un color sacado del nombre de la textura, no con la textura.
  - **«Guardar en el PK3»:** sustituye un solo WAD de piezas. No admite PK3 con ZIP64 (más de 4 GB o de 65535 entradas). La copia del original se hace la primera vez en cada apertura del PK3. En navegadores sin acceso a carpetas descarga el PK3 entero (370 MB en el caso de `bloom.pk3`).
  - **Sin prueba manual:** el responsable no lo ha probado. No se ha probado el selector de carpetas real de Chrome; la prueba usa el sistema de archivos privado del navegador en su lugar.
- Prefab Forge 1.0, alturas con la rueda y menú del navegador (2026-12-04):
  - **Rueda:** cada movimiento de la rueda es un paso de 8 (o de 1), sea cual sea su tamaño; un panel táctil, que manda muchos movimientos pequeños, sube o baja muy deprisa. Las cosas no se suben ni se bajan con la rueda (UDB sí lo hace).
  - **Menú del navegador:** solo sale en los campos de texto; en el resto de la página no hay forma de abrirlo con el botón derecho.
  - **Sin prueba manual:** el responsable no lo ha probado; la prueba manda los movimientos de la rueda por el protocolo de depuración de Chrome.
- Grupos de conectores y portales (2026-12-04, receta 7 del ensamblador):
  - **Condiciones:** solo hay portal entre conectores abiertos de una sola línea. Los conectores de puerta y los de varios trozos nunca son portal. Desde la receta 9 (2026-12-05) se admiten otro ancho (el menor, 48 como mínimo) y otro suelo.
  - **Siempre dentro de la pieza** (receta 10, 2026-12-05): los grupos de una pieza solo se unen entre sí. Una pieza cuyos grupos no se pueden unir (por ejemplo, un grupo con solo conectores de puerta, o sin un conector libre en el grupo por el que se entra) no se coloca nunca. Desde 2026-12-05 el validador lo avisa (`UnjoinableGroups`), también en Prefab Forge. Desde 2026-12-06 el aviso tiene en cuenta el sitio de detrás de cada conector del portal que ocupa la propia pieza; el que ocupan las demás piezas depende de cada mapa y lo mide la prueba masiva por pieza («Uso de cada pieza»). Con los prefabs del responsable, MAP02 se retira el 80 % de las veces que cabe por falta de ese sitio, y aun así llega a 383 de 896 mapas.
  - **Portales entre alturas** (receta 9): son de teletransporte alineados a los suelos (`Line_SetPortal` tipo 1, ancla 1), no interactivos. El paso se ve sin corte. El responsable probó en el juego (2026-12-05) monstruos, disparos y sonido a través de ellos y funcionan bien; no hay prueba automática.
  - **Rechazos:** con las piezas del responsable, el 0,4 % de los intentos se rechaza por trampa y se repite; el tiempo máximo de un mapa subió a 1,1 s en una de 896 semillas.
  - **Llaves:** un portal puede llevar a una zona que estaba detrás de una puerta con llave, saltándose esa puerta. El mapa sigue siendo completable (la comprobación final lo demuestra), pero la llave puede perder su papel.
  - **Sin probar:** monstruos, proyectiles y sonido a través de los portales, y el mapa automático, que muestra por separado las dos zonas unidas por un portal. El sector de detrás tiene 48 unidades de fondo; no se ha probado si un monstruo grande que llega al borde se queda atascado.
  - **Receta 7:** la misma semilla da otro mapa que con la receta 6, como en cada cambio de receta.
  - **Sin prueba manual:** el responsable no lo ha probado. Los cruces se han hecho con `warp` y avanzando, no jugando.
- Carpetas de referencia de Obsidian borradas (2026-12-05, a petición del responsable): sin `build-phase127-reference`, `build-phase128-reference` y `build-phase129-reference`, la paridad con el Obsidian original no se puede volver a comprobar sin clonar otra vez la etiqueta `Obsidian-v20-20250522` y bajar el portable. Los guiones y `obsidian_v20_tests` siguen apuntando a esas rutas. **Decisión del responsable (2026-12-06):** no se harán más comparaciones con Obsidian v20; el proyecto ya va más allá (3D floors, ACS, pendientes, alturas de vértice).
- Prefab Forge 1.0, propiedades en el panel y papeles automáticos (2026-12-05):
  - **Papel automático:** solo lo pone Prefab Forge, y nunca lo quita. Si se borra la línea de salida o el inicio de jugador, el papel se queda y hay que cambiarlo en la ficha. Al cargar una colección se cambian las piezas que lo necesitan y el proyecto queda sin guardar.
  - **`BlockedExit`:** usa un cuadrado de 32 × 32 y las líneas que bloquean; no tiene en cuenta cosas sólidas, alturas ni 3D floors, que también pueden impedir el paso. Las piezas que antes eran válidas con una salida así quedan fuera del catálogo hasta arreglarlas (MAP12 del responsable).
  - **Receta 8:** la misma semilla da otro mapa que con la receta 7.
  - **Alineado automático (`Ctrl+A`):** con alturas planas (no sigue las rampas) y sin los lados de los 3D floors; en una parte media de dos caras sin `wrapmidtex` no ajusta el vertical al alto de la textura (UDB busca la posición más cercana). Las teclas no son las de UDB (`A`), que aquí mueve la cámara. Rampas y 3D floors: aceptado así por el responsable (2026-12-06), igual que la altura libre con alturas planas en sectores inclinados.
  - **Panel:** la ventana del pegado selectivo de propiedades sigue siendo una ventana. Con el panel abierto, cambiar la selección cambia lo que muestra; un cambio a medio escribir se aplica al salir del campo.
  - **Prueba manual:** el responsable probó el alineado (`Ctrl+A` y `Ctrl+D` en paredes, suelos y techos) y lo dio por correcto (2026-12-07). El resto de este apartado (panel, papeles automáticos, `BlockedExit`) sigue sin probar.
- Las métricas de calidad son indicadores automáticos con su evidencia; no sustituyen la evaluación visual y jugable del responsable. No se han hecho partidas completas sin trucos por un jugador humano en esta fase: la herramienta comprueba la progresión con el modelo y la carga en el motor, y las partidas completas quedan para la evaluación del responsable.
- Los bucles con escalones usan el `edge_steps` de `render.lua`, que v20 nunca ejecuta; su aspecto (peldaños estrechos de hasta 64 unidades de fondo, sin marco) está pendiente de evaluación visual.
- `-procprofile` cambia el digest: una partida guardada con un perfil no se carga con el otro.

## Riesgos arquitectónicos

La FASE 1.2.7 tiene un modo `obsidian-native` experimental. Su adaptador puede conservar el contorno ortogonal de una mitad proyectada cuando el recorte afectaría a una ruta, un portal u otro sector. Las fases 1.2.7 y 1.2.8 se cerraron el 2026-12-06 (decisión del responsable), sustituidas por el port íntegro de la 1.2.9; sus modos `obsidian-native` y `obsidian-global` se conservan como experimentales y no se seguirán desarrollando. [Cobertura](OBSIDIAN_AUDIT.md) · [Comparación](TESTING.md)

FASE 1.2.9 (`-obsidian-v20`). El port nativo de Obsidian v20 reproduce v20 en estado, RNG y salida al backend. Hay cinco límites conocidos:

- v20 no es determinista entre ejecuciones con la misma semilla. Influyen el orden de tablas de LuaJIT, las direcciones de memoria en el CSG (`HandleOverlaps`, `SortBrushes`) y el planificador Oblige v2 de `factory_setup`. Por eso la paridad se valida por repetición, y en el mapa se acepta hasta un 1 % de linedefs distintas, con sectores iguales como conjunto. El port fija un orden reproducible.
- Perfil soportado: Doom II, Boom y los módulos activos del perfil de referencia. Activar módulos desactivados (`misc`, `historical_versions`, `debugger`, módulos ZDoom) o usar otros juegos y puertos requiere portar la fusión de módulos de `ob_build_setup` o incrustar sus datos.
- El cielo generado de BPR002 se registra al preparar la transición (`AddFromBuffer`, `CreateTexture`, `AddAlias`), es decir, a mitad de sesión (véase R03). Solo añade una textura nueva con nombre propio y no recarga recursos.
- Los logotipos generados (CEMENT1/2/4/5 y planos O_*) y los WAD de datos de Obsidian sustituyen texturas solo mientras dura la partida procedural; al empezar una partida clásica se restauran (FASE 1.3). Las texturas con nombres nuevos (O_*, LIFTFLAT, cielos `UZBS*`) quedan registradas, sin efecto en mapas que no las usan. El motor no usa el TITLEPIC ni el INTERPIC generados.
- Cada mapa tarda entre 2 y 15 s en generarse. En la partida de `PROCINFO` se genera en un hilo de trabajo y se muestra una pantalla de carga con la fase y una barra. Mientras el motor construye el mapa (nodos) queda en pantalla el último fotograma, «Loading procedural map: …». La barra avanza por fases; dentro de una fase su avance es estimado por tiempo. El prototipo `-obsidian-v20` no tiene pantalla de carga. [Evidencias](TESTING.md)

FASE 1.3 (`PROCINFO`, UZBloom). Límites conocidos:

- Solo Doom II (y TNT/Plutonia por el filtro `doom.id.doom2`, sin probar). Otros IWAD necesitan generador y `PROCINFO` propios.
- Generar cada mapa por separado implica que los mapas de un episodio no son los mismos que daría una única ejecución de v20 con `length = few`: cada uno usa un flujo aleatorio propio y no se construyen los anteriores. La planificación del episodio (temas, nombres, progresión) es la de v20.
- La partida procedural es de un jugador; no admite grabar demos. La semilla aleatoria no se comparte en red.
- Los textos del menú vienen de `PROCINFO`; los del `PROCINFO` del motor están en inglés y no hay entradas en `LANGUAGE`.
- La intermisión de un jugador de UZDoom solo avanza con teclas; las pruebas automáticas usan `intermission = false`.
- El texto de estado añadido a la pantalla de arranque genérica (`FGenericStartScreen::LoadingStatus`, «Loading graphics», «Init game engine»…) no se ha verificado visualmente: el arranque dura unos 2 s y Windows no muestra la ventana hasta el final.
- El logotipo, el icono y el tema del lanzador son ya los de UZBloom. Los banners del lanzador miden 500×200 (como los de UZDoom, el tamaño fija la altura de la cabecera) y se ven escalados en pantallas con más de 100 % de escala. El icono freedesktop es un SVG con una imagen PNG incrustada, no un vectorial. `credits/UZDoom Logo.txt` se conserva porque `branding/` sigue incluyendo los recursos de UZDoom.
- Cierre intermitente al arrancar con 0xC0000409 y sin salida en consola, observado también con el ejecutable de la FASE 1.2.9 (tres veces en unas 40 ejecuciones de esta fase). No se ha encontrado la causa; no está relacionado con `PROCINFO`, porque ocurre antes de cualquier salida del motor.
- El parámetro de CMake `ZDOOM_EXE_NAME` es de tipo `FILEPATH`: pasarlo como `-DZDOOM_EXE_NAME=uzbloom` lo convierte en una ruta absoluta y rompe el enlazado; hay que usar `-DZDOOM_EXE_NAME:STRING=uzbloom`. Una configuración nueva usa ya `uzbloom` por defecto.
- `README.md` empieza con una presentación de UZBloom y conserva después el texto de UZDoom. Los metadatos de Linux (`src/posix/freedesktop`, salvo el icono) y los flujos de GitHub siguen siendo los de UZDoom. Las notas de versión del lanzador muestran el historial de UZDoom con el nombre del motor sustituido.

El Combat Director usa las dimensiones del perfil Doom II y verifica dimensiones y clases cargadas durante la publicación. Las sustituciones dinámicas de actores por eventos del nivel requieren validación futura. Los costes de munición, daño y amenaza adyacente son estimaciones. La economía cubre una familia de arma y munición obligatoria, y la activación por retorno depende de que el atajo tenga un umbral libre.

Parte de los estilos de secreto de la FASE 1.2.5 comparten el mismo mecanismo nativo. La existencia de un segundo acceso depende del espacio de la rejilla. El reparto de recompensas queda pendiente. Los corpus cubren nueve perfiles y las pruebas físicas se concentran en la semilla 12345. [TESTING.md](TESTING.md)

El Director usa una rejilla ampliada y el enrutador ortogonal. Puede rechazar combinaciones de pesos, relaciones o roles que no admitan una expansión válida dentro de su presupuesto. Las vistas independientes requieren vanos rectos. El atajo se mide sobre centros de celdas y la comprobación de línea de visión usa un rayo a la altura de los ojos. La colocación de encuentros sigue pendiente. La progresión nativa usa el perfil de Doom II y comprueba las llaves y cerraduras cargadas.

La auditoría de FASE 1.2.4a reprodujo siete defectos visibles en el escritor o la altura de los portales. La regresión los cubre desde el modelo hasta el PWAD. El validador actual cubre geometría ortogonal y un volumen de suelo a techo por coordenada XY. El perfil experimental declara la envolvente del jugador de Doom II y comprueba materiales cargados. La resolución de capacidades de clases reemplazadas por otros mods queda pendiente.

Los planes explícitos usan la rejilla actual y exigen ranuras adyacentes para rutas. Una relación visual requiere un muro común seguro. Los volúmenes reservados excluyen la columna completa y el sistema puede agotar sus reintentos con una incompatibilidad. El Director todavía debe producir planes viables fuera de estas restricciones.

La exportación requiere enlaces duros dentro del directorio de salida. En caso de interrupción del proceso puede quedar un directorio `.lock` que deberá revisarse antes de repetir esa exportación.

| ID | Riesgo | Prioridad y mitigación propuesta |
|---|---|---|
| R01 | Mapas no resolubles antes de `P_CheckMapData`; nombres/`lumpnum` inválidos | Alta: proveedor de artefactos preparados con identidad estable |
| R02 | Geometría activa alterada con punteros/BSP/blockmap obsoletos | Alta: modelo intermedio por índices y cargador original |
| R03 | Añadir recursos a mitad de partida no recompila ni revalida todos los registros | Alta: fijar contenido de la sesión; no confundir `AddFromBuffer` con hot reload completo |
| R04 | Actores del catálogo no aptos para aparecer o sin DoomEdNum | Alta: perfiles explícitos, filtros originales y futura resolución acotada |
| R05 | Prefabs con tags, TIDs, argumentos o ACS que no se pueden remapear genéricamente | Alta: subconjunto admitido y contratos por característica; rechazar lo no soportado. FASE 1.5: tabla de especiales con el significado de cada argumento; el validador rechaza polyobjects, ACS, portales y especiales desconocidos. FASE 1.6, parte 2: polyobjects y scripts de la propia pieza admitidos (renumerados y traducidos por copia) |
| R06 | Semilla igual produce otro mapa tras cambiar contenido, orden o algoritmo | Alta: receta versionada, orden canónico y artefacto persistente |
| R07 | Guardados/hubs referencian geometría distinta o descartada | Alta: conservar mapa exacto antes de restaurar; no omitir checksum original |
| R08 | Clientes generan mapas/actores distintos; RNG procedural altera simulación | Alta: RNG separado, hash explícito y barrera de carga; pruebas de varios procesos |
| R09 | Mod depende de mapas concretos o orden de eventos | Alta: preservar modo tradicional y permitir adaptación externa; no prometer compatibilidad procedural automática |
| R10 | Campaña infinita acumula mapas y snapshots sin límite | Media/alta: presupuesto y política de retención antes de habilitarla |
| R11 | Perfiles/prefabs causan explosión de tiempo, memoria o tamaño de mapa | Alta: límites explícitos, cancelación y reintentos deterministas |
| R12 | Exportación o pruebas redistribuyen recursos comerciales | Alta: geometría y referencias propias; `wads/` ignorada; fixtures redistribuibles en pruebas públicas |

No se ha encontrado una API de proveedor procedural terminada: `AddAdditionalFile` está vacío y `AddFromBuffer` no completa el montaje de un mapa ni sus búsquedas. Las interfaces nuevas de PROCEDURAL_SPEC.md son propuestas.

## Decisiones que requieren revisión/aprobación

| ID | Decisión | Recomendación actual | Momento |
|---|---|---|---|
| D01 | Primera implementación | Autorizada por el usuario como FASE 1.0; no incluye FASE 1.1 | Resuelta para este alcance |
| D02 | Forma de ejecutar el POC | Integración experimental en UZDoom por petición explícita; módulo reutilizable y pruebas C++ separadas | Resuelta para este alcance |
| D03 | Publicación de configuración | Confirmar nombres, gramática, versión, ubicación y sustitución/extensión de definiciones; evaluar fusionar PROCBOSS/PROCSKILL | Antes de parsers públicos |
| D04 | RNG y determinismo numérico | SplitMix64 v1 local e enteros para el prototipo; subflujos/catálogo/versionado público pendientes | Prototipo resuelto; diseño general pendiente |
| D05 | Actores sin número de editor | Limitar POC a números existentes; diseñar resolución por clase sin colisiones globales después | Antes del catálogo público |
| D06 | Persistencia y campañas infinitas | Conservar receta y artefacto exacto; definir retención, compatibilidad y migraciones | Antes de campañas persistentes |
| D07 | Cooperativo procedural | Anfitrión determina receta/artefacto; decidir generación verificada, transferencia o ambas; negociar capacidades | Antes de habilitar red procedural |
| D08 | Subconjunto inicial de prefabs | Estáticos, conectores explícitos, rotaciones limitadas y especiales enumerados; excluir inicialmente ACS opaco y portales complejos | Resuelta en FASE 1.5 ([PREFAB_SPEC.md](PREFAB_SPEC.md)); el responsable decidió además salas sin ACS propio, regla que la FASE 1.6 (parte 2) sustituyó por scripts propios de cada pieza |
| D09 | Ubicación del jefe de cada episodio de Eternal | Sin decisión: séptimo mapa o mapa adicional | Diseño de contenido; no bloquea habitación |
| D10 | Distribución de contenido de Eternal | PK3 dependiente de IWAD; decidir cómo reutiliza los recursos de BlooM original sin convertirlos en dependencia del motor | Antes de distribuir contenido |

Todas las decisiones son revisables. No resolver D09 mediante un total de mapas supuesto, ni D10 suponiendo que Eternal es autónomo. No modificar fuentes o recursos para cerrar estos puntos durante FASE 0.3.
