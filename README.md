# GD Ibis Paint

Mod de [Geode](https://geode-sdk.org) para el editor de Geometry Dash en Android: un lienzo de dibujo
con la disposición de ibisPaint que convierte el resultado en objetos del nivel.
No está afiliado a ibis inc. ni a RobTop Games.

## Estado

- `src/core`: motor de dibujo (trazos, pinceles, capas, cubo, selección, transformar, filtros,
  proyectos y conversión a objetos). C++ puro, con pruebas.
- `src/ui`: interfaz de Geode. **Aún no se ha compilado ni probado dentro del juego.**

## Cómo pasa el dibujo al nivel

El dibujo se reduce a una paleta y se divide en rectángulos de un solo color. Cada uno es un bloque liso
(objeto 211) escalado, en un canal rojo puro con su propio HSV: todos los colores caben en un canal
(hasta cuatro si se usan transparencias). Las capas marcadas como *guía* no se exportan.

## Pruebas del motor (en PC)

    cmake -S tests -B build-tests && cmake --build build-tests && ./build-tests/test_core

Los iconos se generan con `python3 tools/make_icons.py`.

## Nota

El índice oficial de Geode no admite mods hechos con IA; este se instala a mano (`.geode`).
