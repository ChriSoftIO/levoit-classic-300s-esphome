# Informe de ingeniería inversa — Levoit Classic 300S

**Versión del componente:** `0.3.0`
**Fecha:** 2026-12-01
**Autor:** Christopher / chrisoft.io (análisis realizado con Hermes + REA)
**Estado:** prototipo compilado y validado en host; primera prueba física básica realizada; pendiente captura UART y verificación completa.

> Este informe distingue de forma expresa entre **confirmado** (evidencia en el
> firmware o en pruebas reproducidas), **deducido** (conclusión razonable sin
> verificación directa) y **pendiente** (requiere hardware, captura UART o
> mediciones). No se ha flasheado el aparato ni se han modificado eFuses.

## 1. Resumen ejecutivo

El Levoit Classic 300S no es un dispositivo controlado directamente por el ESP32.
El ESP32 actúa como **módulo de comunicaciones** y habla por UART con un
microcontrolador secundario (identificado en la documentación de terceros como
SinOne **SC92F84A**), que gobierna el transductor ultrasónico, el ventilador, el
display, los botones y las protecciones. El protocolo es propietario, conocido
como **A5**, con tramas `A5 <tipo> <id> <len_lo> <len_hi> <checksum> <payload>`.

El firmware original es **Vesync-RTOS v3.0-831-ge75d2533b**, compilado el
26/06/2023 sobre ESP-IDF/FreeRTOS. La app activa está en `ota_1` (`0x190000`). El
bootloader es una imagen ESP-IDF v4.2.2 en `0x1000`, con hash válido y sin bloque
de firma Secure Boot; la app es texto plano, lo que descarta Flash Encryption en
este dump (los eFuses siguen pendientes de lectura).

Se ha implementado un componente externo de ESPHome, `levoit_classic_300s`, que
reemplaza la lógica del ESP32 original: parser A5, cola de comandos, ACK/NACK,
reintentos, timeouts, modo pasivo, lockout de arranque, bloqueo por agua/depósito
y fail-safe. El componente compila para ESP32 y pasa pruebas de host contra un
simulador del MCU. **No se ha validado en hardware real.**

## 2. Metodología

1. **Identificación del dump:** 4 MiB, SHA-256
   `5fdd9e276bf1c78981d05eedda495a1ef3aeba4ec504aa8542e48eeb4b4fe403`.
2. **Particiones:** tabla en `0x8000`; extracción de `nvs`, `otadata`, `phy_init`,
   `ota_0`, `ota_1`, `usercfg`, `historydata` y `log`.
3. **App activa:** `ota_1`, `Vesync-RTOS_v3.0-831-ge75d2533b`.
4. **REA/Ghidra:** reconstrucción de un ELF32 Xtensa con 5 segmentos; inventario de
   **6977 procedimientos** y **4015 cadenas**.
5. **Desensamblado:** el decompilador de Ghidra 12.2 no es utilizable con este
   firmware (módulo Xtensa sin windowed ABI → `halt_baddata`). El análisis
   semántico se hizo con el `objdump` oficial de Espressif
   (`xtensa-esp-elf-objdump` 2.43.1, toolchain `esp-14.2.0_20241119`) sobre
   `irom.bin` con `--adjust-vma=0x400d0020`.
6. **Referencias cruzadas:** las `xrefs` de REA salen vacías por la doble
   indirección `l32r → pool IROM (0x40148xxx) → puntero DROM (0x3f41xxxx)`. Se
   escribió un escáner propio (`tools/xtensa_scan.py`) para resolverlas.
7. **Protocolo:** contraste entre el firmware, la documentación pública A5
   (Taxom / Maxim Pivovarov, CC BY-NC-SA 4.0) y el componente de referencia de
   alray31 (solo diseño de entidades).
8. **Implementación:** componente externo ESPHome 2026.11.1, herramientas Python,
   simulador del MCU, tests C++/Python y tests de integración host.

## 3. Firmware

### 3.1. Dump y particiones

| Partición | Offset | Tamaño | Uso |
|---|---:|---:|---|
| `nvs` | `0x009000` | `0x4000` | Configuración NVS |
| `otadata` | `0x00D000` | `0x2000` | Selección OTA |
| `phy_init` | `0x00F000` | `0x1000` | Calibración PHY |
| `ota_0` | `0x010000` | `0x180000` | App OTA 0 |
| `ota_1` | `0x190000` | `0x180000` | App OTA 1 (activa) |
| `usercfg` | `0x310000` | `0x20000` | Configuración de usuario (no analizada) |
| `historydata` | `0x330000` | `0x40000` | Histórico (no analizado) |
| `log` | `0x370000` | `0x10000` | Log (no analizado) |

### 3.2. Bootloader y seguridad

| Dato | Valor | Confianza |
|---|---|---|
| Offset | `0x1000` | Confirmado |
| Segmentos | 3 | Confirmado |
| Longitud | `0x4260` | Confirmado |
| Entry | `0x40080620` | Confirmado |
| SHA-256 embebido | `99ce8426e53924e2ee9ce0ad75764f8468adf8df50eee6f9e62b4b45567e7de0` | Confirmado |
| SDK | ESP-IDF v4.2.2 | Confirmado por cadenas de Jenkins |
| Firma Secure Boot | No encontrada; región posterior al hash `0xFF` | Confirmado en el dump; eFuses pendientes |
| Flash Encryption | No evidente; app `ota_1` en texto plano y hash válido | Confirmado en el dump; eFuses pendientes |

La app `ota_1` tiene longitud de imagen `0x141b90` y SHA-256 embebido
`172ec38507ba8f37d2414c487568d555a94667b69fcd2ce47321561ffcbc4e84` en
`0x2d1b90`.

### 3.3. App activa

| Dato | Valor |
|---|---|
| Partición | `ota_1` (`0x190000`) |
| SHA-256 | `7fe8c0107f92ea2aaff90d3233d769d09168af4301c0c5f51c1c0866316dd799` |
| Versión | `Vesync-RTOS_v3.0-831-ge75d2533b` |
| Build | 26/06/2023 |
| Host de fábrica | `humidifierClassic300s.eu.factory.vesync.com` |
| Framework | ESP-IDF / FreeRTOS (Vesync-RTOS) |
| Segmentos | DROM `0x3f400020` (`0x283d0`), DRAM `0x3ffbdb60` (`0x37fc`), IRAM `0x40080000` (`0x441c`), IROM `0x400d0020` (`0xf71f8`), IRAM2 `0x4008441c` (`0x1a4fc`) |
| Entry | `0x40081048` |

## 4. Hardware

### 4.1. Arquitectura

```
220 V → fuente → 5 V/3.3 V
                 │
        ┌────────┴────────┐
        │                 │
   ESP32 (Wi-Fi)      SC92F84A (MCU)
        │                 │
   UART A5 9600 8N1 ─────┘
                          ├── transductor ultrasónico
                          ├── ventilador
                          ├── display AiP650E
                          ├── botones táctiles
                          ├── LEDs
                          └── sensores de agua/depósito
```

### 4.2. Componentes

| Elemento | Información | Confianza |
|---|---|---|
| ESP32 | Módulo `esp32dev`; variante exacta sin confirmar (¿SOLO-1C? ¿C3-SOLO-1?) | Deducido |
| MCU secundario | SinOne SC92F84A | Deducido (documentación de terceros) |
| Display | AiP650E | Deducido (documentación de terceros) |
| Sensor de humedad/temperatura | Integrado en el MCU o conectado a él | Pendiente |
| Sensor de nivel de agua | Detección por el MCU | Pendiente |
| Sensor de depósito | Detección por el MCU | Pendiente |
| Transductor ultrasónico | Controlado por el MCU; el ESP solo envía comandos A5 | Deducido (sin medición) |
| Ventilador | Controlado por el MCU; el ESP solo envía comandos A5 | Deducido (sin medición) |
| Botones | Táctiles, gestionados por el MCU; eventos A5 de 5 s/15 s | Confirmado por los eventos |
| Zumbador | No identificado | Pendiente |

### 4.3. GPIO

La tabla completa está en `docs/gpio_mapping.md`. **Todas las filas tienen
confianza baja**: los pines UART (GPIO16/17 para ESP32-SOLO, GPIO18/19 para
ESP32-C3) proceden de documentación de terceros, no de mediciones ni del firmware.
No se debe asumir el pinout sin continuidad y captura UART.

Se localizó una implementación de `uart_set_pin` en `0x40132364` (valida pines y
llama a `gpio_matrix_out/in`), pero **no se encontró ninguna llamada ni puntero a
esa función** en el dump; la configuración de pines pudo hacerse en ROM o usar los
pines por defecto. Por tanto, el pinout sigue pendiente.

## 5. Protocolo A5

### 5.1. Capa física

| Dato | Valor | Confianza |
|---|---|---|
| Interfaz | UART | Confirmado por el firmware |
| Velocidad | 9600 baudios | Deducido (documentación y firmware) |
| Formato | 8N1 | Deducido |
| Pines | GPIO16 RX / GPIO17 TX (SOLO) o GPIO18/19 (C3) | Pendiente |
| Niveles | 3.3 V / 5 V con adaptación | Pendiente |

### 5.2. Trama

```
0xA5 | type | id | len_lo | len_hi | checksum | payload[len]
```

- Total = `len + 6`.
- Checksum = `0xFF - (suma del resto & 0xFF)`; la suma total es `0xFF`.
- Tipos: `0x22` comando ESP→MCU, `0x12` reply/ACK/status reply, `0x52` NACK,
  `0x02` STATUS completo (20 B) o evento corto (5 B).
- Comando y reply comparten `id`.
- NACK: `0x34` valor/rango no soportado, `0x14` rechazo por estado/interlock.
- Timeout de frame incompleto: 100 ms.

### 5.3. STATUS de 20 bytes

| Índice | Campo | Valores |
|---:|---|---|
| 0 | fijo | `0x01` |
| 1 | fijo | `0x85` (reply a `01 84 40`: `0x84`) |
| 2 | fijo | `0x40` |
| 3 | fijo | `0x00` |
| 4 | fijo | `0x0D` |
| 5 | fijo | `0x00` |
| 6 | fijo | `0x01` |
| 7 | power | `0x00`/`0x01` |
| 8 | tank removed | `0x00`/`0x01` |
| 9 | water empty | `0x00`/`0x01` |
| 10 | stop at target | `0x00`/`0x01` |
| 11 | display | `0x00`/`0x64` |
| 12 | mist active | `0x00`/`0x01` |
| 13 | target humidity | 30–80 |
| 14 | current humidity | 0–100 |
| 15 | temperature | °C |
| 16 | mode | 0=AUTO, 1=MANUAL, 2=SLEEP |
| 17 | mist level | 1–9 |
| 18 | night light | 0–100; 0=Off, 50=Media, 100=Alta (manual); valores intermedios aceptados |
| 19 | error | `0x01`=E1 candidato, `0x02`=E2 no confirmado |

### 5.4. Comandos

| Comando | Opcode | Payload | Trama canónica |
|---|---|---|---|
| Power on | `0xA000` | `01` | `A5 22 01 05 00 90 01 00 A0 00 01` |
| Power off | `0xA000` | `00` | `A5 22 01 05 00 91 01 00 A0 00 00` |
| Query status | `0x4084` | — | `A5 22 01 04 00 6E 01 84 40 00` |
| Target humidity 55 | `0xA2E8` | `00 37` | `A5 22 01 06 00 6F 01 E8 A2 00 00 37` |
| Night light 50 | `0xA003` | `01 32` | `A5 22 01 06 00 5A 01 03 A0 00 01 32` |
| Display on | `0xA105` | `64` | `A5 22 01 05 00 27 01 05 A1 00 64` |
| Manual level 5 | `0xA260` | `00 01 05` | `A5 22 01 07 00 27 01 60 A2 00 00 01 05` |
| Stop at target on | `0xA5E5` | `01` | `A5 22 01 05 00 A6 01 E5 A5 00 01` |
| Timer logo on | `0xA26A` | `01` | `A5 22 01 05 00 24 01 6A A2 00 01` |
| Auto target 45 | `0x4080` | `2D 28 32 09 05 01` | `A5 22 01 0A 00 D6 01 80 40 00 2D 28 32 09 05 01` |
| Sleep target 45 | `0x4082` | `2D 28 32 09 05 01` | `A5 22 01 0A 00 D4 01 82 40 00 2D 28 32 09 05 01` |

La tabla completa y la atribución están en `docs/commands.md` y
`docs/protocol.md`.

La luz nocturna tiene dos intensidades según el botón físico (**Media 50 %** y
**Alta 100 %**, además de Off). El firmware no cuantiza el byte de brillo: la
rutina pública `0x401744f0` lo limita a 0–100 y `0x40176850` lo envía tal cual;
Taxom confirma que el MCU acepta valores intermedios. El componente expone un
`select` de tres posiciones y mantiene la entidad `light` para brillo libre.

### 5.5. Eventos cortos

| Payload | Significado |
|---|---|
| `01 02 D1 00 02` | Pulsación de ~5 s |
| `01 02 D1 00 03` | Liberación |
| `01 03 D1 00 04` | Pulsación de ~15 s (factory reset) |

## 6. Funcionalidades reconstruidas

| Funcionalidad | Implementación | Confianza |
|---|---|---|
| Encendido/apagado | Switch `power`; comando `0xA000` | Confirmado por firmware |
| Humedad objetivo | Number 30–80; `0xA2E8` | Confirmado por firmware |
| Modo AUTO | Select; `0x4080` con banda ±5 | Deducido (payload) |
| Modo SLEEP | Select; `0x4082` con banda ±5 | Deducido (payload) |
| Modo MANUAL | Select; `0xA260` con nivel 1–9 | Confirmado por firmware |
| Nivel de niebla | Select/number; `0xA260` | Confirmado por firmware |
| Luz nocturna | Light 0–100 y select Apagada/Media/Alta; `0xA003` | Confirmado por firmware y manual |
| Pantalla | Switch; `0xA105` (`0x00`/`0x64`) | Confirmado por firmware |
| Parada por objetivo | Switch; `0xA5E5` | Confirmado por firmware |
| Temporizador | Number; `0xA26A` para el icono; cuenta local | Deducido |
| Horas de funcionamiento | Contador local persistente | Deducido |
| Mantenimiento | Botón de reinicio local | Deducido |
| Falta de agua | Binary sensor; STATUS byte 9 | Confirmado por firmware |
| Depósito retirado | Binary sensor; STATUS byte 8 | Confirmado por firmware |
| Nebulización activa | Binary sensor; STATUS byte 12 | Confirmado por firmware |
| Error | Binary sensor + text sensor; STATUS byte 19 | Parcial (códigos no confirmados) |
| Botones físicos | Triggers de 5 s/15 s; eventos A5-02 | Confirmado por firmware |
| Fail-safe | Power OFF si se pierde el enlace | Decisión de diseño; no probada en hardware |
| Recuperación tras corte | El MCU conserva su estado; el ESP restaura el contador | Pendiente de verificar |

## 7. Componente ESPHome

### 7.1. Arquitectura

- `LevoitClassic300S` deriva de `Component` + `UARTDevice`.
- Parser incremental con estados `MAGIC → TYPE → ID → LEN_LO → LEN_HI →
  CHECKSUM → PAYLOAD`.
- Cola ring de 8 comandos; un comando pendiente cada vez.
- ACK/NACK/timeout con reintentos (`max_retries`) y `command_timeout`.
- `status_interval` para consultar el estado periódicamente.
- `status_timeout` para detectar enlace perdido y aplicar fail-safe.
- Modo pasivo: solo escucha, no transmite.
- Lockout de arranque: ningún actuador antes del primer STATUS; solo se permiten
  `query_status`, `timer_logo`, `sync_preamble` y power-off.
- Bloqueo de power-on y nebulización con `water_empty` o `tank_removed`.

### 7.2. Entidades

| Entidad | Plataforma | Nombre en español |
|---|---|---|
| Encendido | Switch | `Encendido` |
| Pantalla | Switch | `Pantalla` |
| Parada por objetivo | Switch | `Parada por humedad objetivo` |
| Humedad objetivo | Number | `Humedad objetivo` |
| Temporizador | Number | `Temporizador` |
| Modo | Select | `Modo` |
| Nivel de niebla | Select | `Nivel de salida` |
| Luz nocturna | Light | `Luz nocturna` |
| Humedad actual | Sensor | `Humedad actual` |
| Temperatura | Sensor | `Temperatura` |
| Horas de funcionamiento | Sensor | `Horas de funcionamiento` |
| Falta de agua | Binary sensor | `Sin agua` |
| Depósito retirado | Binary sensor | `Depósito retirado` |
| Nebulización activa | Binary sensor | `Nebulización activa` |
| Error | Binary sensor | `Error` |
| Comunicación OK | Binary sensor | `Comunicación OK` |
| Código de error | Text sensor | `Código de error` |
| Estado de comunicación | Text sensor | `Estado de comunicación` |
| Versión | Text sensor | `Versión del componente` |
| Última trama RX/TX | Text sensor | `Última trama RX` / `Última trama TX` |
| Diagnóstico | Sensores | Tramas TX/RX, checksum, timeouts, NACKs, reintentos, etc. |
| Reiniciar mantenimiento | Button | `Reiniciar aviso de mantenimiento` |
| Consultar estado | Button | `Consultar estado` |

No se usa la plataforma `humidifier` porque **ESPHome 2026.11.1 no la incluye**;
se modela con las plataformas nativas.

## 8. Validación

| Prueba | Resultado |
|---|---|
| `esphome config` (ejemplo y debug) | Válida |
| `esphome compile` ESP32 (ejemplo) | Correcta; RAM 24.4 %, Flash 47.7 % |
| `esphome compile` ESP32 (debug) | Correcta; RAM 24.0 %, Flash 46.6 % |
| Tests C++ | Pasan |
| Tests Python | 13/13 |
| Integración host | PASS; STATUS de 20 B decodificado |
| Seguridad con agua vacía | PASS; power-on bloqueado |
| Aviso de bloqueo de 100 ms | Corregido; no aparece en host |
| Pruebas físicas | **No realizadas** |

Los detalles y las salidas exactas están en `docs/test_results.md`.

## 9. Limitaciones y pendientes

- **Pines UART y niveles eléctricos:** no medidos; no asumir GPIO16/17 o 18/19.
- **Instancia UART:** el firmware inicializa UART0, pero no se ha confirmado que el
  enlace A5 use UART0/1/2.
- **MCU y display:** modelos deducidos de documentación de terceros.
- **Comandos AUTO/SLEEP:** el payload `TT LL HH 09 05 01` se deduce del firmware;
  la semántica de `09 05 01` no está decodificada.
- **Errores:** el mapa `0x01`/`0x02` no está confirmado.
- **Temporizador y horas:** no se ha verificado si el MCU las mantiene o solo las
  muestra.
- **Simulador:** deriva de la documentación A5, no de capturas reales.
- **Fail-safe:** decisión de diseño; no probada en hardware.
- **Secure Boot/Flash Encryption:** el dump no muestra firma ni cifrado, pero los
  eFuses no se han leído.
- **Pruebas físicas:** ninguna; no se ha flasheado el aparato.

## 10. Entregables

- Componente: `components/levoit_classic_300s/`.
- YAML: `examples/levoit_classic_300s.yaml` y `examples/levoit_debug.yaml`.
- Herramientas: `tools/firmware_analyzer.py`, `protocol_decoder.py`,
  `mcu_simulator.py`, `xtensa_scan.py`.
- Tests: `tests/`.
- Documentación: `docs/` (hardware, GPIO, firmware, protocolo, comandos, máquina de
  estados, seguridad, flasheo, recuperación, pendientes, resultados).
- Repositorio Gitea:
  `http://10.0.10.157:3000/opencode/levoit-classic-300s-esphome`
- Release `v0.3.0` con ZIP y `SHA256SUMS`.
- El firmware propietario, el dump, las particiones, el desensamblado y el proyecto
  Ghidra **no** se distribuyen; permanecen en el entorno privado de análisis.

## 11. Próximos pasos

1. Fotos de la PCB y referencias de componentes.
2. Continuidad y tensiones en la cabecera UART.
3. Captura UART real a 9600 8N1 en modo pasivo.
4. Confirmar la instancia UART y el pinout.
5. Leer eFuses (`espefuse.py summary`) antes de flashear.
6. Probar comandos uno a uno, empezando por `query_status`.
7. Validar protecciones y fail-safe en hardware.
8. Probar flasheo serie, OTA y recuperación con el dump original.

Ver `docs/pending.md` para la lista completa y el orden recomendado.
