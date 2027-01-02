# Instaladores de Pontella

| Archivo | Qué hace |
|---|---|
| `build-installer.cmd`, `pontella.iss` | Windows, con Inno Setup 7.0.2 o posterior |
| `../macos/package.sh` | Aplicación e imagen de disco para Mac con Apple Silicon |
| `build-deb.sh` | Ubuntu y Debian: `.deb` |
| `PKGBUILD`, `pontella.install` | Arch |
| `stage.sh` | los archivos del paquete, comunes a Linux |
| `system.sh` | `pontella-system`: permisos, cámara virtual y cortafuegos al instalar y al quitar (lo que hace `../install-system.sh` a mano) |
| `update.c`, `io.github.paell0.pontella.policy` | `pontella-update`: instala como root una versión nueva, si va bien firmada |
| `sign.sh` | firma los paquetes de una versión y hace `update.json` + `actualizar.json`, que se sube con ellos |
| `camera.c`, `70-pontella-camera.rules` | `pontella-camera`: anuncia la cámara virtual a PipeWire |
| `licenses/` | las de las bibliotecas que van en el instalador de Windows |

## Hacerlos
- **macOS 14 o posterior:** `../macos/package.sh [salida]`, tras [preparar y compilar](../../docs/macos.md#build-and-test). El DMG incluye la aplicación autónoma con su enlace a Aplicaciones e instrucciones en español e inglés. La actualización es manual.
- **Windows:** `.\build-installer.cmd <Qt> <OpenSSL> <FFmpeg> <compilado> <salida>`, después de `..\build.cmd`. El instalador no va firmado: SmartScreen avisará.
- `.\build-portable.ps1 <build> <output>\package <output>` Genera el ZIP portable de Windows a partir de la aplicación compilada y la carpeta limpia del instalador. Usa una carpeta de salida nueva.
- **Ubuntu:** `./build-deb.sh [salida]`, una vez en cada versión (el paquete de 24.04 no vale en 26.04). Hace falta lo que dice `../README.es.md` para compilar. En 26.04, para que Plasma pueda usar, también `extra-cmake-modules libkf6guiaddons-dev plasma-wayland-protocols libxkbcommon-dev`. Se instala con `sudo apt install ./pontella_*.deb`.
- **Arch:** `BUILDDIR=/tmp/pontella makepkg -s`, y `sudo pacman -U pontella-*.pkg.tar.zst`. La cámara virtual es opcional: `v4l2loopback-dkms` y las cabeceras del núcleo.

Quien ya usara `../install.sh` debe borrar antes `~/.local/bin/pontella` y `~/.local/share/applications/io.github.paell0.Pontella.desktop`: tapan a los del paquete, y KWin no le daría permiso. Si lo instaló cuando la aplicación se llamaba Puente, los que sobran son `~/.local/bin/puente` y `org.puente.Puente.desktop`, y hay que volver a emparejar los equipos.

Al publicar una versión, cambia también los enlaces de descarga de `README.md` y `docs/readme/README.es.md`: llevan el número de versión.

## Lo que hay que saber
- **Cortafuegos.** Windows: puerto 47810 solo en redes privadas; si la red está marcada como pública, no conectará. Linux: solo si ufw está activo, y solo para las redes conectadas al instalar; en otra red, `sudo /usr/lib/pontella/pontella-system poner`. Con otro cortafuegos hay que abrirlo a mano.
- **Cámara virtual.** Para anunciarla hay que escribir en un archivo del núcleo que solo puede tocar root. El paquete se lo permite al grupo `video`, y `pontella-camera` lleva ese grupo. No admite argumentos, solo toca la cámara de Pontella y solo obedece a quien ya puede usarla (el usuario que está sentado delante). Nadie tiene que entrar en ningún grupo.
- **Al desinstalar** en Windows se pregunta si borrar la identidad y los equipos emparejados. En Linux se quedan en `~/.config/pontella`.
- **Pantallas virtuales en Windows:** las pone [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver) 26.12.3 (MIT, firmado por SignPath), que va tal cual en `driver/`: si cambia un solo byte, su firma deja de valer. El servicio `PontellaPantallas` crea los monitores al conectar y los quita al soltar. Al desinstalar se quita el servicio; el controlador se queda en el almacén de Windows, sin hacer nada, por si lo usa otro programa.
