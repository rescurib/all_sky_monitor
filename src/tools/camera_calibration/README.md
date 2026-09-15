# Calibración de cámara ChArUco

El flujo de calibración consta de dos pasos:

1. Capturar las imágenes con `capture_calib_images`.
2. Procesar esas imágenes y generar el modelo con `static_cam_calibrator`.

La calibración estima los parámetros intrínsecos de la cámara y sus coeficientes de distorsión a partir de varias vistas de un tablero ChArUco.

## Requisitos

- Compilador C++17 (MSYS2/MinGW en Windows o GCC/Clang en Linux).
- OpenCV 4.x.
- Make.

## Compilación

Desde este directorio, ejecuta:

```bash
make
```

Se generarán los ejecutables `capture_calib_images` y `static_cam_calibrator` (`.exe` en Windows).

## Paso 1: Capturar imágenes

Ejecuta el capturador indicando opcionalmente el identificador de la cámara:

```bash
./capture_calib_images 2
```

El programa abre una ventana de vídeo y guarda las imágenes en `calib_images`. Para cada captura:

- Coloca el tablero ChArUco completamente visible y con distintas posiciones e inclinaciones.
- Pulsa ENTER para guardar una imagen.
- Pulsa `q` o ESC para terminar.

El capturador usa una resolución de `640x360` y configura el enfoque de forma manual. Es importante dejar fija la distancia focal o enfoque durante toda la sesión, esto ya esta establecido en el código.

También se debe mantener fija la exposición. Desactiva la exposición automática y conserva la misma iluminación y configuración durante todas las capturas. Si el enfoque o la exposición cambian entre imágenes, las medidas del patrón pueden resultar inconsistentes y empeorar la calibración.

Procura obtener suficientes imágenes válidas, cubriendo el centro y los bordes del encuadre y variando la orientación del tablero. Evita imágenes movidas, sobreexpuestas o con reflejos.

## Paso 2: Calibrar con las imágenes capturadas

El calibrador procesa las imágenes de `calib_images` y genera un modelo JSON y un informe Markdown:

```bash
./static_cam_calibrator -p calib_images -c 6 -r 8 -s 0.020 -m 0.014 -f DICT_5X5_100 -o modelo_charuco_6x8
```

Los valores del ejemplo corresponden a un tablero de 6 columnas por 8 filas, cuadrados de `20 mm`, marcadores de `14 mm` y diccionario `DICT_5X5_100`. Ajusta estos parámetros para que coincidan exactamente con el tablero físico utilizado.

### Opciones de `static_cam_calibrator`

- `-p`, `--dir`, `--input-dir`: Directorio de imágenes (por defecto: `calib_images`).
- `-c`, `--cols`: Columnas del tablero (por defecto: `8`).
- `-r`, `--rows`: Filas del tablero (por defecto: `11`).
- `-s`, `--square-size`: Lado del cuadrado en metros (por defecto: `0.030`).
- `-m`, `--marker-size`: Lado del marcador ArUco en metros (por defecto: `0.015`).
- `-f`, `--dict`: Diccionario ArUco (por defecto: `DICT_5X5_100`).
- `-o`, `--output`: Nombre base de salida (por defecto: `camera_model`). Genera `<output>.json` y `<output>.md`.
- `--show`: Muestra una vista previa con las esquinas detectadas.
- `--min-corners`: Mínimo de esquinas ChArUco para aceptar una imagen (por defecto: `4`).

Para consultar las opciones disponibles:

```bash
./static_cam_calibrator --help
```

El calibrador omite las imágenes con una resolución diferente a la primera imagen procesada y necesita al menos tres imágenes válidas. Si detecta pocas esquinas, revisa el diccionario, las dimensiones del tablero y los tamaños físicos del cuadrado y del marcador.


