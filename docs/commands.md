# Tabla de comandos A5

Los ejemplos usan `id=1`; en el componente el `id` se incrementa por comando y se
comparte con el ACK/reply. El checksum se calcula automáticamente con
`tools/protocol_decoder.py`.

## Comandos de control

| Comando | Código | Payload | Ejemplo de trama | Respuesta esperada | Efecto en el STATUS | Confianza |
|---|---|---|---|---|---|---|
| Power | `0xA000` | `00` off / `01` on | `A5 22 01 05 00 90 01 00 A0 00 01` | ACK corto | Byte 7 | **Alta** |
| Humedad objetivo | `0xA2E8` | `00 TT` (30–80) | `A5 22 01 06 00 6F 01 E8 A2 00 00 37` (55 %) | ACK corto | Byte 13 | **Alta** (trama); **no usado por el componente** (ver nota) |
| Luz nocturna | `0xA003` | `01 BB` (0–100; 0=Off, 50=Media, 100=Alta) | `A5 22 01 06 00 5A 01 03 A0 00 01 32` (50 %) | ACK corto | Byte 18 | **Alta**; valores intermedios aceptados |
| Pantalla | `0xA105` | `00` off / `64` on | `A5 22 01 05 00 27 01 05 A1 00 64` | ACK corto; NACK `0x34` con valores intermedios | Byte 11 | **Alta** (ON/OFF); **media** (NACK) |
| Modo manual / nivel | `0xA260` | `00 01 LL` (1–9) | `A5 22 01 07 00 27 01 60 A2 00 00 01 05` (nivel 5) | ACK corto | Bytes 16/17 | **Alta** |
| Modo AUTO | `0x4080` | `TT LL HH 09 05 01`, `LL=TT-5`, `HH=TT+5` | `A5 22 01 0A 00 D6 01 80 40 00 2D 28 32 09 05 01` (45 %) | ACK corto | Byte 16 | **Alta** (payload); **media** (semántica de `09 05 01`) |
| Modo SLEEP | `0x4082` | `TT LL HH 09 05 01` | `A5 22 01 0A 00 D4 01 82 40 00 2D 28 32 09 05 01` (45 %) | ACK corto | Byte 16 | **Alta** (payload); **media** (semántica) |
| Parar al alcanzar objetivo | `0xA5E5` | `00` off / `01` on | `A5 22 01 05 00 A6 01 E5 A5 00 01` | ACK corto | Byte 10 | **Alta** |
| Icono de temporizador | `0xA26A` | `00` off / `01` on | `A5 22 01 05 00 24 01 6A A2 00 01` | ACK corto | Sin byte propio; icono del display | **Alta** (comando); **media** (temporizador local) |
| Consultar estado | `0x4084` | — | `A5 22 01 04 00 6E 01 84 40 00` | `A5-12 len=20` (STATUS) | Todo el STATUS | **Alta** |
| Sync preamble | `0xA129` | `01 00 00 00 00 00` | `A5 22 04 0A 00 5E 01 29 A1 00 01 00 00 00 00 00` | ACK corto | — | **Alta** (comando); **baja** (propósito) |

> **Humedad objetivo en el componente (v0.2.0):** el firmware original no usa
> `0xA2E8` para los cambios de objetivo del usuario. En AUTO y SLEEP el objetivo
> viaja en el comando de modo (`0x4080`/`0x4082`) con la banda `TT LL HH 09 05 01`.
> El componente sigue esa ruta. El `number` **acepta y guarda** el objetivo en
> cualquier modo; si el aparato está apagado o en MANUAL no envía nada al MCU y lo
> aplica al encender o al pasar a AUTO/SLEEP. `0xA2E8` queda documentado como
> comando de bajo nivel, pero no se envía desde el `number`. La restricción de
> MANUAL/apagado está respaldada por las cadenas del firmware original, no por una
> traza física propia.

> **Luz nocturna en el componente (v0.3.0):** el manual oficial indica que el
> botón físico cicla **50 %, 100 % y Off**. El `select` `night_light_mode`
> expone esos tres presets (Apagada/Media/Alta) y envía `0xA003` con `00`, `32`
> o `64`. La entidad `light` sigue disponible para cualquier brillo 0–100; el
> firmware original no cuantiza el byte y el MCU acepta valores intermedios.

## Comandos de fábrica no expuestos

Estos comandos existen en el firmware, pero el componente **no** los usa porque su
efecto no está suficientemente verificado o es peligroso:

| Comando | Código | Payload | Notas |
|---|---|---|---|
| Production result | `0xD004` | 3 args | Probablemente solo para fábrica |
| Production progress | `0xD005` | 2 args | Probablemente solo para fábrica |
| UART test | `0xD101` | 1 arg | Prueba de comunicación |
| Reboot MCU | `0xD007` | 2 args | **No exponer**: reinicia el MCU secundario |

## Respuestas

### ACK corto

```
A5 12 <id> 04 00 <checksum> 01 <cmd_lo> <cmd_hi> 00
```

Ejemplo para power (`0xA000`), id 1:

```
A5 12 01 04 00 76 01 00 A0 00
```

### NACK

```
A5 52 <id> 04 00 <checksum> 01 <cmd_lo> <cmd_hi> <code>
```

- `0x34`: valor/rango no soportado.
- `0x14`: rechazo por estado/interlock.

### STATUS completo

```
A5 12 <id> 14 00 <checksum> 01 84 40 00 0D 00 01 ... (20 bytes)
```

El componente acepta tanto `0x84` (reply) como `0x85` (espontáneo) en el byte 1.

## Eventos del MCU

| Bytes | Evento | Acción del componente |
|---|---|---|
| `01 02 D1 00 02` | Pulsación ~5 s | Espera liberación; si llega `03`, reinicia el ESP |
| `01 02 D1 00 03` | Liberación tras ~5 s | Reinicia el ESP si estaba el flag de 5 s |
| `01 03 D1 00 04` | Pulsación ~15 s | Cancela el reinicio y arranca el AP de recuperación |

## Notas de implementación

- El componente **no** usa `humidifier:`; los comandos se exponen mediante switch,
  number, select, light y button.
- La cola serializa los comandos: no se envía el siguiente hasta recibir ACK/NACK o
  agotar el timeout.
- `query_status` se confirma con el STATUS de 20 bytes, no con un ACK corto.
- El temporizador se cuenta en el ESP; el MCU solo muestra el icono.
- Las horas de funcionamiento se cuentan en el ESP y se persisten con `preferences`.
- El modo pasivo no transmite ningún comando.
