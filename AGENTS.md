# UZBloom: instrucciones de trabajo

## Alcance y estado

Este repositorio es UZBloom (antes BlooM Engine), un fork de UZDoom. La FASE 1.2.9 portó a C++ Obsidian v20 (`Obsidian-v20-20250522`, commit `cdb1b64d`), sin Lua ni otros lenguajes en el motor. La FASE 1.3 (2026-12-01) renombró el motor a UZBloom y añadió el lump `PROCINFO` por IWAD en `uzbloom.pk3` sustituible por un mod, la elección Procedural/Clásico en *New Game*, semilla aleatoria, generación mapa a mapa, hub y guardado; solo Doom II. La fase autorizada es la FASE 1.4 (2026-12-01): UZBloom Advanced Level Design Director, un perfil avanzado sobre el port de Obsidian v20 (circularidad, principios de Romero, anticipación, landmarks, transformaciones y ritmo) que conserva el perfil clásico como referencia inalterada; solo `DOOM2.WAD`. La fase autorizada es la FASE 1.5 (2026-12-02): ensamblador de prefabs UDMF para BlooM Eternal (generador `prefabs` elegido en `PROCINFO`), con zonas de material, decoración en huecos y overlays de pared; v20 queda intacto para el modo vanilla; las salas no usan ACS propio. El contrato de los prefabs está en [PREFAB_SPEC.md](PREFAB_SPEC.md). Se conservan el modelo intermedio propio, el proveedor en memoria y el cargador original.

La FASE 1.6 (2026-12-03), autorizada por el responsable: scripts ACS en la partida procedural, en dos partes: (1) eventos aleatorios, scripts con nombre de una biblioteca ACS que `PROCINFO` declara y el ensamblador dispara en las salas; (2) scripts propios de cada pieza, compilados con ACC como biblioteca con números relativos que el ensamblador asigna en cada copia. Esto sustituye, para la 1.6, la regla de la 1.5 de que las salas no usan ACS propio. Se autorizó instalar ACC 1.60 (oficial de ZDoom) en `build-phase16/acc`, fuera de Git.

Obtener autorización explícita antes de avanzar a una fase posterior a la 1.6. Una fase propuesta en [ROADMAP.md](ROADMAP.md) no concede esa autorización. No cambiar de rama, realizar commits, pushes ni instalar programas sin autorización. No delegar a otros agentes salvo petición explícita del usuario o instrucciones aplicables.

## Modelo de recursos obligatorio

- BlooM original (`bloom.pk3`) es un mod que requiere un IWAD compatible de Doom; no es un IWAD ni un juego autónomo.
- BlooM Eternal se distribuirá inicialmente como mod PK3 y también requerirá un IWAD compatible. La compatibilidad concreta de sus futuras versiones se debe declarar y probar.
- Mantener la selección, validación y carga de IWAD y PWAD/PK3 de UZDoom. No sustituir un IWAD ausente por el PK3 del mod ni deducir el rol solo de la extensión.
- Construir el catálogo procedural desde el conjunto final de recursos cargados, respetando orden, prioridades, clases y reemplazos. Tener un archivo en `wads/` no equivale a cargarlo.
- El modo procedural debe poder funcionar con un IWAD y los recursos propios del motor, sin BlooM ni otro mod obligatorio. Otros mods podrán proporcionar perfiles y recursos.
- No introducir nombres de actores, materiales o reglas de BlooM en el núcleo universal.
- `wads/` es una biblioteca local excluida mediante `/wads`; no versionar ni distribuir sus recursos comerciales. No usar `git add -f` para eludir esta exclusión.

## Reglas técnicas

- Con procedural desactivado, conservar el comportamiento original, el multijugador y los formatos tradicionales de UZDoom. La base no es Zandronum.
- Separar RNG procedural y RNG de simulación; definir determinismo por semilla, versión y recursos, no por semilla solamente.
- No modificar geometría del nivel activo para construir mapas. Validar el modelo independiente antes de entregarlo al cargador.
- Reutilizar UDMF, BSP, blockmap, creación de actores, eventos y transiciones originales.
- Mantener la compilación de referencia en `build-phase0-x64/`. Las futuras compilaciones modificadas tendrán otra carpeta.
- No sobrescribir datos o cambios del usuario. Revisar el estado Git antes y después del trabajo.
- No afirmar que existe una API o que una prueba pasó sin verificarlo. Registrar comando, versión, resultado y límites de cada comprobación.
- La compatibilidad tradicional del motor no implica que cualquier mod de campaña fija admita mapas procedurales sin adaptación.

## Documentación de referencia

| Documento | Autoridad temática |
|---|---|
| [PROJECT_VISION.md](PROJECT_VISION.md) | Identidad, alcance universal y caso BlooM Eternal |
| [ARCHITECTURE.md](ARCHITECTURE.md) | Código existente y diseño de integración |
| [PROCEDURAL_SPEC.md](PROCEDURAL_SPEC.md) | Contratos iniciales y prueba de concepto |
| [LUMP_SPEC.md](LUMP_SPEC.md) | Responsabilidades propuestas para configuración |
| [PREFAB_SPEC.md](PREFAB_SPEC.md) | Formato y convenciones de los prefabs UDMF |
| [COMPATIBILITY.md](COMPATIBILITY.md) | Invariantes de recursos, mods, guardados y red |
| [ROADMAP.md](ROADMAP.md) | Fases y criterios de aceptación |
| [TESTING.md](TESTING.md) | Evidencias, comandos y plan de validación |
| [KNOWN_ISSUES.md](KNOWN_ISSUES.md) | Riesgos, límites y decisiones pendientes |
| [DEVLOG.md](DEVLOG.md) | Historial factual de decisiones y verificaciones |

Usar los estados **existente/verificado**, **objetivo aprobado**, **propuesto** y **pendiente**. Mantener las actualizaciones coherentes entre documentos. Redactar en castellano y conservar los símbolos técnicos en inglés. Estas instrucciones no sustituyen las autorizaciones o restricciones explícitas del usuario.
