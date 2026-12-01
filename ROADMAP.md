# Hoja de ruta y puertas de aceptación

## Estado de autorización

La FASE 1.1 incorpora el proveedor en memoria y fue validada por el usuario. Las fases 1.2.0–1.2.4 añadieron gramáticas, niveles multisector, verticalidad, detalle y patios. La FASE 1.2.4a consolidó los contratos de geometría, metadatos, determinismo y planificación. La FASE 1.2.4b incorpora el Director y valida un primer recorrido con objetivo, salida y atajo. La FASE 1.2.5 añade la validación de estados de progresión y sus mecanismos nativos.

Invariantes de todas las fases: UZDoom como base C++; selección original de IWAD y carga de mods; BlooM/BlooM Eternal como mods PK3 dependientes de IWAD; generación posible sin BlooM; catálogo final con prioridades/reemplazos; recursos comerciales fuera de Git; RNG separado; comportamiento tradicional intacto. El cooperativo procedural es objetivo fundamental aunque su habilitación llegue después del prototipo individual.

## Fases iniciales

| Fase | Resultado y aceptación | Estado documentado |
|---|---|---|
| 0 — Entorno | Compilación separada del motor original, ejecutable x64 y recursos verificados; registrar herramientas y logs | Realizada en la sesión previa; referencia conservada |
| 0.1 — Runtime | Runtime separado, DLL, bancos, lanzadores y pruebas reales con recursos locales; registrar alcance y errores | Doom II y BlooM probados; el usuario confirma juego de BlooM. La ampliación a todos los IWAD locales queda pendiente |
| 0.2 — Auditoría | Rutas/símbolos comprobados, riesgos y arquitectura incremental sin tocar código | Realizada; estrategia general aprobada |
| 0.3 — Contratos | Diez documentos coherentes, comparación de commits, exclusión de `wads/`, referencia binaria y decisiones abiertas | Documentación preparada; revisión del responsable pendiente |

## Implementación propuesta

| Fase propuesta | Alcance | Criterios de aceptación antes de avanzar |
|---|---|---|
| 1.0 — Habitación UDMF (autorizada) | Módulo C++ y pruebas independientes; integración `-procedural -seed` en UZDoom; exportación WAD; perfil Doom II | Carga real, renderizado, colisiones, inicio y salida al destino configurado; hash repetible; abre en UDB; sin BlooM obligatorio; rechazo de recursos ausentes; regresión tradicional |
| 1.1 — Proveedor en memoria (autorizada) | Identidad, vida de buffers, resolución en `P_CheckMapData`, segunda habitación y exportación explícita | Igual artefacto en disco/memoria, consultas sin regeneración, limpieza, transición en la misma partida y regresión tradicional |
| 1.2.0 — Regla raíz nativa | ROOT_L1, rejilla, contorno y giro por semilla en C++ | UDMF cóncavo reproducible cargado en memoria, prototipo rectangular y regresión clásica |
| 1.2.1 — Gramática arquitectónica | Crecimiento incremental, siete familias y candidatos a conexión | 256 semillas, variedad normalizada, rechazo atómico de solapamientos y contornos inválidos, carga en memoria y regresiones |
| 1.2.2 — Niveles multisector | Grafo, colocación, portales, pasillos y validación física | 256 semillas por tamaño, rutas y ciclos, carga en memoria, transiciones, exportación y regresiones |
| 1.2.3 — Verticalidad | Cotas por grafo, escaleras y plataformas nativas, compactación de paredes | 256 semillas por tamaño y perfil, ascenso y descenso físicos, rutas reversibles, exportación y hashes anteriores |
| 1.2.4 — Detalle y exteriores | Reglas geométricas, luz por función, texturas de Doom II, ventanas y patios con cielo | 256 semillas por perfil, rutas conservadas, presupuestos, pruebas físicas, exportación y regresiones |
| 1.2.4a — Consolidación | Barrido geométrico, altura libre final, descriptor común, perfil del juego, receta v2 y planes explícitos | Réplicas de la auditoría, CI sin IWAD, compilación completa y regresiones de los prototipos y del modo clásico |
| 1.2.4b — Level Design Director | Gramáticas de diseño, roles, validación de intención y selección ponderada de candidatos | Objetivo alcanzable, salida visible y bloqueada, atajo medible, retorno al hub y regresiones |
| 1.2.5 — Progresión y transformación | Objetivos, llaves, puertas, barreras, secretos y estados de navegación | Compilación Windows x64, CTest y corpus de 2.304 mapas. Evidencia de motor en [TESTING.md](TESTING.md) |
| 1.2.6 — Combat Director | Plan de encuentros, población nativa, dificultad y economía de recursos | Modo `combat` con perfil experimental Doom II. Validación en [TESTING.md](TESTING.md) |
| 1.2.7 — Portado arquitectónico de Obsidian | Gramáticas y crecimiento global, áreas y CSG, exteriores y cuevas, prefabs y temas, comparación visual | En curso. Modo `obsidian-native` con gramática local, áreas interiores, contornos diagonales y autómata de cuevas. El grower global, CSG, prefabs y temas quedan pendientes |
| 1.2.8 — Grower global | Ocupación compartida, brotes, organización del mapa y enlaces que preservan progresión | Modo `obsidian-global` integrado. Pendiente el portado de los enlaces y pasillos originales basados en chunks y sus dependencias de prefabs y brushes |
| 1.2.9 — Port nativo íntegro de Obsidian v20 | Todo el Lua y el C++ de v20 que intervienen en un mapa de Doom II/Boom, portados a C++ sin Lua. Datos de v20 incrustados. Generación en memoria con `-obsidian-v20` | En curso. Paridad por repetición contra ejecuciones de v20: 47/47 en `validate_obsidian_v20.sh` (incluye TITLEPIC, INTERPIC y cielo byte a byte), con `Release` y `RelWithDebInfo`. Cubre partidas de varios niveles, río, tema psicodélico y tamaño progresivo. Generación nativa e integración en el motor verificadas con capturas. Corpus de 4.096 semillas: 4.096 mapas generados sin fallos y de forma determinista (2026-12-01). Las campañas de más de dos mapas en el motor corresponden a la fase 5 |
| 1.3 — UZBloom: PROCINFO y partida procedural desde el menú (autorizada 2026-12-01) | Renombrado del motor a UZBloom; lump `PROCINFO` por IWAD en `uzbloom.pk3` y sustituible por un mod; elección Procedural/Clásico en *New Game*; semilla aleatoria o fija; generación mapa a mapa en episodios con progresión; hub manual, jefe por episodio y estado para ZScript; guardado y carga; recursos de Obsidian dentro de `uzbloom.pk3` | Implementada y verificada con Doom II (2026-12-01): menú, episodio con transición, guardado y carga en otro proceso, hub de muestra con jefe y cierre de portal, vuelta al juego clásico con texturas restauradas; paridad v20 47/47. Otros juegos después. Detalle en [TESTING.md](TESTING.md) |
| 1.4 — UZBloom Advanced Level Design Director (autorizada 2026-12-01) | Perfil avanzado sobre el port de v20 sin sustituir su arquitectura: circularidad intencionada, principios de Romero, anticipación y landmarks, transformaciones y ritmo; perfil clásico como referencia inalterada; selección en `PROCINFO`; solo `DOOM2.WAD`. Subfases 1.4.0–1.4.5 | **Implementada; perfil avanzado opcional y sin reintentos por decisión del responsable (2026-12-02).** Evaluación del responsable: mapas terminables y combate correcto, pero la circularidad no se percibe; la carga con reintentos era inadmisible. Pendiente de decidir si la circularidad se lleva al Grower en una fase futura. Antes de la decisión: 1.4.0 análisis e integración; 1.4.1 circularidad (puentes, bucles, bucles con escalones, bucles con llave, atajos con interruptor, caídas, ventanas; 12 patrones combinables con comprobación y 3 reintentos deterministas); 1.4.2 reglas de Romero configurables (contraste espacial y lumínico, exteriores, secretos con pista, reutilización); 1.4.3 landmarks con monumentos de prefabs de v20 y anticipación verificada con rayos sobre el mapa final; 1.4.4 ritmo por roles de habitación, recompensas, encuentros al regresar y en la arena; 1.4.5 evaluación (restricciones obligatorias y criterios ponderados con evidencias) y corpus comparativo de 18 mapas por perfil. Clásico idéntico a v20 (47/47). Partidas completas sin trucos: pendientes del responsable. Detalle en [PROCEDURAL_SPEC.md](PROCEDURAL_SPEC.md) y [TESTING.md](TESTING.md) |
| 3 — Catálogo y perfiles | Contenido efectivo y configuración declarativa mínima aprobada | IWAD sin mods y al menos dos conjuntos de contenido distintos; reemplazos correctos; diagnósticos de clases/materiales ausentes; orden reproducible |
| 4 — Prefabs | Subconjunto UDMF, conectores, rotaciones limitadas, remapeo y reconstrucción BSP | Sin IDs colisionados ni costuras inválidas; accesibilidad y referencias verificadas; rechazo explícito de funciones no soportadas |
| 5 — Campañas y persistencia | Varios mapas, nodos manuales, retorno a hub, receta y artefactos persistentes | Transición ida/vuelta; inventario y eventos correctos; cargar tras reiniciar proceso; contenido/versiones incompatibles rechazados; presupuesto de caché definido |
| 6 — Cooperativo procedural y demos | Negociación, autoridad, hashes y barrera de carga | Dos o más procesos; mapas/actores equivalentes, ausencia de desync, rechazo de contenido distinto, reintentos/errores controlados; reproducción de demos conforme a política aprobada |
| 7 — Funciones avanzadas y Eternal | Mayor variedad de geometría y campañas; contenido de Eternal externo | Pruebas por característica; campaña de Eternal expresable sin clases/reglas propias en el núcleo; modo tradicional conserva regresión |

No introducir parsers de los ocho nombres propuestos antes de aprobar su gramática y responsabilidades. La fase 1 puede usar datos de entrada tipados de un perfil de prueba sin fijar ese formato público.

## Pruebas transversales

- Cada fase debe demostrar una ejecución con IWAD sin BlooM y, cuando corresponda, con mods y reemplazos.
- Semillas, versiones y manifiestos se registran desde el primer prototipo.
- Diseñar serialización e identidad antes de añadir campañas; diseñar determinismo para red desde el inicio, aunque aún no se permita jugar procedural en red.
- Mantener `build-phase0-x64/` como referencia; futuras compilaciones usan otra carpeta y se comparan con ella.
- No declarar validada una fase solo porque compila o porque `-norun` no da errores.

Las decisiones que bloquean cada paso están en [KNOWN_ISSUES.md](KNOWN_ISSUES.md). Detalle de la primera prueba de concepto en [PROCEDURAL_SPEC.md](PROCEDURAL_SPEC.md).
