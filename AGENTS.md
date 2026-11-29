# BlooM Engine: instrucciones de trabajo

## Alcance y estado

Este repositorio es un fork de UZDoom. La estrategia aprobada es desarrollar generación procedural nativa en C++ mediante un modelo intermedio propio, salida UDMF y reutilización del cargador original. El usuario ha autorizado la FASE 1.0: habitación UDMF generada en C++, exportación WAD, activación experimental `-procedural -seed`, compilación separada y pruebas. La autorización sustituye la restricción documental de FASE 0.3 únicamente para este prototipo. No autoriza campañas, proveedor en memoria ni parsers de lumps procedurales.

Continuar autónomamente dentro de la FASE 1.0 autorizada. Obtener autorización explícita antes de avanzar a la siguiente fase. Una fase propuesta en [ROADMAP.md](ROADMAP.md) no concede esa autorización. No cambiar de rama, realizar commits, pushes ni instalar programas sin autorización. No delegar a otros agentes salvo petición explícita del usuario o instrucciones aplicables.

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
| [COMPATIBILITY.md](COMPATIBILITY.md) | Invariantes de recursos, mods, guardados y red |
| [ROADMAP.md](ROADMAP.md) | Fases y criterios de aceptación |
| [TESTING.md](TESTING.md) | Evidencias, comandos y plan de validación |
| [KNOWN_ISSUES.md](KNOWN_ISSUES.md) | Riesgos, límites y decisiones pendientes |
| [DEVLOG.md](DEVLOG.md) | Historial factual de decisiones y verificaciones |

Usar los estados **existente/verificado**, **objetivo aprobado**, **propuesto** y **pendiente**. Mantener las actualizaciones coherentes entre documentos. Redactar en castellano y conservar los símbolos técnicos en inglés. Estas instrucciones no sustituyen las autorizaciones o restricciones explícitas del usuario.
