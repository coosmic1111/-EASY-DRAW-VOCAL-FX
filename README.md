# EASY DRAW VOCAL FX (1.0.0)

Plugin de efectos vocales por regiones. C++17, JUCE 8.0.15, CMake.
Formatos: VST3 y Standalone (todas las plataformas), AU (macOS).

## Compilar

CMake descarga JUCE automaticamente (o usa `-DJUCE_DIR=/ruta/a/JUCE`).

**Windows** (Visual Studio 2022 con "Desarrollo de escritorio con C++", CMake y Git):

    cmake -B build
    cmake --build build --config Release --parallel

**macOS** (Xcode y CMake):

    cmake -B build -DCMAKE_BUILD_TYPE=Release "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64"
    cmake --build build --config Release --parallel

**Linux** (Ubuntu):

    sudo apt install build-essential cmake git libasound2-dev libfreetype-dev libfontconfig1-dev \
      libx11-dev libxext-dev libxrandr-dev libxinerama-dev libxcursor-dev
    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel

Resultados en `build/EasyDraw_artefacts/Release/`. Copia el VST3 a
`C:\Program Files\Common Files\VST3`, `~/Library/Audio/Plug-Ins/VST3` o `~/.vst3`.
El AU va en `~/Library/Audio/Plug-Ins/Components`.

Pruebas: `ctest --test-dir build -C Release --output-on-failure`

**Sin instalar nada:** sube esta carpeta a un repositorio de GitHub; el flujo
`.github/workflows/build.yml` compila Windows y macOS y deja los binarios como artefactos.
(Este flujo aun no se ha ejecutado.)

## Uso

**Archivo (Standalone o DAW):** importa audio (menu o arrastrar), elige efecto en las pestañas
y dibuja con el lapiz. PLAY escucha; EXPORTAR WAV guarda una copia procesada.

**En un DAW:** el plugin arranca en EN VIVO y procesa la pista. Las regiones siguen la
linea de tiempo del proyecto. Reproduce una vez la parte para capturarla y ver la onda.
La reversa suena a partir de la segunda pasada (necesita conocer el audio de antemano),
tambien antes de hacer un bounce.

**Apilar efectos:** selecciona una region (o un rango), elige otro efecto y pulsa
APLICAR A LA SELECCION. La cadena sigue el orden de creacion. Las barritas de color de
abajo permiten elegir cada region superpuesta.

Rueda: zoom. Mayus+rueda: desplazar. Doble clic en la miniatura: ver todo.
Espacio: play/stop. Supr: borrar region. Ctrl/Cmd+Z, Ctrl/Cmd+Y: deshacer, rehacer.
Punto de color de cada pestaña: activar o desactivar el efecto.

## Limitaciones conocidas

- Automatizables desde el DAW: Dry/Wet, salida, A/B, en vivo, tempo, y ON y cantidad de
  cada efecto. Los controles de cada region se guardan con el proyecto pero no se automatizan.
- El audio no se incrusta en el proyecto: se guarda la ruta del archivo. La captura en vivo
  no se guarda; tras reabrir hay que reproducir una vez.
- EN VIVO cubre los primeros 5 minutos de la linea de tiempo. Archivos: maximo 10 minutos.
- DEMON usa un vocoder de fase: cada region DEMON añade 1024 muestras de latencia
  (2048 a 88.2/96 kHz, 4096 a 176.4/192 kHz), que se informa al DAW. Maximo 8. Puede sonar
  algo difuso en consonantes.
- La reversa se calcula desde el audio original, no desde la salida de efectos anteriores.
- Maximo 64 regiones. Cada region THROW reserva unos 8 MB (a 48 kHz).
- En VIVO, editar la reversa mientras el DAW reproduce lee el buffer de captura mientras se escribe.
- Deshacer cubre las regiones y sus parametros, no los controles globales.

## Codigo

`Source/` PluginProcessor, PluginEditor, WaveformEditor, SelectionManager, EffectManager,
EffectRegion, AudioPreviewManager, PresetManager, `DSP/` (un archivo por efecto).
Un efecto nuevo: entrada en `EffectRegion.h`, clase en `DSP/`, caso en `EffectManager::create`.

## Licencia

JUCE se distribuye bajo AGPLv3 o licencia comercial. Para vender el plugin sin publicar
el codigo necesitas revisar las condiciones de JUCE (juce.com).
