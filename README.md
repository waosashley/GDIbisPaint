# GD Ibis Paint

Mod de [Geode](https://geode-sdk.org) para el editor de Geometry Dash en Android: un lienzo de dibujo
con la disposición de ibisPaint que convierte el resultado en objetos del nivel.
No está afiliado a ibis inc. ni a RobTop Games.

## Estado

- `src/core`: motor de dibujo (trazos, pinceles, capas, cubo, selección, transformar, filtros,
  proyectos y conversión a objetos). C++ puro, con pruebas.
- `src/ui`: interfaz de Geode. Compila para Android de 64 y 32 bits; **falta probarla dentro del juego.**

## Cómo pasa el dibujo al nivel

El dibujo se reduce a una paleta y se divide en rectángulos de un solo color. Cada uno es un bloque liso
(objeto 211) escalado, en un canal rojo puro con su propio HSV: todos los colores caben en un canal
(hasta cuatro si se usan transparencias). Las capas marcadas como *guía* no se exportan.

## Compilar

Requiere el SDK de Geode 6.2.0, su CLI y el NDK r29 o posterior (Clang 19+):

    cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DANDROID_ABI=arm64-v8a \
      -DANDROID_PLATFORM=android-23 -DANDROID_STL=c++_shared \
      -DCMAKE_TOOLCHAIN_FILE=$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake
    cmake --build build

Para 32 bits, `-DANDROID_ABI=armeabi-v7a`. `geode package merge` une ambos `.geode`.

## Pruebas del motor (en PC)

    cmake -S tests -B build-tests && cmake --build build-tests && ./build-tests/test_core

Los iconos se generan con `python3 tools/make_icons.py`.

## Nota

El índice oficial de Geode no admite mods hechos con IA; este se instala a mano (`.geode`).

## Animaciones desde un video

```
python3 tools/video2gd.py video.mp4 anim.gdanim --colors 34 [--fine SEGUNDO]
python3 tools/preview_gdanim.py anim.gdanim vista.mp4 [audio.mp3]
```

`--fine` da el doble de detalle a una escena quieta con letra pequeña. El archivo `.gdanim` se coloca desde el menú del
mod con **Importar animación**, en un nivel vacío a velocidad normal. Necesita `ffmpeg` y `numpy`.

`tools/nivel_wafers.py` es un ejemplo de nivel jugable con el video de fondo: comprueba con un simulador del cubo que
todos los saltos se pueden pasar, y `tools/preview_nivel.py` crea un video de cómo se vería.

## Conexión con un servidor de niveles (opcional)

En los ajustes del mod se ponen la dirección `https` y la clave de un servidor propio con `GET/PUT /niveles/<nombre>` y
`POST /partidas` (cabecera `Authorization: Bearer <clave>`). Sin ellas, el mod no se conecta a nada.

- **Nivel de Claude**: eliges un `.gdanim` de la lista y reemplaza el nivel abierto (si tiene algo tuyo, antes guarda una copia). Las pruebas de ese nivel se envían (recorrido, toques, muerte, tirones).
- **Actualizar mod**: busca una versión nueva en tu servidor, la instala si aceptas y ofrece reiniciar. También mira al abrir el juego. `tools/publicar_mod.py` la sube.
- **Autoprueba** (en Nivel en vivo): en cualquier nivel del editor (si tiene algo tuyo, antes guarda una copia), trae el último nivel, lo juega con su `.toques.json` y envía capturas.
- **Chat con Claude**: los mensajes van a `/partidas` y las respuestas se leen de `chat.json` (`tools/charla.py` es el otro lado).
- **Video o imagen a Claude**: manda un archivo de hasta 200 MB en trozos; `charla.py bajar <nombre> <carpeta>` lo une.
- **Nivel en vivo**: el nivel abierto se actualiza cuando hay una versión nueva; si se editó a mano, se detiene.
- **Audio**: si junto al nivel hay `<nombre>.mp3`, el mod lo guarda y lo pone como canción (no cambia una que ya hayas elegido).
- **Referencias**: el botón de la página de un nivel, o su ID, lo mandan al servidor; `tools/analiza_nivel.py` resume su ritmo
  y sus obstáculos para sacar ideas, no para copiar su colocación. **Nota a Claude** manda un comentario sobre la parte que se ve.
