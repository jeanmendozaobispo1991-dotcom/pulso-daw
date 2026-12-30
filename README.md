# Pulso

DAW para Android con Pulse Rack, Pulse MIDI, Pulse Stage, Mixer con efectos, ducking, grupos y ruteo libre, sintetizadores (Clásico, Prisma, Golpe para batería, con motor de Percusión), Slicer para cortar voces y loops y piano. Cada sonido tiene su canal de mezcla automático. Graba voz, importa audio y exporta a WAV.

- `assets/index.html`: interfaz y secuenciador, con el motor de audio ya compilado adentro.
- `motor/motor.cpp`: motor de audio en C++ (voces, samples, efectos y mezcla). `motor/compilar.sh` lo compila e inserta en la app.
- `assets/ejemplos.js`: 16 canciones de ejemplo originales, de house a dubstep y riddim.
- `herramientas/analizar.py`: describe un track (tempo, drops, nivel por secciones, espectro). Usa librosa: `pip install librosa`, luego `python3 analizar.py track.mp3`.
- `herramientas/oido.py`: modelo de percepción (curvas isofónicas ISO 226, enmascaramiento y sonios). Compara un drop con el de una referencia.
- `herramientas/forma.py`: forma de cada golpe con ventana de 2 ms (ataque, largo del cuerpo, hueco antes del sub) y su espectro por tercios de octava. Encuentra solo el inicio exacto de la referencia.
- `src/app/pulso/Main.java`: contenedor Android (micrófono, lista y escucha de audios del celular, guardar en Descargas).
- `build.sh`: compila `Pulso.apk` en Ubuntu o Debian. Los requisitos están al inicio del archivo.

Requiere Android 10 o superior.

`pulso.keystore` firma la app. Guárdalo: sin él, una versión nueva no se instala sobre la anterior. No lo subas a GitHub (ya está en `.gitignore`).

## Compilar en GitHub

Cada cambio en `main` compila la app y publica `Pulso.apk` en Releases. La firma va en el secreto `KEYSTORE_B64` (Settings > Secrets and variables > Actions): es el contenido de `pulso.keystore` en base64.

## Créditos

Iconos de [Lucide](https://github.com/lucide-icons/lucide) (ISC) y tipografía [Barlow](https://github.com/jpt/barlow) (OFL 1.1). MP3 con [lamejs](https://github.com/zhuker/lamejs) (LGPL 3). Licencias completas en `assets/licencias.txt`.

Piano: [Salamander Grand Piano V3](https://github.com/sfzinstruments/SalamanderGrandPiano), Yamaha C5 grabado por Alexander Holm (CC BY 3.0). Se eligieron 69 grabaciones y se recortaron, afinaron, nivelaron y comprimieron.

## Archivo de proyecto
Un `.pulso` es la canción completa en JSON comprimido con gzip: `{pulso:1, s: canción, a: audios}`. Se carga y se guarda desde el menú Proyecto.

## Windows

`windows/` tiene el programa (C++ con WebView2) y su instalador. GitHub lo compila y lo prueba en cada subida: descarga `Pulso-Windows.exe` desde Releases.
