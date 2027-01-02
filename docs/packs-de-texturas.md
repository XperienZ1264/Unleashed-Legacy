# Packs de texturas (Windows)

[English](texture-packs.md)

Desde la 1.6.0, la versión de Windows puede cambiar las texturas del juego, por ejemplo por otras de más resolución, sin tocar los archivos del juego. La versión de Android no lo tiene.

No incluye ningún pack.

## Usar un pack

1. Pon el pack, un `.zip`, un `.rar` o una carpeta, en la carpeta **Textures**, donde está instalado el juego.
2. En el juego, abre *Opciones → Vídeo → Pack de texturas* y pulsa A.
3. Con A pones o quitas cada pack. Puedes usar varios: izquierda y derecha suben o bajan uno, y si dos cambian la misma textura, gana el de arriba.

**F9** los apaga y los enciende mientras juegas. Puedes elegir otra tecla en *Opciones → Controles → Teclas del teclado*.

Las texturas grandes ocupan memoria de vídeo: el pack 4x que probamos en una fase usó unos 320 MB más.

## Hacer un pack

En la carpeta **Textures** está todo lo necesario:

- `Extraer texturas originales.cmd` saca de tu propio juego las 9.008 texturas en PNG, en carpetas por nivel, personaje y tipo, cada una con el nombre que le pusieron sus autores.
- `GUIA PARA MODDERS.txt` lo explica paso a paso. También puedes [leerla aquí](../release/docs/textures/GUIA%20PARA%20MODDERS.txt).

En resumen: copia las texturas que quieras, edítalas y guárdalas en PNG conservando el nombre desde `tex1_`. Son los nombres que usa el emulador Dolphin.

**No compartas las texturas originales de SEGA.** Un pack solo debe llevar imágenes tuyas o que puedas compartir.
