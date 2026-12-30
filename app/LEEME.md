# Pontella, aplicación común (en desarrollo)

Un solo programa en C++ y Qt 6 para Windows y Linux. Cada equipo puede **prestar** sus monitores, teclado, ratón, cámara y sonido, o **usar** los del otro. Sustituirá a `../arch` y `../windows` cuando los iguale; mientras, conviven.

Al conectar se elige el modo, que se recuerda para cada equipo:
- **Extender:** los monitores prestados son pantallas nuevas del otro equipo.
- **Replicar:** se ve y se maneja la misma pantalla que ya tiene el otro equipo, como en un escritorio remoto. Si hay varias, una en cada monitor; si no caben todas, el puntero no sale de las que se ven.
- **Replicar y extender:** el monitor principal enseña la pantalla principal del otro equipo y los demás la amplían.

**Hecho:** identidad, búsqueda en la red, emparejado con código, y pantallas, teclado, ratón, sonido, micrófono, cámara y portapapeles. Prestan y usan Windows, KDE y GNOME. Probado en Windows 11, en Arch con Plasma 6 y en Ubuntu 24.04 y 26.04 con GNOME, siempre en Wayland. Los instaladores están en [installers](installers/LEEME.md). El protocolo está en [PROTOCOLO.md](PROTOCOLO.md).

| Archivo | Qué hace |
|---|---|
| `src/identity.*` | certificado propio y equipos emparejados |
| `src/link.*` | una conexión: saludo, emparejado y sesión |
| `src/network.*` | escucha, anuncios y la conexión en marcha |
| `src/channel.*` | conexión aparte para cada cosa que pesa |
| `src/session.*` | lo que se comparte mientras hay conexión |
| `src/capture*` | quien presta: teclado, ratón y lista de monitores (Windows y Wayland) |
| `src/bothctrl.c` | `pontella-dosctrl`: en Linux, avisa de los dos Ctrl a la vez para ir al otro equipo, y de que se está usando el ratón o el teclado de aquí |
| `src/local_input_*.cpp` | En quien usa: avisa de que su dueño ha tocado su ratón o su teclado, para que mande él |
| `src/display.*` | quien presta: descomprime con FFmpeg y pinta con OpenGL, en un hilo por monitor |
| `src/target*` | quien usa: pantallas virtuales o réplica de las suyas, vídeo, teclado y ratón (`_kwin`, `_gnome` y `_win`) |
| `src/service_win.*`, `src/virtual_displays_win.*` | Windows: `pontella-pantallas`, el servicio que crea los monitores virtuales, y cómo se le piden |
| `src/video_win.*` | Windows: copia lo que se ve en un monitor y lo comprime |
| `src/camera_dll.cpp` | Windows 11: la cámara virtual, que carga el servicio de cámaras del sistema |
| `src/video_linux.*` | GNOME: recibe la imagen por PipeWire, le dibuja el puntero y la comprime |
| `src/devices*`, `src/audio_win.*` | sonido y cámara: los de verdad (WASAPI y Media Foundation; PipeWire y V4L2) y los virtuales (PipeWire y v4l2loopback) |
| `src/audio_buffer.cpp`, `src/encoder.cpp` | colchón contra los tirones del sonido; cámara a H.264 |
| `src/clipboard.*` | texto e imágenes del portapapeles |
| `src/files.*` | archivos y carpetas copiados: recorrerlos, mandarlos a trozos y guardarlos |
| `src/notify.*` | avisos del sistema |
| `src/wifi.c` | `pontella-wifi`: quita el ahorro del wifi mientras se usa |
| `src/window.*`, `src/desk.*` | interfaz (clara u oscura, según el sistema) y el dibujo «Así quedará tu mesa» |

La cámara y el micrófono solo se encienden mientras algún programa del otro equipo los usa, y la ventana lo dice. Si el micrófono no quita el eco por sí mismo, se usa el quitaecos de Windows o, en Linux, el de PipeWire. Los ajustes de la cámara van por D-Bus (`io.github.paell0.Pontella`, `/Camara`) con la interfaz del Puente anterior, y también con su nombre si está libre.

En Wayland ningún programa puede quedarse con el teclado desde fuera: lo hacen las ventanas que tapan los monitores, que bloquean el puntero y piden al escritorio sus atajos. GNOME pregunta la primera vez y recuerda la respuesta. Para volver valen los dos Ctrl; para ir, también, si está `pontella-dosctrl`, y si no, el botón de la ventana. Si las ventanas pierden el foco (se bloquea la sesión, sale un aviso), el mando vuelve solo.

Windows usando los monitores de otro:
- Los monitores los crea [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver) mientras dura la sesión; si Pontella falla, desaparecen. Para replicar no hace falta.
- Lo que suena se manda al otro equipo y aquí se silencia; al acabar vuelve como estaba.
- El micrófono necesita [VB-CABLE](https://vb-audio.com/Cable/), que no va incluido: los programas han de elegir «CABLE Output», y la salida de Windows no puede ser la de VB-CABLE.
- La cámara virtual necesita Windows 11.
- El teclado y el ratón no llegan a las ventanas de administrador ni a la pantalla de bloqueo.

## Compilar
- Linux (Qt 6.4 o posterior, OpenSSL 3 y FFmpeg; para KDE, también extra-cmake-modules, KGuiAddons, plasma-wayland-protocols y, desde Plasma 6.8, KPipeWire; además PipeWire y libswscale. En Ubuntu: `sudo apt install build-essential cmake ninja-build pkg-config qt6-base-dev qt6-base-private-dev libqt6opengl6-dev qt6-wayland libssl-dev libavcodec-dev libswscale-dev libpipewire-0.3-dev libwayland-dev wayland-protocols`): `./install.sh`, y una vez `sudo ./install-system.sh` (cámara virtual, wifi, los dos Ctrl y cortafuegos). O solo compilar con `cmake -B ~/.cache/pontella -G Ninja && ninja -C ~/.cache/pontella`
- Windows (Visual Studio 2022 con C++, Qt msvc2022_64, OpenSSL 3 y FFmpeg compartido LGPL): `.\build.cmd <Qt> <OpenSSL> <FFmpeg> <salida>`, y `.\package.cmd` para juntar en una carpeta lo necesario para ejecutarlo.
- `pontella --comprobar` (o `--check`) dice qué puede hacer el equipo, sin conectarse.
- **Idiomas:** el código, los comentarios y los textos fuente están en inglés, y las traducciones en `i18n/pontella_<idioma>.ts` (`es`, `pt_BR`, `zh_CN`, `zh_TW`, `ja`, `de`, `fr` y `ru`). Se usa el primero que se conozca de los del sistema, y si no, inglés; `--idioma <código>` (o `--lang`) lo fuerza. Tras cambiar un texto, `i18n/update.sh` (necesita `qt6-tools`); los `.qm` van en el repositorio para que compilar no pida nada más.

## Probar
`QT_QPA_PLATFORM=offscreen tests` usa solo 127.0.0.1 y carpetas temporales. Con `PONTELLA_SCREENSHOTS=carpeta` guarda imágenes de las ventanas. En Windows hay que añadir `-o archivo.txt,txt` para ver el resultado. `tests betweenMachines` empareja dos máquinas por un túnel SSH (`PONTELLA_SERVE` y `PONTELLA_PEER`); con `PONTELLA_REAL=segundos` comparte pantallas de verdad, con las ventanas fuera de la vista y sin capturar teclado ni ratón (`PONTELLA_MODE=replicar` o `mixto` cambia el modo, y `PONTELLA_MONITORS=1920x1080,1280x1024` finge los monitores que se prestan); con `PONTELLA_ALL=1`, además, **enciende la cámara y el micrófono y cambia el portapapeles** (lo devuelve al acabar); con `PONTELLA_ALL=fake` y `QT_QPA_PLATFORM=offscreen` los aparatos son simulados y no se toca nada. `PONTELLA_DEVICES=camera` o `sound` mide los aparatos de verdad sin el otro equipo. `PONTELLA_VISIBLE=segundos tests visible` **ocupa las pantallas, el teclado y el ratón**; en Linux necesita además `PONTELLA_TYPE`: la tubería de `tests/type.py` (teclado y ratón simulados, con root; mejor en una máquina virtual) o `kwin`, dentro de un KWin virtual. El lado que usa puede ir dentro de `kwin_wayland --virtual`, con `KWIN_WAYLAND_NO_PERMISSION_CHECKS=1`.
