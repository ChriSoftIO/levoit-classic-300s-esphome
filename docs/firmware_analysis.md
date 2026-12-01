# Análisis del firmware original

## 1. Dump

| Dato | Valor |
|---|---|
| Archivo original | `/root/levoit/firmware_analysis/original/levoit_full_flash.bin` (copia intacta del adjunto) |
| Tamaño | 4 194 304 bytes (4 MiB) |
| SHA-256 | `5fdd9e276bf1c78981d05eedda495a1ef3aeba4ec504aa8542e48eeb4b4fe403` |
| Primeros bytes | `FF FF FF …` (dump completo, no una imagen de app) |
| Arquitectura | ESP32 Xtensa (segmentos y ISA) |

El dump **no se ha modificado**. Todas las extracciones y análisis se hicieron sobre
copias.

## 2. Tabla de particiones

La tabla está en `0x8000` (magic little-endian `AA 50`).

| Partición | Offset | Tamaño | Uso |
|---|---:|---:|---|
| `nvs` | `0x009000` | `0x004000` | Configuración NVS |
| `otadata` | `0x00D000` | `0x002000` | Selección OTA |
| `phy_init` | `0x00F000` | `0x001000` | Calibración PHY |
| `ota_0` | `0x010000` | `0x180000` | App OTA 0 |
| `ota_1` | `0x190000` | `0x180000` | App OTA 1 (activa) |
| `usercfg` | `0x310000` | `0x020000` | Configuración de usuario (no analizada) |
| `historydata` | `0x330000` | `0x040000` | Histórico (no analizado) |
| `log` | `0x370000` | `0x010000` | Log (no analizado) |

### Bootloader

| Dato | Valor |
|---|---|
| Offset | `0x001000` |
| Imagen | 3 segmentos; longitud `0x4260`; entry `0x40080620` |
| SHA-256 de la imagen | `99ce8426e53924e2ee9ce0ad75764f8468adf8df50eee6f9e62b4b45567e7de0` |
| Hash embebido | Verificado en `0x5260`; la región posterior hasta `0x8000` es `0xFF` |
| Firma Secure Boot | **No encontrada** en el dump (no hay bloque de firma RSA) |
| SDK | ESP-IDF v4.2.2 (`/var/lib/jenkins/workspace/VesyncDeviceSDK-RTOS/sdk/esp-idf_v4.2.2/...`) |

## 3. Aplicación activa

| Dato | Valor |
|---|---|
| Partición | `ota_1` (`0x190000`) |
| SHA-256 | `7fe8c0107f92ea2aaff90d3233d769d09168af4301c0c5f51c1c0866316dd799` |
| Versión | `Vesync-RTOS_v3.0-831-ge75d2533b` |
| Build | 26 de junio de 2023 |
| Host de fábrica | `humidifierClassic300s.eu.factory.vesync.com` |
| Framework | ESP-IDF / FreeRTOS (Vesync-RTOS) |
| Imagen | `esp-image` con 5 segmentos |
| Longitud de imagen | `0x141b90`; SHA-256 embebido `172ec38507ba8f37d2414c487568d555a94667b69fcd2ce47321561ffcbc4e84` en `0x2d1b90` |

### Segmentos

| Segmento | Dirección | Tamaño |
|---|---:|---:|
| DROM | `0x3f400020` | `0x283d0` |
| DRAM | `0x3ffbdb60` | `0x37fc` |
| IRAM | `0x40080000` | `0x441c` |
| IROM | `0x400d0020` | `0xf71f8` |
| IRAM2 | `0x4008441c` | `0x1a4fc` |

Entry point del ELF reconstruido: `0x40081048`.

## 4. Seguridad

- El dump se lee sin cifrar y la app se desensambla: **no hay cifrado de flash
  evidente en esta imagen**. La app `ota_1` es texto plano y su hash embebido es
  válido, lo que descarta Flash Encryption en este dump.
- El bootloader es una imagen ESP-IDF v4.2.2 con hash SHA-256 válido y **sin bloque
  de firma Secure Boot**; la región posterior al hash está borrada (`0xFF`).
  Esto indica que Secure Boot **no está activo** en esta imagen, pero **no se ha
  leído el estado de los eFuses**: no se puede descartar al 100 % sin acceso al
  dispositivo. Antes de flashear hay que verificarlo con `espefuse.py summary`.
- No se han modificado eFuses ni se ha intentado un boot alternativo.

## 5. Método de análisis

1. El dump se abrió en REA como `esp-flash-image` (`flash_offset 0x0`, tabla en `0x8000`).
2. Se extrajeron las 8 particiones y se identificó `ota_1` como app activa.
3. Se reconstruyó un ELF32 Xtensa con 5 `LOAD` para abrirlo en Ghidra.
4. REA/Ghidra se usó para inventario: **6977 procedimientos** y **4015 cadenas**.
5. El decompilador de Ghidra 12.2 **no es utilizable** con este firmware: el módulo
   Xtensa no implementa la windowed ABI y todas las funciones acaban en
   `halt_baddata()`.
6. El análisis semántico se hizo con el **objdump oficial de Espressif**
   (`xtensa-esp-elf-objdump` 2.43.1, toolchain `esp-14.2.0_20241119`).
7. Las referencias `xrefs` de REA salen vacías por la doble indirección
   `l32r → pool IROM (0x40148xxx) → puntero DROM (0x3f41xxxx)`. Se escribió un
   escáner propio (`tools/xtensa_scan.py`) para resolverlas.
8. Los símbolos `humidifier_uart_*`/`vesync_uart_*` no están en la tabla de símbolos;
   se localizaron por las cadenas y por los literales de opcode del pool.

## 6. Hallazgos confirmados

### Parser y transporte A5

| Dirección | Función | Evidencia |
|---|---|---|
| `0x40121d30` | Constructor de cabecera A5 | `s8i 1` en `+0`, longitud LE en `+1/+2`, tipo en `+3`, payload con `memcpy`, `s16i` de longitud |
| `0x40121da0` | Parser A5 | Compara el primer byte con `movi a8,165` (`0xA5`), estados 1→2→3→4→5, bytes en `+0/+1/+2-3`, estado en `+8` |
| `0x401812c0` | `vesync_uart_send` | `malloc(len+4)`, constructor `0x40121d30`, envío, logs de líneas 206/214/223 |
| `0x401815f8` | Lector/despachador A5 | Lectura y despacho por tipo |
| `0x4017b1c4` | Rutina de log | Formato `op_code = 0x%04x`, etc. |
| `0x40096a50` | `malloc` | Usado con 48/2/3 bytes |
| `0x40096a70` | `free` | Liberación tras el envío |
| `0x4000c2c8` | `memcpy` | Copia de payload |

### Bloque `humidifier_uart_*` (`0x4017667c–0x4017717c`)

| Dirección | Nombre tentativo | Opcode | Payload / notas |
|---|---|---|---|
| `0x4017667c` | `set_power` | `0xA000` | `00`/`01` |
| `0x40176758` | `set_tgt_humidity` | `0xA2E8` | `00 TT`; rango 30–80; log `tgt_hum(%d) is invaild!!` |
| `0x40176850` | `set_nightlight_brightness` | `0xA003` | `01 BB`; 0–100 |
| `0x40176924` | `set_display` | `0xA105` | `00`/`64`; nombre `display` |
| `0x40176a00` | `set_manual_mode_lvl` | `0xA260` | `00 01 LL`; nivel 1–9; log `Unsupport mist lvl(%d), return!` |
| `0x40176b1c` | `set_auto_stop` | `0xA5E5` | `00`/`01` |
| `0x40176bf8` | `set_timer_logo` | `0xA26A` | `00`/`01` |
| `0x40176cc8` | `set_auto_mode` | `0x4080` | `TT LL HH 09 05 01`; `LL=TT-5`, `HH=TT+5` |
| `0x40176dbc` | `set_sleep_auto_mode` | `0x4082` | `TT LL HH 09 05 01` |
| `0x40176eb0` | `set_production_result` | `0xD004` | 3 argumentos |
| `0x40176f38` | `set_production_progress` | `0xD005` | 2 argumentos |
| `0x40176fb8` | `query_mcu_status` | `0x4084` | Sin payload; reply `A5-12 len=20` |
| `0x40177060` | `set_uart_test` | `0xD101` | 1 argumento |
| `0x401770ec` | `reboot_mcu` | `0xD007` | 2 argumentos |
| `0x4017717c` | `ack_handle` | — | Gestión de ACK/NACK |

Los nombres son **tentativos**: se deducen de la tabla de cadenas
(`humidifier_uart_*`) y de los opcodes del pool. La correspondencia función↔nombre
está verificada por el opcode y el payload, no por una traza de ejecución.

### Cadenas relevantes

| Dirección | Cadena |
|---|---|
| `0x3f41d34c` | Tag de log del bloque |
| `0x3f41d364` | `tgt_hum(%d) is invaild!!` |
| `0x3f41d380` | `Unsupport mist lvl(%d), return!` |
| `0x3f41d3a4` | `Unknow mode(%d), return!` |
| `0x3f41d3c0` | `now reset mcu para=%d` |
| `0x3f41d3e0` | `protocl version error` |
| `0x3f41d3fc` | `op_code = 0x%04x` |
| `0x3f41d500` | `esult` (probable `set_production_result`) |
| `0x3f41d4b4` | `ot_mcu` (probable `reboot_mcu`) |
| `0x3f42230c` | `[TT] uart recv: ` |
| `0x3f422320` | `[TT] uart send: ` |
| `0x3f422334` | `UART send fail!!!` |
| `0x3f422348` | `uart data malloc failed` |

### Periféricos

| Periférico | Dirección |
|---|---|
| UART0 | `0x3ff40000` |
| UART1 | `0x3ff50000` |
| UART2 | `0x3ff6e000` |
| GPIO | `0x3ff44000` |
| SPI2 | `0x3ff64000` |
| SPI3 | `0x3ff65000` |
| ADC1/SENS | `0x3ff48800` |
| ADC2 | `0x3ffc4000` |
| TIMG0 | `0x3ff5f000` |
| TIMG1 | `0x3ff60000` |
| RTC_CNTL | `0x3ff48000` |

La rutina `0x40080f58` inicializa UART0 (`l32r` a `0x3ff40020`, máscara
`0xf7ffffff`, `movi a11,138`). **No se ha confirmado** que el enlace A5 use UART0;
podría ser UART1 o UART2.

## 7. Framework, SDK y tareas

- El firmware se identifica como **Vesync-RTOS v3.0-831**, sobre **ESP-IDF** y
  **FreeRTOS**. La cadena de versión y el estilo del código lo confirman. El
  bootloader se compiló con **ESP-IDF v4.2.2** (rutas de Jenkins en las cadenas).
- Se han identificado tareas de comunicación UART, Wi-Fi/nube, control y log, pero
  **no se ha reconstruido la tabla completa de tareas FreeRTOS** ni sus prioridades.
- Las particiones `usercfg`, `historydata` y `log` no se han analizado; podrían
  contener configuración de usuario, histórico de uso y logs.
- No se ha identificado una partición de sistema de archivos (SPIFFS/LittleFS).

## 8. Limitaciones

- El decompilador de Ghidra no funciona con este firmware; el seudocódigo no es fiable.
- Las referencias cruzadas de REA están vacías por la doble indirección del pool.
- La tabla de símbolos está eliminada; los nombres son reconstruidos.
- No hay captura UART real del aparato; el protocolo se ha verificado contra el
  firmware y la documentación pública, no contra una traza física.
- No se han identificado los modelos de los sensores ni el pinout del módulo.
- No se ha verificado Secure Boot/Flash Encryption leyendo eFuses; el dump no
  muestra firma de Secure Boot ni cifrado, pero los eFuses son la fuente definitiva.
