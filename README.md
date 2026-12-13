# Surco

Reproductor de música local escrito en C11 sobre [raylib](https://www.raylib.com/). Importa
MP3 y les da a cada canción su portada, un disco (vinilo, CD o picture disc), letra sincronizada
y traducciones. Todo vive en tu computadora: no hay cuentas, servidores ni telemetría.

![Inicio](docs/screenshots/inicio.png)

| Biblioteca | Reproduciendo | Estudio |
|---|---|---|
| ![Biblioteca](docs/screenshots/biblioteca.png) | ![Reproduciendo](docs/screenshots/reproduciendo.png) | ![Estudio](docs/screenshots/estudio.png) |

| Móvil · Inicio | Móvil · Biblioteca | Tema claro |
|---|---|---|
| ![Móvil inicio](docs/screenshots/movil-inicio.png) | ![Móvil biblioteca](docs/screenshots/movil-biblioteca.png) | ![Tema claro](docs/screenshots/claro.png) |

## Contenido

- [Instalación](#instalación)
- [Funciones](#funciones)
- [Compilar desde el código](#compilar-desde-el-código)
- [Datos y formatos](#datos-y-formatos)
- [Arquitectura](#arquitectura)
- [Idiomas](#idiomas)
- [Atajos de teclado](#atajos-de-teclado)
- [Herramientas de desarrollo](#herramientas-de-desarrollo)
- [Integración continua](#integración-continua)
- [Licencias](#licencias)

## Instalación

Los instaladores están en [Releases](https://github.com/YoEl-Zomb01d3/surco-app/releases/latest).

| Sistema | Archivo | Instalación |
|---|---|---|
| Linux (cualquier distribución de 2022 en adelante) | `Surco-x86_64.AppImage` | `chmod +x Surco-x86_64.AppImage && ./Surco-x86_64.AppImage` |
| Fedora | `surco-X.Y.Z-1.x86_64.rpm` | `sudo dnf install ./surco-X.Y.Z-1.x86_64.rpm` |
| Windows 10/11 | `Surco-X.Y.Z-win64.exe` | Instalador: crea accesos en el menú Inicio y el escritorio, e incluye desinstalador |
| Windows 10/11 (portable) | `Surco-X.Y.Z-win64.zip` | Descomprimir y abrir `bin\surco.exe` |

`SHA256SUMS.txt` contiene las sumas de verificación de cada archivo:

```sh
sha256sum -c SHA256SUMS.txt --ignore-missing
```

Requisitos: una GPU con OpenGL 3.3. En Linux funciona en Wayland y en X11.

## Funciones

**Biblioteca**
- Importación de `.mp3` y paquetes `.surco` arrastrándolos a la ventana, o con *Importar*
  (`Ctrl+O`). Se leen título, artista, álbum, género, año, pista, portada y letras de las
  etiquetas ID3 (v2.2, v2.3 y v2.4).
- Los álbumes con 2 o más canciones se muestran como discos: carrusel 3D con reflejo o
  cuadrícula. Las canciones sueltas van directo a Reproduciendo.
- Canciones ordenables (recientes, A–Z, artista, más escuchadas), favoritas, artistas y búsqueda
  global (`Ctrl+F`).

**Reproduciendo**
- El disco sale de la portada y gira mientras suena. Arranca y se frena de forma gradual.
- Letra sincronizada que se desplaza sola. Clic en una línea para saltar a ese momento.
- Traducción de la letra debajo de cada línea, en cualquiera de los idiomas cargados.
- Aleatorio, repetir (todo o una), volumen y barra de progreso con forma de onda.

**Estudio** (edición por canción, con vista previa en vivo)
- *Diseño*: portada (JPG o PNG, recomendada cuadrada de 1400×1400 px o más), tipo de disco
  (vinilo, CD, picture disc), acabado (brillo, mate, transparente, mármol), color del vinilo y
  color de acento (manual o tomado de la portada).
- *Datos*: título, artista, álbum, género, año y número de pista.
- *Letra*: texto plano o `.lrc`. *Sincronizar* marca cada línea con `Espacio` mientras suena.
  Las traducciones se pegan por idioma y se alinean por número de línea.
- *Exportar*: `.mp3` con todo en etiquetas ID3, o paquete `.surco`.

**Ajustes**
- Animaciones *Completas* (discos girando, carrusel 3D, transiciones) o *Simples* (portadas
  quietas, a 30 fps mientras suena).
- Tema oscuro o claro.
- Idioma de la interfaz: automático (según el sistema) o uno de 10 idiomas.

**Interfaz adaptable**: de pantalla completa hasta ancho de celular (390 px). Por debajo de
760 px la navegación pasa a una barra inferior.

## Compilar desde el código

Requisitos: CMake 3.16+, Ninja (opcional) y un compilador C11 (GCC o Clang). raylib 5.5 viene
incluido en `third_party/`.

**Fedora**

```sh
sudo dnf install cmake ninja-build gcc mesa-libGL-devel wayland-devel libxkbcommon-devel \
  wayland-protocols-devel libX11-devel libXrandr-devel libXinerama-devel libXcursor-devel libXi-devel
cmake -S . -B build -G Ninja
cmake --build build
./build/surco
```

**Ubuntu / Debian**

```sh
sudo apt install cmake ninja-build gcc libgl1-mesa-dev libwayland-dev libwayland-bin wayland-protocols \
  libxkbcommon-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev
cmake -S . -B build -G Ninja && cmake --build build
```

Sin las cabeceras de X11, GLFW se compila solo para Wayland (CMake lo avisa).

**Windows** (MSYS2, entorno UCRT64)

```sh
pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja
cmake -S . -B build -G Ninja && cmake --build build
```

El `.exe` se enlaza de forma estática: no necesita DLL de MinGW.

**Paquetes**

```sh
tools/make_appimage.sh                     # dist/Surco-x86_64.AppImage (requiere tools/bin/appimagetool)
cd build && cpack                          # RPM en Linux; instalador NSIS + ZIP en Windows
cmake --install build --prefix ~/.local    # instalación directa
```

## Datos y formatos

**Carpeta de datos**: `~/.local/share/surco` (o `$XDG_DATA_HOME/surco`) en Linux,
`%APPDATA%\Surco` en Windows. La variable `SURCO_HOME` la cambia por otra.

```
settings.ini                 dark, motion, volume, lang, albums
library/<id>/meta.ini        metadatos, estilo del disco y estadísticas (clave=valor)
library/<id>/audio.mp3       audio original, sin modificar
library/<id>/cover.jpg       portada
library/<id>/peaks.bin       forma de onda precalculada
library/<id>/lyrics/<lang>.lrc   letra original y traducciones
```

**MP3 exportado**: ID3v2.3 con `TIT2`, `TPE1`, `TALB`, `TCON`, `TYER`, `TRCK`, `APIC`
(portada), un `USLT` por idioma de letra, y marcos `TXXX` con el estilo:

| Marco TXXX | Contenido |
|---|---|
| `SURCO_DISC` | tipo de disco |
| `SURCO_FINISH` | acabado |
| `SURCO_VINYL` | color del vinilo (`#RRGGBB`) |
| `SURCO_ACCENT` | color de acento (`#RRGGBB`) |
| `SURCO_LANG` | idioma original de la letra |
| `SURCO_TIMES` | tiempos de cada línea de la letra |

Otros reproductores muestran título, portada y letra; Surco además recupera el estilo al
reimportar.

**Paquete `.surco` (v1)**: contenedor binario little-endian pensado para publicar canciones.

```
"SURCOPK1"  u32 versión  u32 cantidad
por archivo: u16 largo del nombre · nombre · u32 tamaño · datos
```

Solo se aceptan los nombres exactos `meta.ini`, `audio.mp3`, `cover.jpg`, `peaks.bin` y
`lyrics/<idioma>.lrc` (lista cerrada: no hay forma de escribir fuera de la carpeta de la
canción). Un nombre fuera de la lista, un nombre repetido o tamaños inconsistentes invalidan el
paquete completo antes de escribir nada en disco.

## Arquitectura

```
src/core/    biblioteca, ID3, .surco, letras, reproductor, imágenes, idioma, sistema operativo
src/gfx/     texto (atlas de glifos por tamaño) y dibujo de portadas, discos, sombras, escenas 3D
src/ui/      tema, widgets en modo inmediato, íconos vectoriales, editor de texto
src/app/     estado, acciones, marco (barras, reproductor, ajustes), componentes, devtools
src/views/   inicio, biblioteca, álbum, artistas, reproduciendo, estudio
```

Cada capa depende solo de las anteriores. CMake compila `surco_core` y `surco_ui` como
bibliotecas estáticas y las enlaza en `surco`.

- **UI en modo inmediato**: cada cuadro redibuja la vista completa. El hit testing usa las
  capas superpuestas del cuadro anterior (menús, hojas), así un menú abierto bloquea los
  clics de lo que hay debajo.
- **Sin trabajo en reposo**: si nada se mueve, el bucle espera eventos en lugar de dibujar
  (≈1 % de CPU con la ventana abierta). Las animaciones avisan cuando terminan.
- **Discos**: cada combinación de canción y estilo se renderiza una vez en una textura
  (1024 px o 256 px según el tamaño en pantalla, como máximo una grande y cuatro chicas por
  cuadro). Girarlos cuesta una sola llamada de dibujo.
- **Portadas**: se decodifican en un hilo aparte. Las sombras y los brillos son texturas
  difuminadas de antemano.
- **Texto**: Inter, JetBrains Mono y Noto Sans ExtraCondensed, con Noto Sans CJK como respaldo
  para chino, japonés y coreano (se carga solo cuando hace falta). Los glifos nuevos se agregan
  al atlas al primer uso.
- **Audio**: miniaudio (dentro de raylib), con FFT para las barras del ecualizador.

Rendimiento medido con `--bench` y 43 canciones: menos de 0,7 ms por cuadro en todas las
pantallas.

## Idiomas

Interfaz en español, English, 中文, Русский, Português, Français, Deutsch, 日本語, 한국어 e
Italiano. El idioma automático se toma de `LANG`/`LC_*` en Linux y de la configuración regional
en Windows. Si el sistema usa otro idioma, la interfaz queda en inglés.

Los textos se escriben en español dentro de `T("…")`. Cada idioma es
`assets/lang/<código>.tsv` con líneas `español<TAB>traducción`. Una línea faltante muestra el
texto en español. `python3 tools/i18n_check.py` lista lo que falta y `SURCO_LANG=ja` fuerza un
idioma.

Hindi y árabe no están incluidos: necesitan shaping de texto, que raylib no hace.

## Atajos de teclado

| Tecla | Acción |
|---|---|
| `Espacio` | reproducir / pausar |
| `←` / `→` | retroceder / avanzar 5 s (en el carrusel: álbum anterior / siguiente) |
| `Ctrl+←` / `Ctrl+→` | canción anterior / siguiente |
| `↑` / `↓` | volumen |
| `L` | abrir / cerrar Reproduciendo |
| `T` | cambiar traducción de la letra |
| `F` | favorita |
| `S` / `R` | aleatorio / repetir |
| `M` | silenciar |
| `Ctrl+1` … `Ctrl+4` | Inicio, Biblioteca, Artistas, Estudio |
| `Ctrl+F` o `/` | buscar |
| `Ctrl+O` | importar |
| `Ctrl+E` / `Ctrl+Shift+E` | exportar MP3 / `.surco` |
| `Ctrl+S` | guardar en el Estudio |
| `Ctrl+D` | tema claro / oscuro |
| `F11` | pantalla completa |
| `F1` | ayuda |

## Herramientas de desarrollo

```sh
python3 tools/make_demo.py DIR [--many]        # MP3 de prueba con portadas, letras y traducciones (ffmpeg)
SURCO_HOME=/tmp/x ./build/surco --import DIR/*.mp3
SURCO_HOME=/tmp/x ./build/surco --selftest      # LRC, ID3, .surco (incluye paquetes maliciosos), exportación
SURCO_HOME=/tmp/x ./build/surco --bench         # ms por cuadro de cada pantalla
SURCO_HOME=/tmp/x ./build/surco --shots DIR     # capturas de todas las vistas, escritorio y móvil
SURCO_HOME=/tmp/x ./build/surco --icon DIR && python3 tools/make_ico.py DIR
python3 tools/i18n_check.py
```

Usa siempre `SURCO_HOME` con una carpeta de prueba: estas herramientas modifican la biblioteca.

## Integración continua

`.github/workflows/build.yml` se ejecuta en cada push:

| Trabajo | Qué hace |
|---|---|
| `sanitizers` | compila con AddressSanitizer y UBSan; corre la autoprueba y todas las capturas bajo Xvfb |
| `linux-appimage` | genera el AppImage en Ubuntu 22.04 y ejecuta su autoprueba |
| `fedora-rpm` | genera el RPM en Fedora |
| `windows` | compila con MinGW (MSYS2) y genera el instalador NSIS y el ZIP |
| `release` | con un tag `vX.Y.Z`, publica todo en un Release con `SHA256SUMS.txt` |

Para publicar una versión:

```sh
git tag v0.4.0 && git push origin v0.4.0
```

## Licencias

Código bajo licencia [MIT](LICENSE).

- raylib: zlib/libpng (`third_party/raylib/LICENSE`).
- Inter, JetBrains Mono, Noto Sans ExtraCondensed y Noto Sans CJK: SIL Open Font License 1.1
  (`assets/fonts/OFL-*.txt`).
