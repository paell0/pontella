# Protocol, version 2

[← Back to the README](../README.md) · Spanish: [app/PROTOCOL.es.md](../app/PROTOCOL.es.md)

Port **47810**: TCP for connections, UDP for announcements. Field names and values are in Spanish on the wire.

The *lender* provides its monitors, keyboard and mouse. The *borrower* uses them.

## Identity

The first time it runs, each computer creates a P-256 key and a self-signed certificate. It is identified by the SHA-256 fingerprint of that certificate, not by name or address.

## Announcements

Every 2 seconds, each computer sends a JSON message to the local network with `pontella` (version), `id` (8 bytes of the fingerprint), `nombre` (name), `sistema` (system) and `puerto` (port). Whoever hears one replies directly to the sender with its own, marked `respuesta: true`, so it is enough for one of the two firewalls to let them in. Announcements are not verified: they only say where to call.

`sistema` is `windows`, `linux`, `macos` or `android` in both announcements and greetings. It is a display label. Peers that only recognize Windows and Linux may label a Mac or an Android viewer as Linux. The protocol version and channel formats stay the same.

An `android` peer lends one display. It decodes Constrained Baseline H.264, plays the borrower's sound, and draws the cursor from a separate message. Keyboard, mouse, camera and clipboard stay on the borrower. The borrower encodes Baseline for that peer and opens `video` and `sonido` channels. The viewer reads the video channel on one thread and decodes on another, so a large movie frame does not stall the socket.

## Connection

TLS 1.3 with a certificate on both sides. Each message is 1 byte of type, 4 bytes of length (little endian) and the data, 16 KB at most.

| Type | Direction | Contents |
|---|---|---|
| `H` | both | Greeting in JSON: `version`, `nombre`, `sistema`, `puerto`. The caller adds `quiere` (`emparejar` to pair, `sesion` for a session) and, for a session, `papel` (its own role: `prestar` to lend, `usar` to borrow) and `modo` (`extender`, `replicar` or `mixto`; `extender` if missing) |
| `E` | caller | Commitment: SHA-256("pontella-compromiso" + its number) |
| `N` | both | 32 random bytes |
| `K` | both | The user confirms the code |
| `R` | called | Session accepted |
| `d` | lender → borrower | Its monitors in JSON: `[{x, y, w, h}]`, main one first |
| `e` | borrower → lender | What it is going to show, in the same format: one per `video`, in order |
| `m`, `w` | lender → borrower | Mouse and wheel: two 16-bit integers (120 per wheel step) |
| `b`, `k` | lender → borrower | Button and key: 16-bit evdev code and 1 byte (press or release) |
| `t` | lender → borrower | 1 byte: keyboard and mouse go to the other computer (1) or come back (0) |
| `c` | borrower → lender | 1 byte: what it lets the other control right now, mouse (1) and keyboard (2). Anything else is ignored even if it arrives. Both, if missing |
| `P`, `Q` | both | Heartbeat every second and its reply; 5 s of silence ends the connection |
| `X` | both | End, with the reason |

## Pairing

```mermaid
sequenceDiagram
    participant A as Caller
    participant B as Called
    A->>B: H, E (commitment to its number)
    B->>A: H, N (its number)
    A->>B: N (reveals its number)
    Note over A,B: Both show the same six digits
    A->>B: K (user accepts)
    B->>A: K (user accepts)
    Note over A,B: Only now is anything saved
```

The code is six digits taken from SHA-256("pontella-codigo" + caller's fingerprint + called computer's fingerprint + its number + the other number). If someone gets in between, the fingerprints change and the codes don't match. Because the commitment comes before the other number is known, an attacker has a single one-in-a-million chance per attempt. After each failed incoming attempt, further ones are refused for 5 s, 10 s, 20 s… up to 5 min, and a session from a paired computer goes ahead of an unfinished pairing.

Only private (RFC 1918), link-local and shared (RFC 6598) addresses, or those on the computer's own networks, are served.

## Session

Only between paired computers, one at a time. The caller checks the fingerprint before saying anything. The called computer asks its user, unless they chose not to be asked again by that computer for that role (lending and borrowing are allowed separately). If the connection drops, the caller retries for 30 s, and the called computer doesn't ask again for one minute.

## Modes

- `extender`: the borrower creates a display for each monitor in `d`.
- `replicar`: it shows the ones it already has, main one first, up to the number of monitors in `d`.
- `mixto`: it shows its main display on the first monitor and creates displays for the rest.

Except in `extender`, the lender waits for `e` to know how many monitors to cover, and leaves the others alone. The picture may change size midway (the H.264 stream decides) and is fitted without distortion. Mouse movement is in picture pixels.

The Mac converts between Retina pixels and Quartz points locally. It sends `replicar` explicitly when starting a new mirrored session. A missing `modo` still means `extender`.

## Channels

Heavy data uses separate connections, so nothing holds up the rest. The original caller opens them with `H {version, quiere: "canal", tipo, n}`. They are only accepted from the computer in the current session, and answered with `R`. If one drops, whoever opened it opens it again. If the other side doesn't share that, it closes it. Messages are up to 8 MB (110 MB for `portapapeles`).

| Channel | Type | Direction | Contents |
|---|---|---|---|
| `video`, `n` = monitor | `v` | borrower → lender | 1 byte (full picture?) and H.264 Annex B. Unless stated, colour is limited-range BT.601 |
| | `p` | borrower → lender | Cursor on that monitor: x and y as 16-bit integers, then 1 byte (visible?). Used when the lender draws the cursor itself |
| | `r` | lender → borrower | Asks for a full picture |
| `sonido` (sound) | `s` | borrower → lender | What is playing: 16-bit PCM, 48 kHz, stereo |
| | `m` | borrower → lender | 1 byte: open (1) or close (0) the microphone |
| | `n` | lender → borrower | Microphone: 16-bit PCM, 48 kHz, mono |
| `camara` (camera) | `c` | borrower → lender | 1 byte: on or off |
| | `a` | borrower → lender | Settings in JSON |
| | `i` | lender → borrower | H.264 Annex B |
| | `j` | lender → borrower | JSON: `{error}`, or `{nueva, capacidades, valores, fabrica}` |
| `portapapeles` (clipboard) | `p` | both | 4 bytes with the size of the JSON, the JSON `{secreto, partes: [{tipo, largo}]}` and the data in sequence. Types: `texto`, `html` and `png` |
| `portapapeles` | `t` | both | 1 byte: whether it shares the clipboard. If not, it neither sends nor accepts anything, files included |
| `archivos` (files) | | both | see [Files](#files) |

Camera settings use the same names as web browsers (`brightness`, `exposureMode`…). On connecting, the lender's clipboard wins. `secreto` marks a password, so that it stays out of clipboard history.

### Files

Copied files and folders use the `archivos` channel. Every message starts with a 4-byte transfer number chosen by the sender.

| Message | From | Content |
|---|---|---|
| `o` | sender | JSON `{n, nombre, bytes}`: how many items were copied, the name of the first one and the total size |
| `b` | sender | A chunk of about 128 KB |
| `y` | receiver | 8 bytes: how much is written to its disk. One per chunk; the sender never gets more than 4 chunks ahead |
| `z` | sender | That was all |
| `l` | receiver | Everything is in place |
| `x` | sender | Cancelled |
| `n` | receiver | Refused; 1 byte: 1 cancelled, 2 not enough space, 3 could not be saved, 4 not sharing the clipboard |

Together, the chunks are a list of entries: 4 bytes with the size of the JSON, the JSON and, for a file, its content. The JSON is `{ruta, largo, fecha}` (path, size, milliseconds since 1970) or `{ruta, carpeta: true}` (a folder). Paths use `/`, and a folder always comes before what is inside it. Links are not followed.

The receiver trusts nothing: it cleans up names, never leaves its own folder, accepts no more than announced and, if anything fails or drops, deletes what it had. Up to 100 MB and 1000 items are sent as soon as they are copied; anything else, when the user asks.
