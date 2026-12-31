# Protocolo de la aplicación común, versión 2

Es independiente del Pontella actual (puerto 47800): esta usa el **47810**, TCP para las conexiones y UDP para los anuncios.

**Identidad.** Cada equipo crea la primera vez una clave P-256 y un certificado firmado por él mismo. Lo identifica la huella SHA-256 del certificado, no el nombre ni la dirección. Se guarda en `pontella` (`~/.config`, `%LOCALAPPDATA%` o `~/Library/Preferences` en macOS).

**Anuncios.** Cada 2 s, un JSON a la red local: `pontella` (versión), `id` (8 bytes de la huella), `nombre`, `sistema` y `puerto`. Quien oye uno contesta con el suyo directamente a quien lo mandó, con `respuesta: true`: así basta con que el cortafuegos deje entrar en uno de los dos. No se comprueban: solo dicen a dónde llamar.

En anuncios y saludos, `sistema` admite `windows`, `linux`, `macos` y `android`. Solo sirve para mostrar el sistema. Las versiones que solo conocen Windows y Linux pueden mostrar un Mac o un visor Android como Linux. Se mantienen la versión del protocolo y el formato de los canales.

Un equipo `android` presta un monitor: descodifica H.264 Constrained Baseline, reproduce el sonido de quien usa y dibuja el cursor con un mensaje aparte. El teclado, el ratón, la cámara y el portapapeles se quedan en quien usa. Quien usa codifica Baseline para ese equipo y abre canales `video` y `sonido`. El visor lee el canal de vídeo en un hilo y descodifica en otro, para que un fotograma grande de una película no atasque el socket.

**Conexión.** TLS 1.3 con certificado en los dos lados. Mensajes: 1 byte de tipo, 4 de longitud (little endian) y los datos, 16 KB como mucho.

| Tipo | Sentido | Contenido |
|---|---|---|
| `H` | los dos | saludo en JSON: `version`, `nombre`, `sistema`, `puerto`; quien llama añade `quiere` (`emparejar` o `sesion`) y, para una sesión, `papel` (`prestar` o `usar`: lo que hace él) y `modo` (`extender`, `replicar` o `mixto`; si falta, `extender`) |
| `E` | quien llama | compromiso: SHA-256("pontella-compromiso" + su número) |
| `N` | los dos | número al azar de 32 bytes |
| `K` | los dos | el usuario confirma el código |
| `R` | llamado | sesión aceptada |
| `d` | presta → usa | sus monitores en JSON: `[{x, y, w, h}]`, el principal primero |
| `e` | usa → presta | lo que va a enseñar, con el mismo JSON: uno por cada `video`, en orden |
| `m`, `w` | presta → usa | ratón y rueda: dos enteros de 16 bits (120 por paso de rueda) |
| `b`, `k` | presta → usa | botón y tecla: código evdev de 16 bits y 1 byte (pulsar o soltar) |
| `t` | presta → usa | 1 byte: el teclado y el ratón pasan al otro (1) o vuelven (0) |
| `c` | usa → presta | 1 byte: qué deja manejar ahora, ratón (1) y teclado (2). Lo que no deja, lo ignora aunque llegue. Si falta, las dos cosas |
| `P`, `Q` | los dos | pulso cada segundo y su respuesta; 5 s sin nada y se corta |
| `X` | los dos | fin, con el motivo |

**Emparejar.** Llama `H E`, responde `H N`, y quien llamó enseña su `N`. El código son seis cifras de SHA-256("pontella-codigo" + huella de quien llama + huella del llamado + su número + el otro). Si alguien se pone en medio, las huellas cambian y el código no coincide; como el compromiso va antes de conocer el otro número, solo tiene una posibilidad entre un millón por intento. No se guarda nada hasta que los **dos** usuarios confirman. Tras cada intento entrante fallido se rechazan los siguientes durante 5 s, 10 s, 20 s… hasta 5 min, y una sesión de un equipo emparejado pasa delante de uno a medias.

**De dónde.** Solo se atiende a direcciones privadas (RFC 1918), de enlace local, compartidas (RFC 6598) o de las redes propias del equipo.

**Sesión.** Solo entre emparejados. Quien llama comprueba la huella antes de decir nada; el llamado pregunta al usuario, salvo que haya elegido no volver a preguntar a ese equipo para ese papel (prestar y usar se permiten por separado). Solo hay una conexión a la vez.
Si se corta sin querer, quien llamó lo intenta durante 30 s y el llamado no vuelve a preguntar durante un minuto.

**Modos.** En `extender`, quien usa crea una pantalla por cada monitor de `d`. En `replicar` enseña las que ya tiene, la principal primero, sin pasar de los monitores que hay en `d`. En `mixto` enseña su principal en el primero y crea pantallas para los demás. Salvo en `extender`, quien presta espera a `e` para saber cuántos monitores ocupar; los que sobren no los toca. El tamaño de la imagen puede cambiar a mitad (manda el H.264) y se encaja sin deformarla. Los movimientos del ratón van en píxeles de la imagen.

El Mac convierte localmente entre píxeles Retina y puntos de Quartz. Cuando elige replicar, envía `replicar` de forma explícita. Si falta `modo`, se sigue interpretando `extender`.

**Canales.** Lo que pesa va por conexiones aparte, para que nada frene a lo demás. Las abre quien llamó, con `H {version, quiere: "canal", tipo, n}`; solo se aceptan del equipo con el que hay sesión, y se contesta `R`. Si una se corta, la reabre quien la abrió; si el otro no comparte eso, la cierra. Mensajes de hasta 8 MB (110 en `portapapeles`).

| Canal | Tipo | Sentido | Contenido |
|---|---|---|---|
| `video`, `n` = monitor | `v` | usa → presta | 1 byte (¿imagen completa?) y H.264 Annex B; el color, si no lo dice, es BT.601 de rango limitado |
| | `p` | usa → presta | cursor en ese monitor: x e y en enteros de 16 bits y 1 byte (¿visible?). Se usa cuando quien presta dibuja el cursor |
| | `r` | presta → usa | pide una imagen completa |
| `sonido` | `s` | usa → presta | lo que suena: PCM de 16 bits, 48 kHz, estéreo |
| | `m` | usa → presta | 1 byte: abrir (1) o cerrar (0) el micrófono |
| | `n` | presta → usa | micrófono: PCM de 16 bits, 48 kHz, un canal |
| `camara` | `c` | usa → presta | 1 byte: encender o apagar |
| | `a` | usa → presta | ajustes en JSON |
| | `i` | presta → usa | H.264 Annex B |
| | `j` | presta → usa | JSON: `{error}`, o `{nueva, capacidades, valores, fabrica}` |
| `portapapeles` | `p` | los dos | 4 bytes con lo que mide el JSON, el JSON `{secreto, partes: [{tipo, largo}]}` y los datos seguidos; tipos `texto`, `html` y `png` |
| `portapapeles` | `t` | los dos | 1 byte: si comparte el portapapeles. Si no, ni manda ni acepta nada, tampoco archivos |
| `archivos` | | los dos | ver [Archivos](#archivos) |

Los nombres de los ajustes de la cámara son los de los navegadores (`brightness`, `exposureMode`…). Al conectar vale el portapapeles de quien presta. `secreto` avisa de que es una contraseña, para que no quede en el historial.

### Archivos

Archivos y carpetas copiados, por el canal `archivos`. Todos los mensajes empiezan por un número de envío de 4 bytes que pone quien envía.

| Mensaje | Quién | Contenido |
|---|---|---|
| `o` | envía | JSON `{n, nombre, bytes}`: cuántos se copiaron, cómo se llama el primero y cuánto ocupa todo |
| `b` | envía | un trozo de unos 128 KB |
| `y` | recibe | 8 bytes: lo escrito en su disco. Uno por trozo; quien envía nunca lleva más de 4 trozos por delante |
| `z` | envía | no hay más |
| `l` | recibe | todo está en su sitio |
| `x` | envía | lo cancela |
| `n` | recibe | no lo quiere; 1 byte: 1 cancelado, 2 no cabe, 3 no se ha podido guardar, 4 no comparte el portapapeles |

Los trozos juntos son una lista de fichas seguidas: 4 bytes con lo que mide el JSON, el JSON y, si es un archivo, su contenido. El JSON es `{ruta, largo, fecha}` (milisegundos desde 1970) o `{ruta, carpeta: true}`. Las rutas llevan `/`, y una carpeta va siempre antes que lo de dentro. No se siguen enlaces.

Quien recibe no se fía: arregla los nombres, no sale de su carpeta, no acepta más de lo anunciado y, si algo falla o se corta, borra lo que hubiera. Hasta 100 MB y 1000 elementos se envían al copiar; lo demás, cuando lo pide el usuario.
