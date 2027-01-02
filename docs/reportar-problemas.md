# Cómo reportar un problema

[English](reporting-problems.md)

Si algo falla, tu reporte es lo que nos permite arreglarlo. Hace falta una cuenta gratuita de GitHub, y puedes escribir en español o en inglés.

1. Consigue los registros: mira [Android](#android) o [Windows](#windows).
2. Abre un [reporte nuevo](https://github.com/XperienZ1264/Unleashed-Legacy/issues/new/choose). Haz uno por cada problema.
3. Elige el formulario en tu idioma, complétalo y arrastra los archivos ahí. Si prefieres un reporte en blanco, copia [este texto](#qué-escribir).

Mira también los [requisitos](requisitos.md): por debajo del mínimo, el juego puede no abrir o ir lento. Los reportes de esos equipos también ayudan.

**Los reportes son públicos.** Nada se envía solo: tú eliges qué adjuntar. Revisa antes los archivos, y no adjuntes el juego, su imagen de disco, tu juego instalado ni tus partidas.

## Android

Desde la beta 3, la app arma el informe por ti. Si tienes una anterior, instala la [más nueva](https://github.com/XperienZ1264/Unleashed-Legacy/releases) encima, **sin desinstalarla**, porque al desinstalar se borran las partidas.

**Si el juego abre:**

1. Después de que pase el problema, entra en *Opciones → Sistema → Informe de errores*.
2. El informe se guarda como `.zip` en **Descargas/Unleashed Legacy** de tu celular. En algunos celulares la carpeta se llama *Download*.
3. Toca *Abrir la página de errores (GitHub)* y adjunta ese `.zip`. También puedes pasarlo a tu computadora con *Compartir el informe*.

**Si el juego se cierra solo:** vuelve a abrir la app. El informe aparece antes de que empiece el juego.

**Si el juego no abre:** deja apretado el icono de la app y elige *Informe de errores*.

**Si falla al armar el juego:** toca *Informe de errores* en esa misma pantalla.

Haz el informe pronto: solo lleva tus últimas cinco sesiones. Contiene los registros del juego y de la instalación, tus opciones, el modelo del celular, su versión de Android, su memoria y espacio libre, y las últimas veces que se cerró la app. No lleva partidas ni archivos del juego.

## Windows

Los registros están en la carpeta `logs`, dentro de la carpeta donde instalaste el juego. Si no la cambiaste, es `Games\Unleashed Legacy` en tu carpeta de usuario. También puedes hacer clic derecho en el acceso directo del escritorio y elegir *Abrir ubicación del archivo*.

| Qué falló | Qué adjuntar |
|---|---|
| El juego se cierra, se ve mal o va lento | El `partida-….log` más nuevo, de la sesión en la que pasó |
| La instalación no termina | El `instalacion-….log` más nuevo. El botón *ABRIR REGISTRO* de esa pantalla lo abre |
| El instalador no acepta tu imagen de disco | `disc-error.txt`, al lado del instalador que abriste |

- Cierra el juego antes de copiar el registro. Se guardan las últimas diez sesiones.
- **El registro de instalación y `disc-error.txt` muestran nombres de carpetas, que suelen incluir tu nombre de usuario de Windows.** Puedes abrirlos con el Bloc de notas y reemplazarlo antes de mandarlos.
- Si el juego se cierra o se ve mal, agrega tu tarjeta gráfica y la versión de su controlador. Las dos están en el Administrador de tareas (Ctrl + Mayús + Esc), *Rendimiento*, *GPU*.

## Qué escribir

```text
Versión: (por ejemplo, 1.5.0 de Windows, o beta 5.1 de Android)
Equipo: (modelo del celular, o procesador, memoria, tarjeta gráfica y versión del controlador)
Dónde pasa: (fase, jefe, pueblo o menú)
Qué estaba haciendo:
Qué pasó:
¿Pasa siempre?
Partida: (Original o Moderno)
FPS y gráficos predeterminados:
Control: (táctil, teclado o qué mando)
```

Algo más que ayuda:

- **Se ve mal:** una captura o un video corto.
- **Va lento:** la fase, los FPS que elegiste y un informe hecho justo después de jugar ahí.
- **Se cierra:** qué apretaste justo antes, y si también pasa con otros gráficos predeterminados.

Si un archivo es demasiado grande para GitHub, ponlo en un `.zip`.
