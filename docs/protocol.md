# Protocolo A5

> **Atribución:** el formato fue descrito públicamente por **Taxom / Maxim Pivovarov**
> en `https://github.com/Taxom/levoit-classic-300s-uart-protocol` bajo
> **CC BY-NC-SA 4.0**. Este documento lo cruza con el desensamblado de
> `Vesync-RTOS v3.0-831` y con las pruebas de host del componente.

## 1. Capa física

| Parámetro | Valor | Confianza |
|---|---|---|
| Interfaz | UART | **Alta** (parser/sender en firmware) |
| Velocidad | 9600 baudios | **Alta** (documentación y pruebas de terceros; pendiente de captura) |
| Formato | 8N1 | **Alta** (documentación) |
| Pines | GPIO16/17 (ESP32-SOLO) o GPIO18/19 (C3) | **Baja**; pendiente de continuidad |
| Nivel | 3.3 V en el ESP32; cabecera de 5 V con adaptación | **Baja**; pendiente de medición |

## 2. Trama

```
offset  byte        campo
0       0xA5        magic
1       type        tipo de trama
2       id          identificador de paquete
3       len_lo      longitud del payload, byte bajo
4       len_hi      longitud del payload, byte alto
5       checksum    checksum
6..     payload     len bytes
```

- Longitud total = `len + 6`.
- `len` es little-endian (`len_lo | len_hi << 8`).
- **Checksum:** `checksum = 0xFF - (suma de todos los demás bytes & 0xFF)`.
  La suma de **todos** los bytes de la trama, incluido el checksum, debe ser `0xFF`
  (módulo 256).

### Ejemplo

```
A5 22 01 05 00 90 01 00 A0 00 01
```

- `0xA5` magic
- `0x22` comando ESP→MCU
- `0x01` id
- `0x0005` longitud 5
- `0x90` checksum
- payload: `01 00 A0 00 01`

Suma de todos los bytes: `0xA5+0x22+0x01+0x05+0x00+0x90+0x01+0x00+0xA0+0x00+0x01`
= `0x1FF` → `0xFF` módulo 256. Correcto.

## 3. Tipos de trama

| Tipo | Nombre | Dirección | Uso |
|---|---|---|---|
| `0x22` | Comando | ESP → MCU | Comandos de control |
| `0x12` | Reply | MCU → ESP | ACK corto o respuesta de estado |
| `0x52` | NACK | MCU → ESP | Rechazo con código |
| `0x02` | Status | MCU → ESP | STATUS completo o evento corto |

- El comando y su reply comparten `id`.
- El `id` de `A5-02` **no** es un contador fiable; no se usa para emparejar.
- El MCU puede enviar `A5-02` espontáneos cuando el usuario toca los botones físicos.

## 4. ACK y NACK

### ACK corto

```
A5 12 <id> 04 00 <checksum> 01 <cmd_lo> <cmd_hi> 00
```

Ejemplo (ACK de power, id 1):

```
A5 12 01 04 00 76 01 00 A0 00
```

### NACK

```
A5 52 <id> 04 00 <checksum> 01 <cmd_lo> <cmd_hi> <code>
```

Códigos documentados:

| Código | Significado | Confianza |
|---|---|---|
| `0x34` | Valor/rango no soportado | **Media** (documentación de terceros) |
| `0x14` | Rechazo por estado/interlock | **Media** (documentación de terceros) |

## 5. STATUS completo (20 bytes)

Se recibe como `A5-12 len=20` (respuesta a `0x4084`) o como `A5-02 len=20`
(espontáneo). El payload es:

| Índice | Campo | Valores | Confianza |
|---:|---|---|---|
| 0 | Cabecera | `0x01` | **Alta** |
| 1 | Cabecera | `0x85` espontáneo / `0x84` reply a `0x4084` | **Alta** |
| 2 | Cabecera | `0x40` | **Alta** |
| 3 | Cabecera | `0x00` | **Alta** |
| 4 | Cabecera | `0x0D` | **Alta** |
| 5 | Cabecera | `0x00` | **Alta** |
| 6 | Cabecera | `0x01` | **Alta** |
| 7 | Encendido | `0`/`1` | **Alta** |
| 8 | Depósito retirado | `0`/`1` | **Alta** |
| 9 | Sin agua | `0`/`1` | **Alta** |
| 10 | Parada por objetivo activa | `0`/`1` | **Alta** |
| 11 | Pantalla | `0`/`0x64` | **Alta** |
| 12 | Nebulización activa | `0`/`1` | **Alta** |
| 13 | Humedad objetivo | `0..100` (el comando limita 30–80) | **Alta** |
| 14 | Humedad actual | `0..100` | **Alta** |
| 15 | Temperatura | `int8`, °C | **Alta** |
| 16 | Modo | `0` AUTO, `1` MANUAL, `2` SLEEP | **Alta** |
| 17 | Nivel | `0..9` (manual) | **Alta** |
| 18 | Luz nocturna | `0..100`; `0` Off, `50` Media, `100` Alta; valores intermedios aceptados | **Alta** |
| 19 | Error | `0` sin error; `0x01` E1 candidato; `0x02` E2 candidato | **Media** |

Ejemplo de STATUS (reply a `0x4084`):

```
A5 12 10 14 00 77 01 84 40 00 0D 00 01 00 00 00 00 64 00 2D 34 15 00 00 00 00
```

Decodificación:

- `power=0`
- `tank_removed=0`
- `water_empty=0`
- `target_stop=0`
- `display=0`
- `mist_active=0`
- `target=0x2D` = 45 %
- `current=0x34` = 52 %
- `temp=0x15` = 21 °C
- `mode=0` AUTO
- `level=0`
- `night_light=0`
- `error=0`

## 6. Eventos cortos `A5-02 len=5`

Formato: `01 XX D1 00 YY`.

| Bytes | Evento | Confianza |
|---|---|---|
| `01 02 D1 00 02` | Pulsación del botón de encendido ~5 s (pairing/reconnect) | **Alta** (documentación) |
| `01 02 D1 00 03` | Liberación tras ~5 s | **Alta** (documentación) |
| `01 03 D1 00 04` | Pulsación ~15 s (factory reset) | **Alta** (documentación) |

El componente sustituye el comportamiento de fábrica:

- 5 s + liberación → reinicio del ESP.
- 15 s → cancela el reinicio y arranca el AP de recuperación.

## 7. Secuencia de arranque en frío

Documentada y usada por el componente:

1. `01 6A A2 00 00` — timer icon OFF.
2. `01 84 40 00` — query status.
3. El MCU responde con `A5-12 len=20` (STATUS).
4. Varios `01 29 A1 00 01 00 00 00 00 00` — sync preamble.
5. El MCU puede enviar `A5-02` con el estado.

El componente envía **timer OFF** y **query status** al arrancar, y espera el primer
STATUS antes de permitir comandos de actuador.

## 8. Tiempos, reintentos y modo pasivo

| Parámetro | Valor por defecto | Notas |
|---|---|---|
| `status_interval` | 15 s | Consulta periódica del STATUS |
| `command_timeout` | 1500 ms | Espera de ACK/NACK |
| `max_retries` | 2 | Reintentos por comando |
| `status_timeout` | 45 s | Sin STATUS → enlace STALE → fail-safe |
| `passive_mode` | false | No transmite nada; solo escucha |

La cola de comandos del componente tiene 8 entradas y envía de uno en uno: el MCU a
9600 baudios no puede absorber ráfagas.

## 9. Comandos

La tabla completa, con payloads y ejemplos de trama, está en `commands.md`.

## 10. Grado de confianza

- **Confirmado en firmware:** magic, tipos, longitud LE, checksum, parser, sender,
  opcodes y payloads de las funciones `humidifier_uart_*`.
- **Confirmado por pruebas de host:** codificación/decodificación de las tramas de
  power, query, target, night light, display, manual, stop-at-target, timer y
  auto/sleep.
- **Pendiente de hardware:** pines, niveles, tiempos reales del MCU, códigos de error,
  semántica exacta de AUTO/SLEEP, comportamiento del display y del temporizador.
