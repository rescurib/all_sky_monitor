# cam_recorder_imx477

Grabador de video por línea de comandos para la cámara **IMX477** en una
**Raspberry Pi Zero 2W**. OpenCV recibe la imagen mediante GStreamer
(`libcamerasrc`) y, por defecto, la guarda en MP4 usando el codificador H.264
por hardware.

## Dependencias (Raspberry Pi OS Bookworm)

```bash
sudo apt update
sudo apt install build-essential pkg-config libopencv-dev \
  gstreamer1.0-tools gstreamer1.0-libcamera gstreamer1.0-plugins-base \
  gstreamer1.0-plugins-good gstreamer1.0-plugins-bad rpicam-apps
```

Si la cámara no se detecta automáticamente, agrega `dtoverlay=imx477` en
`/boot/firmware/config.txt` y reinicia.

## Compilación

Desde esta carpeta (se necesita también `src/common/inc`):

```bash
make
```

La Pi Zero 2W tiene 512 MB de RAM. Si la compilación se detiene por falta de
memoria, amplía temporalmente la memoria de intercambio (swap).

## Uso

```bash
./cam_recorder_imx477 --help              # Todas las opciones
./cam_recorder_imx477 --list              # Cámaras detectadas
./cam_recorder_imx477                     # 10 s, 1280x720 a 30 FPS, out.mp4
./cam_recorder_imx477 -t 60 -o noche.mp4  # 60 s
./cam_recorder_imx477 -W 1920 -H 1080 -f 15 -b 10000
```

| Opción | Descripción | Valor por defecto |
|---|---|---|
| `-h`, `--help` | Muestra la ayuda | |
| `-v`, `--version` | Muestra la versión | |
| `-l`, `--list` | Lista las cámaras | |
| `-t`, `--duration` | Duración en segundos | 10 |
| `-o`, `--output` | Archivo de salida | `out.mp4` |
| `-W`, `--width` | Ancho en píxeles | 1280 |
| `-H`, `--height` | Alto en píxeles | 720 |
| `-f`, `--fps` | Fotogramas por segundo | 30 |
| `-e`, `--encoder` | `hw` (H.264) o `sw` (MPEG-4) | `hw` |
| `-b`, `--bitrate` | Tasa de bits en kbps (solo `hw`) | 8000 |

`Ctrl+C` detiene la grabación y cierra el archivo correctamente. Un segundo
`Ctrl+C` fuerza la salida.

## Notas

- A diferencia de `cam_recorder`, `-h` es la ayuda; el alto es `-H`.
- Si aparece el aviso de FPS insuficientes, el video se verá acelerado: reduce
  la resolución o los FPS.
- Para comprobar la cámara sin este programa:
  `gst-launch-1.0 libcamerasrc ! video/x-raw,width=1280,height=720 ! fakesink`
