# Configuración procedural: responsabilidades propuestas

## Estado

FASE 1.0 no introduce ninguno de estos parsers. Utiliza un perfil C++ tipado en el adaptador experimental y genera un MAPINFO original para BPR001 con salida MAP02. Los nombres y reglas de este documento siguen pendientes de diseño público.

`PROCINFO`, `PROCCAMP`, `PROCTHEME`, `PROCPREF`, `PROCACTOR`, `PROCBOSS`, `PROCRULE` y `PROCSKILL` son nombres iniciales propuestos, no nombres reservados, sintaxis definitiva ni parsers implementados. Antes de adoptarlos se deberán comprobar colisiones y acordar esquema, ubicaciones en PK3 y políticas de combinación.

Las definiciones podrán acompañar mods WAD/PK3 o perfiles del motor. BlooM original y BlooM Eternal seguirán siendo mods PK3 que requieren un IWAD compatible. Estos lumps no pueden convertirlos en IWAD ni eludir la selección y validación originales. Debe existir un camino procedural con solo IWAD y recursos del motor, sin BlooM obligatorio.

## Separación de responsabilidades

| Nombre propuesto | Responsabilidad | Reutilizar en UZDoom; no duplicar |
|---|---|---|
| `PROCINFO` | Versión del esquema, identificador del perfil, requisitos, capacidades y referencias a definiciones | Identificación/carga de IWAD, GAMEINFO y gestión de recursos no se reemplazan |
| `PROCCAMP` | Grafo finito/infinito, episodios, ramas, hubs, nodos manuales/procedurales, progreso y condiciones | MAPINFO para mapas, episodios, clusters, intermisiones y destinos concretos; no crear un segundo cargador de niveles |
| `PROCTHEME` | Paletas de materiales, estilo, pesos y restricciones arquitectónicas | TEXTURES y resolución de `TexMan` para definir/obtener texturas; referenciar, no redefinir imágenes |
| `PROCPREF` | Mapas UDMF de prefab, conectores, origen, transformaciones, dependencias y remapeo | Parser UDMF y especiales existentes; no tratar `.dbprefab` del editor como mapa jugable automáticamente |
| `PROCACTOR` | Roles, grupos, disponibilidad, costes y pesos de población | ZScript/DECORATE para clases; DoomEdNums/SpawnNums y reemplazos para resolución; no definir nuevas clases aquí |
| `PROCBOSS` | Selección fija o ponderada de encuentros y restricciones de arena/progresión | Estados y comportamiento de actores existentes; condiciones de muerte/victoria mediante mecanismos de contenido existentes cuando sean suficientes |
| `PROCRULE` | Restricciones de topología, distribución, conectividad y presupuestos | Especiales, ACS y eventos mantienen su semántica; no introducir otro lenguaje de scripting general |
| `PROCSKILL` | Curvas de presupuesto procedural por etapa/dificultad y tamaño/complejidad | Skills de MAPINFO, CVars y filtros de aparición originales; no redefinir daños y salud globalmente de forma implícita |

Evaluar si `PROCBOSS` debe ser una sección de actores/campaña y si `PROCSKILL` debe integrarse en reglas. Ocho nombres no implican ocho parsers distintos ni ocho archivos obligatorios.

## Resolución propuesta

1. Mantener el orden de carga que UZDoom haya establecido para IWAD y mods; el catálogo describe el resultado efectivo.
2. Propuesta: identificadores cualificados por autor/proyecto y versión explícita de esquema. No fijar todavía una gramática.
3. Propuesta: procesar definiciones procedurales en orden de carga, diagnosticar duplicados en el mismo paquete y permitir reemplazo explícito de una definición completa por paquetes posteriores.
4. Evitar mezcla profunda implícita de listas y pesos. Si se admite extensión de una definición, tendrá operación explícita, orden determinista y validación posterior. Esta política todavía requiere aprobación.
5. Resolver referencias y ciclos; crear una representación normalizada inmutable antes de generar.
6. Versiones principales desconocidas, clases requeridas ausentes o funciones fuera del subconjunto soportado deben producir diagnósticos, no ser ignoradas.

La precedencia de estas propuestas no debe cambiar las prioridades ya existentes de texturas, clases y reemplazos. Un perfil que menciona una clase reemplazada no debe saltarse `GetReplacement` para forzar la clase base.

## Campañas y caso BlooM Eternal

El grafo externo debe poder representar el hub manual, tres episodios en cualquier orden, cierre persistente de cada portal y desbloqueo del cuarto. Los siete mapas por episodio y sus jefes son parámetros de contenido, no constantes del motor. La decisión «jefe en mapa 7 o mapa adicional» permanece abierta.

Los personajes y recursos se definen en los PK3 de contenido. `PROCINFO` declararía sus requisitos de IWAD/perfil y clases; no cargaría automáticamente `bloom.pk3` ni incorporaría sus activos al motor. Referencias a mapas manuales deben seguir el mismo sistema de recursos que las referencias a mapas procedurales.

## Pendiente antes de estabilizar el formato

- Nombres finales, gramática y ubicación de definiciones en WAD/PK3.
- Versionado, operaciones de sustitución/extensión y diagnóstico de colisiones.
- Límite entre condiciones declarativas y adaptadores ACS/ZScript existentes.
- Representación de actores sin DoomEdNum y de referencias de prefabs.
- Validación de campañas infinitas y retención de mapas visitados.
- Pruebas de configuración con un IWAD sin mods, BlooM como mod opcional y al menos otro perfil ajeno a BlooM.

Los contratos de datos y errores están en [PROCEDURAL_SPEC.md](PROCEDURAL_SPEC.md). No implementar parsers durante la FASE 0.3.
