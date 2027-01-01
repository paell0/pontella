<div align="center">

<h1>
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="../img/logo-dark.png">
  <img src="../img/logo-light.png" alt="Pontella" width="380">
</picture>
</h1>

<b>Usa los monitores, el teclado, el ratón, la cámara y el sonido de otro equipo por tu propia red.</b><br>
Windows, Linux y macOS. Sin cuentas, sin nube y sin cables.<br>
<a href="https://pontella.app/"><b>pontella.app</b></a>

<br>

[English](../../README.md) · **Español** · [Deutsch](README.de.md) · [Français](README.fr.md) · [Português (Brasil)](README.pt-BR.md) · [Русский](README.ru.md) · [日本語](README.ja.md) · [简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md)

![Windows](https://img.shields.io/badge/Windows-10%20%7C%2011-0078D4?style=flat-square)
![macOS](https://img.shields.io/badge/macOS-14%2B%20%C2%B7%20Apple%20Silicon-333333?style=flat-square&logo=apple)
![Ubuntu](https://img.shields.io/badge/Ubuntu-24.04%20%7C%2026.04-E95420?style=flat-square&logo=ubuntu&logoColor=white)
![Arch Linux](https://img.shields.io/badge/Arch%20Linux-Plasma%206-1793D1?style=flat-square&logo=archlinux&logoColor=white)
![Wayland](https://img.shields.io/badge/Wayland-nativo-FFBC00?style=flat-square&logo=wayland&logoColor=black)<br>
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square&logo=cplusplus&logoColor=white)
![Qt 6](https://img.shields.io/badge/Qt-6-41CD52?style=flat-square&logo=qt&logoColor=white)
![TLS 1.3](https://img.shields.io/badge/cifrado-TLS%201.3-0F766E?style=flat-square)
![Licencia](https://img.shields.io/badge/licencia-GPL--3.0--or--later-2563EB?style=flat-square)
![Estado](https://img.shields.io/badge/estado-en%20desarrollo-F59E0B?style=flat-square)

**[Descargar la última versión estable](https://pontella.app/#descargar)** · Windows · Ubuntu 24.04 / 26.04 · Arch Linux · macOS

**Pontella para Mac:** [Guía del Mac](../macos.md) · [Compílalo tú](../macos.md#build-and-test)

[Qué hace](#qué-hace) · [Modos](#modos-de-pantalla) · [¿O un switch KVM?](#pontella-o-un-switch-kvm) · [Instalar](#instalar) · [Primeros pasos](#primeros-pasos) · [Seguridad](#seguridad-y-privacidad) · [Preguntas](#preguntas-frecuentes) · [Compilar](../../app/README.es.md#compilar)

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="../img/hero-still.webp">
  <source media="(prefers-color-scheme: dark)" srcset="../img/hero-dark.webp">
  <img src="../img/hero-light.webp" alt="Un portátil unido por un puente a los dos monitores de otro equipo. Una ventana se mueve a la vez en el portátil y en el primer monitor, y luego pasa al segundo" width="100%">
</picture>

</div>

*Pontella* es un puente pequeño, en gallego. Tienes una buena mesa con un PC y un portátil al lado. Abre Pontella en los dos y el portátil usará los monitores del PC como si estuvieran enchufados a él, con su teclado, ratón, cámara, micrófono y altavoces. Pulsa los dos <kbd>Ctrl</kbd> a la vez y vuelves al PC.

Funciona en los dos sentidos, y cualquier sistema compatible puede hacer cualquiera de los dos papeles.

> [!NOTE]
> Pontella está en desarrollo. Probado en equipos reales: Windows ↔ Windows, Windows ↔ Arch Linux y macOS ↔ macOS. Ubuntu se ha probado sobre todo en máquinas virtuales.

## Qué hace

- 🖥️ **Pantallas de verdad.** Los monitores del otro equipo pasan a ser pantallas del tuyo, cada una con su propio vídeo. O [replica las que ya tienes](#modos-de-pantalla).
- ⌨️ **Teclado y ratón.** Van con la imagen. Las teclas viajan por posición física, así que vale tu propia distribución.
- 🎙️ **Cámara, micrófono y altavoces.** La cámara y el micrófono se activan bajo demanda. Consulta [qué admite cada sistema](#qué-funciona-en-cada-sistema).
- 📋 **Un solo portapapeles.** Texto, imágenes, archivos y carpetas enteras de cualquier tamaño. Copia en un lado y pega en el otro. Lo que pasa de 100 MB espera a que lo confirmes, y puedes cortar el portapapeles cuando quieras.
- 🔒 **Privado.** Todo va cifrado y directo de un equipo al otro. Nada sale de tu red.
- 🤝 **Se empareja una vez.** Compara un código de seis cifras en las dos pantallas y ya está.
- ⚡ **Vídeo por la gráfica, si se puede.** H.264 en la tarjeta gráfica y, si no, en el procesador.
- 🔁 **Sigue donde estaba.** Si se corta la red, lo vuelve a intentar durante 30 segundos. También recuerda el último modo que usaste con cada equipo.

## Modos de pantalla

Eliges uno cada vez que conectas.

<table>
<tr>
<th width="33%">Extender</th>
<th width="33%">Replicar</th>
<th width="33%">Replicar y extender</th>
</tr>
<tr>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-extend-dark.svg"><img src="../img/mode-extend-light.svg" alt="Los dos monitores prestados enseñan escritorios nuevos"></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-mirror-dark.svg"><img src="../img/mode-mirror-light.svg" alt="El monitor enseña lo mismo que el portátil"></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-both-dark.svg"><img src="../img/mode-both-light.svg" alt="El primer monitor enseña lo mismo que el portátil y el segundo un escritorio nuevo"></picture></td>
</tr>
<tr>
<td valign="top">Los monitores prestados son pantallas nuevas, junto a las que el equipo ya tiene.</td>
<td valign="top">Ves y manejas la pantalla que el equipo ya tiene, como en un escritorio remoto.</td>
<td valign="top">El monitor principal replica la pantalla y los demás la amplían.</td>
</tr>
</table>

## Capturas

<div align="center">

<picture><source media="(prefers-color-scheme: dark)" srcset="../img/connect-es-dark.png"><img width="100%" src="../img/connect-es-light.png" alt="Elegir la dirección y el modo, con un dibujo de cómo quedará la mesa"></picture>
<br><sub>Ves cómo quedará tu mesa antes de conectar</sub>
<br><br>

<picture><source media="(prefers-color-scheme: dark)" srcset="../img/session-es-dark.png"><img width="100%" src="../img/session-es-light.png" alt="Una sesión en marcha, con el aviso de que se usan la cámara y el micrófono"></picture>
<br><sub>Siempre sabes si la cámara o el micrófono están encendidos</sub>
<br><br>

</div>

La aplicación sigue el tema claro u oscuro del sistema y está disponible en español, inglés, portugués de Brasil, chino simplificado, chino tradicional (Taiwán), japonés, alemán, francés y ruso. Usa el idioma del sistema, y puedes elegir otro en Ajustes.

## Qué funciona en cada sistema

| | Windows 11 | KDE Plasma 6 | GNOME | macOS |
|---|:---:|:---:|:---:|:---:|
| Prestar monitores, teclado y ratón | ✅ | ✅ | ✅ | ✅ |
| Usar los de otro como pantallas nuevas | ✅ | ✅ | ✅ | ✅ |
| Replicar | ✅ | ✅ | ✅ | ✅ |
| Altavoces | ✅ | ✅ | ✅ | ✅ |
| Micrófono virtual | ✅ ¹ | ✅ | ✅ | — |
| Cámara virtual | ✅ | ✅ ² | ✅ ² | Solo visor |
| Portapapeles | ✅ | ✅ | ✅ | ✅ |

<sub>¹ **Micrófono en Windows:** necesita [VB-CABLE](https://vb-audio.com/Cable/), un controlador gratuito que se instala aparte.</sub><br>
<sub>² **Cámara en Linux:** necesita el módulo `v4l2loopback`. En Ubuntu, el paquete `.deb` lo recomienda, así que `apt` normalmente lo instala también. En Arch es opcional: instala `v4l2loopback-dkms`.</sub>

El [soporte experimental para Hyprland](../hyprland.md) se incluye desde la 0.4.0 en los paquetes de Arch Linux y Ubuntu 26.04. Requiere Hyprland 0.57.2 o posterior.

Se desarrolla en Arch Linux con Plasma 6, Ubuntu 24.04 y 26.04 con GNOME, y Windows 11. En Linux necesita Wayland. En Windows 10 (1809 o posterior) debería funcionar todo menos la cámara virtual, pero no se ha probado.

## ¿Pontella o un switch KVM?

| | Switch KVM | Pontella |
|---|:---:|:---:|
| Los mismos monitores, teclado y ratón para los dos equipos | ✅ | ✅ |
| Sin aparatos ni cables | ❌ | ✅ |
| Copiar y pegar entre equipos | ❌ | ✅ |
| Gratis y de código abierto | ❌ | ✅ |
| macOS | ✅ | Apple Silicon / Intel (0.4.0+), macOS 14+ |
| Imagen sin comprimir ni retraso añadido | ✅ | ❌ |

Para juegos rápidos, o para ver la BIOS, sigue siendo mejor un switch KVM. Pontella es para trabajar en un buen escritorio sin comprar uno ni mover cables.

## Instalar

Instala Pontella en **los dos** equipos. [Descarga la última versión](https://github.com/paell0/pontella/releases/latest) o [compílala tú](../../app/installers/README.es.md). Usa la misma versión en ambos.

**Windows**: ejecuta `Pontella-<versión>-Windows-x64-installer.exe`. Todavía no va firmado, así que SmartScreen avisará.

**Windows portable**: extrae todo el ZIP en una carpeta privada con permisos de escritura y abre `Pontella.exe`. Conserva `Data` al mover o actualizar la aplicación y no compartas esa carpeta. Puedes prestar monitores y duplicar Windows. Para ampliar el escritorio de Windows y registrar la cámara virtual necesitas el instalador completo.

**Ediciones portables para Linux y macOS**. Usa una carpeta privada con permisos de escritura. En Mac, extrae el ZIP de tu chip, mueve la carpeta completa antes de abrir la aplicación y concede los permisos en cada Mac. En Linux, usa el AppImage x86_64 en Ubuntu 22.04 o posterior, dale permiso de ejecución y ábrelo en Wayland. Para KDE y el soporte experimental de Hyprland usa la variante de Ubuntu 26.04 en esa versión. Los archivos de la 0.4.0 requieren la versión de Ubuntu indicada en el nombre. En KDE puede hacer falta instalar el paquete para controlar el equipo. La cámara virtual y la integración con el sistema requieren configuración local. No compartas `Data` y consérvala al actualizar manualmente. Si la carpeta del AppImage es de solo lectura y no contiene `Data`, Pontella usa `$XDG_DATA_HOME/pontella-appimage/Data` (normalmente `~/.local/share/pontella-appimage/Data`). Ese perfil se queda en el equipo. Para llevártelo, cópialo como `Data` junto al AppImage en una carpeta privada con permisos de escritura antes de abrirlo allí.

**macOS 14 o posterior, Apple Silicon / Intel (0.4.0+):** descarga el [DMG](https://github.com/paell0/pontella/releases/latest) o [compílalo tú](../macos.md#build-and-test). Ábrelo, arrastra **Pontella** a **Aplicaciones**, expulsa la imagen de disco y abre la aplicación. Permite la red local y las conexiones entrantes en una red de confianza. Todavía no va firmado por Apple, así que macOS bloqueará la primera apertura: autorízala en **Ajustes del Sistema → Privacidad y seguridad**.

- Para manejar el otro equipo desde el Mac, elige **Prestarle los míos**. Pulsa **Control + Opción + Esc** para volver al Mac y **Pasar a…** para retomar la sesión.
- Para manejar el Mac desde otro equipo, abre **Permisos del Mac**, autoriza Grabación de pantalla y Accesibilidad, cierra Pontella y vuelve a abrirla. Elige **Usar sus monitores** y **Replicar** o **Extender**.
- El sonido del Mac se sigue oyendo mientras se envía al otro equipo. La cámara remota se abre en una ventana que puedes capturar desde OBS.

**Ubuntu**
```bash
sudo apt install ./pontella_*.deb
```

**Arch Linux**
```bash
sudo pacman -U pontella-*.pkg.tar.zst
```

Para ver qué puede hacer tu equipo sin conectarte a nada (Linux):

```bash
pontella --comprobar
```

## Primeros pasos

1. **Abre Pontella en los dos equipos**, en la misma red. Cada uno aparece en la lista del otro. Si no aparece, escribe su dirección IP.
2. **Emparéjalos.** Comprueba que las dos pantallas enseñan las mismas seis cifras y acepta en las dos.
3. **Conecta.** Elige si quieres *usar sus monitores* o *prestarle los tuyos*, escoge el modo y acepta en el otro equipo.
4. **Cambia con los dos <kbd>Ctrl</kbd>.** Pulsa a la vez el izquierdo y el derecho para pasar el teclado y el ratón de un equipo al otro. En Mac, los dos <kbd>Ctrl</kbd> solo sirven para volver al Mac; usa **Pasar a…** para volver al otro equipo.

## Cómo funciona

```mermaid
flowchart LR
    subgraph L["Presta sus monitores"]
        direction TB
        M["Monitores y altavoces"]
        K["Teclado y ratón"]
        C["Cámara y micrófono"]
    end
    subgraph U["Los usa"]
        direction TB
        D["Pantallas virtuales o replicadas"]
        A["Tus programas"]
    end
    D == "vídeo H.264, sonido" ==> M
    K -- "pulsaciones y movimientos" --> A
    C -. "solo mientras se usan" .-> A
    L <-- "portapapeles" --> U
```

Lo que pesa va por conexiones TLS separadas, así que un archivo grande no frena el ratón. Las pantallas las crean KWin y Mutter en Linux, y [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver) en Windows. En Mac se usa ScreenCaptureKit para capturar la pantalla y VideoToolbox para el vídeo H.264. Los detalles están en el [protocolo](../../app/PROTOCOL.es.md).

## Seguridad y privacidad

- **TLS 1.3 con certificado en los dos lados.** Cada equipo crea su propia clave, que nunca sale de él.
- **Emparejado a prueba de intrusos.** Las seis cifras dependen de los dos certificados. Si alguien se pone en medio, los códigos no coinciden.
- **Solo conectan los equipos emparejados**, y se te pregunta cada vez salvo que digas lo contrario.
- **Manda quien está delante.** En cuanto tocas el ratón o el teclado del equipo que se está manejando, el otro no puede mover nada hasta que pasan 3 segundos. También puedes quitarle el ratón o el teclado con un clic y seguir usando los monitores.
- **La cámara y el micrófono están apagados** hasta que un programa los usa, y la ventana lo avisa en rojo.
- **Nada enorme sale sin querer.** Más de 100 MB o de 1000 archivos solo se envían si pulsas «Enviar», y con un clic cortas el portapapeles en los dos sentidos.
- **Las contraseñas no quedan en el historial del portapapeles** si tu gestor las marca como secretas.
- **Las actualizaciones van firmadas.** Pontella solo instala una versión nueva si pulsas «Actualizar» y su firma es buena, venga de donde venga.
- **Sin servidores, sin cuentas y sin telemetría.** Lo único que pregunta a internet es si hay una versión nueva, en GitHub, al abrirse, una vez al día, al terminar una sesión y cuando se lo pides. No envía nada tuyo, y las búsquedas automáticas se pueden quitar en el menú Ajustes.

En Mac, las actualizaciones son manuales y Pontella no comprueba si hay versiones nuevas.

Los equipos anuncian su nombre y su sistema en la red local para encontrarse. Pontella usa el puerto **47810**, TCP y UDP.

## Preguntas frecuentes

<details>
<summary><b>El otro equipo no aparece</b></summary>

Los dos tienen que estar en la misma red y con Pontella abierto. En Windows, la red tiene que estar marcada como *privada*: el instalador no abre el cortafuegos en las públicas. En Linux, el paquete configura `ufw` si está activo; con otro cortafuegos, abre el puerto 47810, TCP y UDP. También puedes emparejar escribiendo la dirección IP.
</details>

<details>
<summary><b>¿Sirve para usarlo por internet?</b></summary>

No está pensado para eso. Pontella busca y conecta equipos de la misma red y no tiene servidores intermedios.
</details>

<details>
<summary><b>¿En qué se diferencia de un escritorio remoto o de un KVM por software?</b></summary>

Un escritorio remoto enseña una pantalla que ya existe. Un KVM por software comparte el teclado y el ratón, pero no la imagen. Pontella hace las dos cosas y, además, puede convertir los monitores del otro equipo en pantallas nuevas.
</details>

<details>
<summary><b>El teclado no llega a algunas ventanas de Windows</b></summary>

Cuando el equipo que se maneja es Windows, el teclado y el ratón no llegan a las ventanas de administrador ni a la pantalla de bloqueo.
</details>

<details>
<summary><b>¿Funciona en X11 o en macOS?</b></summary>

En Linux necesita Wayland. La [versión para Mac](../macos.md) funciona con Apple Silicon / Intel (0.4.0+). En la guía se detallan los permisos y la puesta en marcha.
</details>

## Documentación

| | |
|---|---|
| [Aplicación](../../app/README.es.md) | Compilar, probar y situarse en el código |
| [Guía del Mac](../macos.md) | Instalación, permisos, dispositivos y diagnóstico |
| [Instaladores](../../app/installers/README.es.md) | Hacer los paquetes de cada sistema |
| [Protocolo](../../app/PROTOCOL.es.md) | Emparejado, sesiones, modos y canales |
| [Colaborar](../../CONTRIBUTING.md) | Avisar de un problema o proponer un cambio (en inglés) |
| [Seguridad](../../SECURITY.md) | Avisar de una vulnerabilidad en privado (en inglés) |
| [Cambios](../../CHANGELOG.md) | Qué trae cada versión (en inglés) |
| [Versión original](../../README.es.md) | La anterior, a la que sustituye esta |

El código, los comentarios y los mensajes de commit están en inglés; las traducciones de la interfaz están en [`app/i18n/`](../../app/i18n).

## Licencia

Copyright © 2026 [paell0](https://github.com/paell0)

Pontella es software libre con la [Licencia Pública General de GNU](../../LICENSE), versión 3 o, si lo prefieres, cualquier posterior (`GPL-3.0-or-later`). Puedes usarla, cambiarla y compartirla; si la distribuyes, modificada o no, tienes que dar el código con la misma licencia. No tiene garantía. Los componentes de terceros que van en el instalador de Windows conservan [sus propias licencias](../../app/installers/licenses/THIRD-PARTY.txt).

## Agradecimientos

El paquete de Mac incluye [estos componentes de terceros y sus licencias](../../app/macos/THIRD-PARTY.txt).

Pontella se apoya en [Qt](https://www.qt.io/), [FFmpeg](https://ffmpeg.org/), [OpenSSL](https://www.openssl.org/), [PipeWire](https://pipewire.org/), [KPipeWire](https://invent.kde.org/plasma/kpipewire), [v4l2loopback](https://github.com/v4l2loopback/v4l2loopback) y [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver).
