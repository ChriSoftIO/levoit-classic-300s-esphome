# Máquina de estados y sincronización

## 1. Parser A5

El parser es incremental: consume bytes uno a uno y avanza por estados.

```
MAGIC → TYPE → ID → LEN_LO → LEN_HI → CHECKSUM → PAYLOAD → (dispatch) → MAGIC
```

| Estado | Qué hace |
|---|---|
| `MAGIC` | Busca `0xA5`; descarta bytes basura |
| `TYPE` | Guarda el tipo (`0x22`, `0x12`, `0x52`, `0x02`) |
| `ID` | Guarda el id |
| `LEN_LO` | Guarda la longitud baja |
| `LEN_HI` | Guarda la longitud alta; valida `<= 64` |
| `CHECKSUM` | Guarda el checksum |
| `PAYLOAD` | Acumula `len` bytes |
| — | Al completar, valida el checksum y despacha por tipo |

Si un frame se queda a medias más de 100 ms, se cuenta `rx_timeouts` y se vuelve a
`MAGIC`.

El `loop()` comprueba `available() > 0` antes de llamar a `read_byte()`: la
implementación de `UARTComponent::read_byte()` espera hasta 100 ms si no hay byte,
y sin esa comprobación el componente bloquearía el bucle en cada iteración.

## 2. Despacho por tipo

| Tipo | Acción |
|---|---|
| `0x22` | Comando (no debería llegar al ESP; se cuenta como desconocido) |
| `0x12` | ACK corto o reply de estado |
| `0x52` | NACK; se cuenta y se limpia el comando pendiente |
| `0x02` | STATUS de 20 bytes o evento corto de 5 bytes |

### `0x12` (reply)

- Si el payload tiene 20 bytes → `handle_status_payload_`.
- Si tiene 4 bytes → ACK corto; se compara el id con `pending_packet_id_` y el
  comando con `pending_command_`; si coincide, se limpia el pendiente.
- Otro tamaño → `unknown_frames`.

### `0x52` (NACK)

- Se cuenta `nacks`.
- Se registra el código.
- Se limpia el pendiente (no se reintenta un NACK: el MCU ha rechazado el comando).

### `0x02` (status/event)

- 20 bytes → STATUS.
- 5 bytes → evento corto de botón.
- Otro tamaño → `unknown_frames`.

## 3. Cola de comandos

```
send_command_() → queue_tail_ (ring de 8)
loop() → send_next_queued_() si no hay pending_
send_payload_() → write_frame_() → pending_ = true
ACK/NACK/timeout → clear_pending_() → siguiente
```

- La cola tiene 8 entradas; cada una guarda comando, longitud y payload.
- Si la cola está llena, el comando se descarta con un warning.
- `queue_contains_()` evita duplicar `query_status`.
- `send_next_queued_()` no envía si hay un `pending_`.
- Un comando pendiente se reintenta hasta `max_retries`; luego se cuenta
  `command_timeouts` y se libera la cola.

## 4. Comandos pendientes y timeouts

| Campo | Significado |
|---|---|
| `pending_` | Hay un comando esperando ACK/NACK |
| `pending_packet_id_` | Id del comando pendiente |
| `pending_command_` | Código A5 del comando pendiente |
| `pending_payload_` | Payload para reintentar |
| `pending_since_ms_` | Marca de tiempo del envío |
| `retry_count_` | Reintentos realizados |

- `command_timeout` por defecto: 1500 ms.
- `max_retries` por defecto: 2.
- En cada reintento se genera un **nuevo id** y se actualiza `pending_packet_id_`.
- `query_status` se confirma con el STATUS de 20 bytes; no espera ACK corto.

## 5. Estado de comunicación

| Estado | Condición | Efecto |
|---|---|---|
| `NO_DATA` | Aún no ha llegado ningún STATUS | Sin fail-safe; lockout de actuadores |
| `OK` | STATUS reciente (< `status_timeout`) | Operación normal |
| `STALE` | Sin STATUS durante `status_timeout` | Se envía fail-safe power OFF |
| `PASSIVE` | `passive_mode: true` | No transmite; solo escucha |

- `update_comm_state_()` se ejecuta cada segundo.
- `send_fail_safe_()` envía `power OFF` una sola vez (`fail_safe_sent_`).
- Al recibir un STATUS nuevo se limpia `fail_safe_sent_`.

## 6. Arranque

```
setup()
  ├─ carga run_hours de preferences
  ├─ publica versión del componente
  ├─ si passive_mode: publica PASSIVE y termina
  ├─ set_timer_logo(false)
  ├─ request_status()
  └─ last_status_request_ms_ = millis()
```

- **Lockout:** `send_command_()` rechaza cualquier actuador antes de
  `got_first_status_`; solo permite `query_status`, `timer_logo`, `sync_preamble`
  y `power OFF`.
- `set_power(true)` también comprueba `got_first_status_` y bloquea el encendido.
- El primer STATUS se registra con `First status: ...` y habilita los actuadores.

## 7. Sincronización de entidades

- El hub publica el estado tras cada STATUS (`publish_status_()`).
- Los callbacks `add_on_status_callback` actualizan switch, number, select y light.
- Los cambios desde Home Assistant llaman a `set_power`, `set_mode`, etc.; el valor
  autoritativo llega en el siguiente STATUS.
- El light usa `remote_values` (valor objetivo) y `last_sent_percent_` para no enviar
  un comando por cada paso de transición.
- Los botones físicos del aparato cambian el estado sin comando del ESP; el componente
  escucha siempre los `A5-02` y actualiza las entidades.

## 8. Temporizador

- `set_timer_minutes(n)`:
  - `n=0` → apaga el icono y cancela.
  - `n>0` → guarda `timer_end_ms_`, activa `timer_active_` y enciende el icono.
- `check_timer_()` se ejecuta en cada `loop()`:
  - Si `millis() >= timer_end_ms_` → `set_power(false)` y apaga el icono.
- El MCU **no** cuenta la duración; solo muestra el icono.
- Rango del componente: 0–720 minutos.

## 9. Horas de funcionamiento

- `run_hours_` se incrementa mientras `power_state_` es true.
- Se persiste en `preferences` (`0x4C65766F`).
- `reset_maintenance_counter()` pone el contador a 0 y lo guarda.
- No está confirmado si el MCU mantiene su propio contador; el componente usa el suyo.

## 10. Modos

| Modo | Comando | Payload |
|---|---|---|
| AUTO | `0x4080` | `TT LL HH 09 05 01`; `LL=TT-5`, `HH=TT+5` |
| MANUAL | `0xA260` | `00 01 LL`; nivel 1–9 |
| SLEEP | `0x4082` | `TT LL HH 09 05 01` |

- `set_mode()` envía primero `sync_preamble` (`0xA129`).
- El cambio de humedad objetivo del `number` también envía `sync_preamble` y
  después `0x4080`/`0x4082` con la banda; no usa `0xA2E8` en AUTO/SLEEP.
- El componente guarda `auto_target_`, `manual_level_` y `sleep_target_` para
  reutilizarlos al cambiar de modo.
- Si el aparato está apagado, en MANUAL, sin agua o aún no ha llegado el primer
  STATUS, el cambio de objetivo **se guarda** en `desired_target_humidity_`; el
  `number` muestra ese valor deseado. En MANUAL o apagado no se envía nada al MCU.
- Al encender (si el modo es AUTO/SLEEP) o al pasar a AUTO/SLEEP, se envía el
  objetivo guardado con `sync_preamble` + `0x4080`/`0x4082`.
- El sensor `target_humidity` del hub muestra el valor **reportado** por el MCU
  (`p[13]`), no el deseado; un NACK restaura el deseado al reportado.
- La semántica exacta de los bytes `09 05 01` no está decodificada.

## 11. Luz nocturna

| Preset | Valor `0xA003` | STATUS `p[18]` |
|---|---|---|
| Apagada | `00` | `0x00` |
| Media | `32` | `0x32` |
| Alta | `64` | `0x64` |

- El botón físico del aparato cicla **Media → Alta → Apagada** (manual oficial).
- El MCU acepta también valores intermedios 0–100; la entidad `light` los envía
  tal cual y el firmware no los cuantiza.
- El `select` `night_light_mode` ofrece los tres presets; al recibir un STATUS,
  publica el preset más cercano: `0` → Apagada, `1–50` → Media, `51–100` → Alta.
- El cambio desde el selector envía `0xA003` y publica el índice de forma
  optimista; el STATUS siguiente confirma el nivel real.
- El ejemplo no declara la plataforma `light`; el selector es el control
  principal. La plataforma sigue disponible para brillo libre si se declara.
