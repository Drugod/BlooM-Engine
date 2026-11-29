# Visión de BlooM Engine

## Identidad y situación actual

BlooM Engine será un fork universal de UZDoom, desarrollado nativamente en C++, con generación procedural de mapas y campañas roguelike. La base actual declara UZDoom `5.1.0-pre`; las capacidades procedurales descritas aquí son objetivos o propuestas, no funcionalidades implementadas.

La estrategia de modelo intermedio, UDMF y cargador original está aprobada. La FASE 1.0 está autorizada e implementa un prototipo de habitación con Doom II mediante `-procedural -seed`. Las campañas, prefabs y catálogo general siguen siendo objetivos futuros. Véanse [ROADMAP.md](ROADMAP.md) y [PROCEDURAL_SPEC.md](PROCEDURAL_SPEC.md).

## Motor, mods y recursos base

| Producto o recurso | Papel |
|---|---|
| BlooM Engine | Motor universal; no requiere `bloom.pk3` |
| IWAD compatible | Datos base necesarios para el juego o mod que dependa de ellos |
| BlooM original | Mod PK3 del crossover Doom/Blood; requiere un IWAD compatible de Doom |
| BlooM Eternal | Primer proyecto de contenido procedural; inicialmente un mod PK3 dependiente de un IWAD compatible |
| Otros mods | Pueden utilizar la tecnología mediante configuración y recursos WAD/PK3 |

Llamar «juego» a BlooM Eternal describe su experiencia jugable, no una distribución autónoma ni una sustitución del IWAD. No se dará por compatible cualquier edición de Doom por su nombre: cada perfil declarará sus requisitos.

Se mantiene el sistema de selección y carga de UZDoom. Los recursos procedurales se resuelven contra el conjunto final cargado, con sus prioridades y reemplazos. La biblioteca local `wads/` no se monta entera automáticamente. El modo procedural debe funcionar también utilizando únicamente un IWAD, además de los recursos propios del motor, sin BlooM obligatorio.

No se incorporarán ni distribuirán recursos comerciales de los IWAD en el repositorio del motor. Un mapa exportado contendrá geometría y referencias a recursos; no empaquetará automáticamente sus texturas, sonidos o sprites.

## Objetivos aprobados

- Mantener el comportamiento tradicional al desactivar procedural: IWAD, WAD, PK3, ZScript, DECORATE, ACS, MAPINFO y multijugador de UZDoom.
- Cooperativo procedural como objetivo fundamental, con determinismo y sincronización diseñados desde el comienzo. No usar Zandronum como base.
- Geometría independiente del nivel activo; RNG procedural separado del RNG de simulación.
- Generación y carga finales en memoria; exportación WAD para inspección y edición en Ultimate Doom Builder. Disco permitido durante el prototipo.
- Composición de geometría procedural y prefabs UDMF con conectores y metadatos declarativos.
- Validación de geometría, conectividad, accesibilidad y recursos; remapeo seguro de tags, TIDs, IDs y referencias.
- Persistencia de mapas, guardados y campañas. Reproducibilidad vinculada a versiones y contenido.

## Configuración para modders

Los perfiles externos deberán poder expresar campañas finitas o infinitas; lineales, ramificadas, hubs o híbridas; episodios, progresión y desbloqueos; temas arquitectónicos; tamaño y complejidad; materiales; enemigos, armas, munición, objetos y decoración; dificultad progresiva; prefabs; jefes fijos o grupos; reglas de distribución; mapas manuales y procedurales; condiciones de victoria.

Esto es alcance del producto, no compromiso de incluir todas las variantes en el primer prototipo. Los nombres y la sintaxis de configuración siguen propuestos en [LUMP_SPEC.md](LUMP_SPEC.md).

## BlooM Eternal como caso de uso externo

Diseño inicial aportado por el responsable del proyecto:

- Caleb y Doomguy como personajes jugables definidos por el contenido.
- Hub central manual con tres portales iniciales, cada uno a un episodio temático.
- Episodios completables en cualquier orden; siete mapas procedurales por episodio, con dificultad, tamaño y complejidad progresivos.
- Jefe al final de cada episodio, fijo o elegido de un grupo configurable.
- Pendiente: el jefe ocupa el séptimo mapa o un mapa adicional. No fijar todavía el número total de mapas de campaña.
- Al completar un episodio se vuelve al hub y se cierra su portal.
- Completar los tres episodios desbloquea un cuarto portal al enfrentamiento final.
- Reutilización inicial de recursos de BlooM original, sin convertirlos en dependencia del núcleo.

La campaña, personajes, clases, materiales y condiciones se definirán fuera del motor universal. Que Eternal use recursos del mod original no decide todavía si dependerá de cargar también `bloom.pk3` o de otro empaquetado de contenido autorizado: es una decisión de distribución pendiente. En ambos casos, inicialmente seguirá necesitando un IWAD compatible.
