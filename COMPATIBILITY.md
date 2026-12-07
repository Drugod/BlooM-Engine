# Compatibilidad y límites

## Contrato de recursos base

BlooM original (`bloom.pk3`) es un mod, no un IWAD ni una distribución autónoma. BlooM Eternal seguirá inicialmente el modelo de mod PK3 que requiere un IWAD compatible. Se conserva el selector de IWAD, su validación y el sistema de carga de PWAD/PK3 de UZDoom. No tratar la extensión de un archivo como prueba suficiente de su función.

El motor debe poder generar mapas utilizando un IWAD y sus recursos de motor sin cargar BlooM. Otros mods podrán declarar perfiles y recursos propios. Un conjunto de archivos presente en `wads/` no debe cargarse automáticamente: únicamente participa en el catálogo lo que UZDoom haya cargado para esa partida.

Respetar orden de carga, prioridades, filtros, nombres efectivos y reemplazos. Las dependencias de un perfil se verifican contra ese estado final. No modificar las clases, números de editor ni texturas de un mod para hacerlo encajar silenciosamente.

`wads/` permanece excluida de Git por `/wads`. No incluir recursos comerciales en fuentes, pruebas, artefactos distribuidos o exportaciones de mapas. Las pruebas reutilizan rutas locales; los mapas generados referencian activos, no los redistribuyen.

## Comportamiento tradicional protegido

Con procedural desactivado, preservar selección/carga de juegos y mods, WAD binario y UDMF, ZScript, DECORATE, ACS, MAPINFO, DeHackEd, reemplazos, eventos, colisiones, movimiento, daño, inventario, partidas, demos y multijugador original. No usar Zandronum como base.

Los puntos de extensión futuros deberán ser acotados y optativos. No alterar el significado de propiedades existentes, las prioridades de recursos o el orden de eventos para simplificar el generador. Una nueva funcionalidad no justifica regenerar los nodos de todos los mapas tradicionales: algunos dependen de su partición original.

## Aparición y scripting

Conservar el recorrido de `FLevelLocals::SpawnMapThing`, `PClassActor::GetReplacement`, `ShouldSpawn`, `BeginPlay`, `WorldThingSpawned`, `WorldLoaded` y `WorldUnloaded`. Respetar dificultad, modo cooperativo/deathmatch y clase de jugador. No sustituir entidades de mapa por spawns posteriores si eso cambia filtros, TIDs, scripts o el orden observable.

Catalogar por herencia/flags es una ayuda, no autorización para insertar cualquier actor. Los perfiles deberán excluir auxiliares y declarar dependencias. Mods que asumen nombres de mapas, tags o campañas fijas pueden requerir adaptación externa aunque sigan funcionando correctamente en modo tradicional.

FASE 1.5 (existente):
- Los mapas del ensamblador de prefabs son UDMF (`namespace = "zdoom"`) cargados por el cargador original; sus cosas pasan por el recorrido normal de aparición, así que los reemplazos del mod (por ejemplo, los selectores de monstruos de BlooM sobre los números de Doom) se aplican igual que en un mapa hecho a mano.
- Las bibliotecas ACS globales del mod (`LOADACS`) se ejecutan en esos mapas. Desde la FASE 1.6, parte 2 (2026-12-07), una pieza puede llevar sus propios scripts: cada copia es un módulo ACS más del mapa, cargado tras el `BEHAVIOR` del mapa y antes de las bibliotecas, con nombre `UZBPnnnn` ([PREFAB_SPEC.md](PREFAB_SPEC.md) §6b). La partida guardada comprueba el número, el nombre y el tamaño de los módulos, y la misma semilla los reconstruye iguales.
- La traducción de números de las copias solo actúa mientras corre código de una copia; con el modo procedural desactivado no hay copias y las búsquedas de etiquetas, ID de línea, TID y polyobjects del motor no cambian (comprobado: `puke 20000` en MAP01 de Doom II con la muestra cargada da «Unknown script 20000»).
- `uzbloom.pk3` registra los números de editor 32740–32742 (`UZBPrefabInfo`, `UZBPrefabSlot`, `UZBPrefabSpot`) para Ultimate Doom Builder. En un mapa normal esas cosas desaparecen al aparecer. Un mod que use los mismos números para sus actores los sustituye con su propio MAPINFO, y entonces no debe usarlos como marcas de prefab.
- Con `generator = "obsidian-v20"` (el `PROCINFO` del motor) nada cambia: el generador v20 y su paridad no se tocan.

FASE 1.6 (existente, parte 1):
- `uzbloom.pk3` registra el número 32743 (`UZBEventTrigger`): un `SecActEnter` que ejecuta su especial una sola vez. Solo lo coloca el ensamblador.
- En los juegos de Doom (`filter/game-doomchex`), `uzbloom.pk3` carga con `LOADACS` la biblioteca `uzbevents` (fuente en `src/procedural/acs/uzbevents.acs`, compilada con ACC 1.60). Solo tiene scripts con nombre, sin `OPEN` ni `ENTER`: en un mapa clásico no se ejecuta nada. Comprobado: MAP01 de Doom II y BLM01 de BlooM cargan igual.
- Los eventos crean monstruos con los nombres de clase de Doom; los reemplazos del mod (`replaces`) se aplican, así que BlooM recibe los suyos.

## Guardados y hubs

El mapa exacto debe estar disponible antes de restaurar un guardado. `FLevelLocals::Serialize` comprueba checksum y tamaños de arrays; no omitir esas comprobaciones. Preservar `SnapshotLevel`, `UnSnapshotLevel`, traslado de jugadores/inventarios y scripts de retorno.

Propuesta: guardar receta y artefacto canónico o una referencia persistente verificable. Un cambio de generador, perfil o contenido puede invalidar una regeneración por semilla. Si no existe una migración segura, explicar la incompatibilidad y rechazar la carga, sin continuar con geometría aproximada.

## Multijugador y demos

Preservar el cooperativo tradicional. El cooperativo procedural es objetivo fundamental pero todavía no implementado. No habilitarlo en el prototipo sin negociación de versión/capacidades, receta, hash de mapa, contenido y barrera de carga.

El protocolo existente ya verifica hashes y orden de recursos y comparte `rngseed`; no transporta por ello una campaña procedural nueva. No prometer interoperabilidad procedural con clientes UZDoom sin esa extensión. Separar RNG procedural de simulación y registrar los datos procedurales necesarios para demos; no considerar suficiente el registro actual de la semilla de simulación.

## Matriz de garantías

| Ámbito | Estado |
|---|---|
| Compilación del UZDoom de referencia | Verificada; versión/hash en TESTING.md |
| Arranque Doom II y BlooM con Doom II | Evidencias de carga existentes; el usuario confirma haber jugado BlooM |
| Todos los IWAD locales y expansiones | Inventariados; batería completa pendiente |
| Compatibilidad universal de mods en mapas generados | No garantizada automáticamente; exige perfiles y pruebas |
| Generación con solo IWAD | Prototipo implementado para Doom II, sin BlooM; no implica soporte de todos los IWAD |
| Guardados/campañas/cooperativo procedurales | Propuestos, sin implementación ni pruebas |

Plan de regresión y criterios en [TESTING.md](TESTING.md) y [ROADMAP.md](ROADMAP.md).

En la sesión experimental de FASE 1.1 se bloquean guardados manuales y automáticos, carga de partidas, grabación y reproducción de demos y opciones de red. Estas restricciones se aplican a toda la sesión iniciada con `-procedural`, incluso al salir a MAP02. El modo tradicional conserva sus entradas existentes. El artefacto opcional exportado se puede montar como PWAD independiente. Para que su primera salida encuentre el segundo mapa fuera del modo procedural, cargar también el PWAD de BPR002.

En FASE 1.0 se conservan intactos los cargadores y el RNG de simulación. Sin `-procedural`, los puntos de integración retornan sin generar ni añadir recursos. El perfil experimental no es un detector universal de contenido: la selección de materiales/actores por catálogo y el cooperativo procedural siguen pendientes. Los guardados pueden requerir volver a cargar el mismo WAD; no se promete aún persistencia autónoma de una campaña procedural.
