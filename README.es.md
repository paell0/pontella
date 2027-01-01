# Puente: los monitores, el teclado, el ratón y la cámara del PC

Son dos programas. En Arch, `tahoe-puente` (servicio de usuario) espera en el puerto 47800. En el PC, `Puente.exe` tiene el botón Conectar.

- **Pantallas**: KWin crea una pantalla virtual por monitor; se comprimen en H.264 con la gráfica Intel y Windows las descomprime con la suya. La colocación se recuerda en `~/.config/tahoe/puente/sitio.json`.
- **Teclado y ratón**: van por posición física; la distribución la pone Arch. Los dos Ctrl a la vez cambian entre Arch y Windows, y el puntero de Arch pasa a la pantalla del portátil (o vuelve al monitor principal) para que el trackpad no mueva uno que no se ve.
- **Cámara**: `/dev/video10` (v4l2loopback). La de verdad solo se enciende mientras algo en Arch la usa.
- **Aplicación Cámara** (vive en `arch-tahoe`, `camara/`): vista previa, fotos (`Imágenes/Cámara`), vídeo (`Vídeos/Cámara`) y ajustes. Habla con `tahoe-puente` por D-Bus (`org.tahoe.Puente`, `/Camara`) porque lo dice `~/.config/tahoe/camara-externa`: brillo, exposición o enfoque se cambian en la cámara de verdad; el zoom y el blanco y negro los hace `tahoe-puente`, así que valen en todas las aplicaciones. Se guardan en `~/.config/tahoe/puente/camara.json`.
- **Sonido**: «Altavoces del PC» y «Micrófono del PC» son dispositivos de PipeWire que solo existen con la conexión abierta. La primera vez se ponen como predeterminados; después se respeta lo que se elija. El micrófono del PC solo se abre mientras algo lo escucha, y con el eco quitado.
- **Portapapeles**: uno solo para los dos equipos (texto con formato, imágenes y archivos de hasta 100 MB en total). Lo que un gestor de contraseñas marca como secreto pasa marcado, así que no queda en los historiales. Los archivos se dejan un día en `~/.cache/tahoe-puente/portapapeles` y `%LOCALAPPDATA%\Puente\portapapeles`.
- **Seguridad**: TLS 1.3 con certificado en los dos lados (`certificates.sh`). La clave que los firmó se borra: para otro PC hay que volver a crear la pareja.
- Mientras está conectado, el portátil no se suspende y el wifi no ahorra (`tahoe-wifi`).
- En el PC: `%LOCALAPPDATA%\Puente` (programa, certificados y `puente.log`).
- Instalar: `./install-arch.sh` y, como root, `./install-system.sh`.
