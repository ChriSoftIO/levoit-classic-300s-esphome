# PROGRESS — Levoit Classic 300S / ESPHome

**Versión del componente:** `0.3.1`
**Fecha de esta actualización:** 2026-12-01
**Estado global:** prototipo 0.3.1; primera prueba física básica realizada; humedad objetivo corregida y almacenable en cualquier modo; diagnóstico oculto por defecto, slider y selector de luz nocturna (Apagada/Media/Alta); el ejemplo ya no declara la entidad `light` para no duplicar el control; pendiente captura UART y verificación completa.

## Fase actual

Fase 6 (desarrollo del componente ESPHome) completada en su primera iteración.
Fases 1–5 (identificación, análisis, hardware, protocolo y funcionalidades) con
resultados confirmados y varias hipótesis pendientes de verificación física.
Fase 7 (validación) con pruebas de host y compilación ESP32 superadas; faltan
pruebas sobre hardware real. Fase 8 (instalación/recuperación) documentada, no
ejecutada.

## Tareas completadas

- [x] Identificación del dump: 4 MiB, SHA-256 `5fdd9e276bf1c78981d05eedda495a1ef3aeba4ec504aa8542e48eeb4b4fe403`.
- [x] Parseo de la tabla de particiones y extracción de las 8 particiones.
- [x] Identificación de la app activa: `ota_1`, `Vesync-RTOS_v3.0-831-ge75d2533b`, build 2023-06-26.
- [x] Reconstrucción de un ELF Xtensa (5 segmentos, entry `0x40081048`) para Ghidra.
- [x] Inventario REA: 6977 procedimientos, 4015 cadenas.
- [x] Localización del parser A5 (`0x40121da0`), constructor de cabecera (`0x40121d30`) y `vesync_uart_send` (`0x401812c0`).
- [x] Localización del bloque `humidifier_uart_*` (`0x4017667c–0x4017717c`) y de los opcodes/payloads.
- [x] Descarga y lectura de la documentación pública A5 (Taxom) y del componente de referencia (alray31).
- [x] Instalación de ESPHome 2026.11.1 en `/root/levoit/venv`.
- [x] Implementación del hub, parser, cola de comandos, entidades y diagnósticos.
- [x] YAML de ejemplo en español y YAML de diagnóstico pasivo.
- [x] Herramientas `firmware_analyzer.py`, `protocol_decoder.py`, `mcu_simulator.py`.
- [x] Tests C++ del protocolo, tests Python y tests de integración host.
- [x] Prueba de seguridad con depósito vacío.
- [x] Compilación ESP32 correcta (`firmware.factory.bin` y `firmware.ota.bin`).
- [x] Selector de luz nocturna con presets Apagada/Media/Alta (v0.3.0).
- [x] Documentación (`docs/`), README, CHANGELOG, LICENSE, VERSION y este PROGRESS.

## Tareas pendientes

- [ ] Verificar físicamente los pines UART y los niveles eléctricos.
- [ ] Capturar el UART real a 9600 8N1 durante el arranque y el uso normal.
- [ ] Confirmar la instancia UART usada por el firmware original (UART0/1/2).
- [ ] Confirmar el modelo exacto del módulo ESP32 (SOLO-1C/S0WD/C3-SOLO-1).
- [ ] Confirmar el MCU secundario (SC92F84A) y el display (AiP650E) en la PCB.
- [ ] Medir continuidad de GPIO16/17 (o 18/19 en C3) hasta el MCU.
- [ ] Verificar el comportamiento real del MCU ante cada comando (ACK/NACK, rangos).
- [ ] Confirmar la semántica de AUTO/SLEEP, bandas de humedad y stop-at-target.
- [ ] Confirmar el mapa de errores (`0x01`, `0x02`, …) y los avisos de mantenimiento.
- [ ] Confirmar el temporizador (la duración la cuenta el ESP; el MCU solo muestra el icono).
- [ ] Confirmar el contador de horas de funcionamiento (¿lo mantiene el MCU o el ESP?).
- [ ] Verificar Secure Boot / Flash Encryption antes de flashear.
- [ ] Realizar las primeras pruebas físicas en modo pasivo (solo lectura).
- [ ] Probar el flasheo serie y la recuperación con el dump original.
- [x] Crear el repositorio Gitea y publicar la versión 0.1.0 (sin firmware propietario).
- [x] Publicar la versión 0.2.0 con objetivo en cualquier modo, slider y diagnóstico oculto.
- [x] Publicar la versión 0.3.0 con selector de luz nocturna.
- [x] Publicar la versión 0.3.1 con el ejemplo sin entidad `light` duplicada.
- [x] Exportar el proyecto Ghidra/REA en privado (`firmware_analysis/reports/ghidra_project_Levoit_20261201.zip`).

## Hallazgos confirmados

### Firmware

- El dump es una imagen completa de flash ESP32 de 4 MiB; empieza con `0xFF` y no es una imagen de app directa.
- Tabla de particiones en `0x8000`:
  - `nvs` `0x9000` / `0x4000`
  - `otadata` `0xD000` / `0x2000`
  - `phy_init` `0xF000` / `0x1000`
  - `ota_0` `0x10000` / `0x180000`
  - `ota_1` `0x190000` / `0x180000`
  - `usercfg` `0x310000` / `0x20000`
  - `historydata` `0x330000` / `0x40000`
  - `log` `0x370000` / `0x10000`
- La app activa es `ota_1` (`Vesync-RTOS_v3.0-831-ge75d2533b`), build del 26/06/2023.
- Bootloader en `0x1000`: imagen ESP-IDF v4.2.2, 3 segmentos, longitud `0x4260`, entry `0x40080620`, SHA-256 embebido `99ce8426…`; la región posterior al hash está borrada (`0xFF`), sin bloque de firma Secure Boot.
- La app `ota_1` es texto plano, longitud de imagen `0x141b90` y SHA-256 embebido `172ec385…`; esto descarta Flash Encryption en este dump. El estado de los eFuses sigue pendiente de lectura física.
- Segmentos de la app: DROM `0x3f400020` (`0x283d0`), DRAM `0x3ffbdb60` (`0x37fc`), IRAM `0x40080000` (`0x441c`), IROM `0x400d0020` (`0xf71f8`), IRAM2 `0x4008441c` (`0x1a4fc`).
- El parser A5 está en `0x40121da0`: comprueba magic `0xA5`, tipo, id, longitud little-endian, checksum y payload.
- El constructor de cabecera está en `0x40121d30`: `[0]=0x01`, `[1..2]=longitud LE`, `[3]=tipo`, `[4..]=payload`.
- `vesync_uart_send` está en `0x401812c0`: `malloc(len+4)`, construye la cabecera, envía y libera.
- El bloque `humidifier_uart_*` está en `0x4017667c–0x4017717c`.
- Opcodes confirmados en el pool: `0xA000` power, `0xA2E8` target humidity, `0xA003` night light, `0xA105` display, `0xA260` manual mode, `0x4080` auto mode, `0x4082` sleep mode, `0xA5E5` stop-at-target, `0xA26A` timer icon, `0x4084` query status, `0xA129` sync preamble, `0xD004` production result, `0xD005` production progress, `0xD007` reboot MCU, `0xD101` UART test.
- Funciones mapeadas:
  - `0x4017667c` → `set_power` (`0xA000`)
  - `0x40176758` → `set_tgt_humidity` (`0xA2E8`, rango 30–80)
  - `0x40176850` → `set_nightlight_brightness` (`0xA003`); envía el byte de brillo tal cual, y la rutina pública `0x401744f0` lo limita a 0–100 (no lo cuantiza a 50/100).
  - `0x40176924` → `set_display` (`0xA105`)
  - `0x40176a00` → `set_manual_mode_lvl` (`0xA260`, nivel 1–9)
  - `0x40176b1c` → `set_auto_stop` (`0xA5E5`)
  - `0x40176bf8` → `set_timer_logo` (`0xA26A`)
  - `0x40176cc8` → `set_auto_mode` (`0x4080`, payload `TT LL HH 09 05 01`, LL=TT-5, HH=TT+5)
  - `0x40176dbc` → `set_sleep_auto_mode` (`0x4082`, mismo formato)
  - `0x40176eb0` → `set_production_result` (`0xD004`, 3 args)
  - `0x40176f38` → `set_production_progress` (`0xD005`, 2 args)
  - `0x40176fb8` → `query_mcu_status` (`0x4084`)
  - `0x40177060` → `set_uart_test` (`0xD101`, 1 arg)
  - `0x401770ec` → `reboot_mcu` (`0xD007`, 2 args)
  - `0x4017717c` → `ack_handle`
- Cadenas de error: `tgt_hum(%d) is invaild!!`, `Unsupport mist lvl(%d), return!`, `Unknow mode(%d), return!`, `now reset mcu para=%d`, `protocl version error`, `op_code = 0x%04x`.
- Periféricos mapeados: UART0 `0x3ff40000`, UART1 `0x3ff50000`, UART2 `0x3ff6e000`, GPIO `0x3ff44000`, SPI2 `0x3ff64000`, SPI3 `0x3ff65000`, ADC1/SENS `0x3ff48800`, ADC2 `0x3ffc4000`, TIMG0 `0x3ff5f000`, TIMG1 `0x3ff60000`, RTC_CNTL `0x3ff48000`.

### Protocolo

- Trama: `A5 <type> <id> <len_lo> <len_hi> <checksum> <payload...>`; total = `len + 6`.
- Checksum: `checksum = 0xFF - (suma del resto & 0xFF)`, de forma que la suma total es `0xFF`.
- Tipos: `0x22` comando ESP→MCU, `0x12` reply/ACK/status reply, `0x52` NACK, `0x02` status completo o evento corto.
- Comando y reply comparten `id`; el `id` de `A5-02` no es un contador fiable.
- ACK corto: `A5 12 <id> 04 00 <cs> 01 xx yy 00`.
- STATUS completo: `A5-12 len=20` con payload que empieza por `01 84 40 00 0D 00 01 …`.
- Eventos cortos `A5-02 len=5`: `01 02 D1 00 02` (pulsación ~5 s), `01 02 D1 00 03` (liberación), `01 03 D1 00 04` (pulsación ~15 s).
- Arranque en frío documentado: `timer off` (`01 6A A2 00 00`) → `query status` (`01 84 40 00`) → STATUS → varios `01 29 A1` → `A5-02` STATUS.
- Luz nocturna: el manual oficial indica que el botón físico cicla **50 %, 100 % y Off**; el MCU acepta además valores intermedios 0–100 por `0xA003` (confirmado por Taxom y por el firmware, que no cuantiza).

### Componente

- El componente compila para ESP32 con ESPHome 2026.11.1.
- El binario host se ejecuta contra `tools/mcu_simulator.py` por PTY y decodifica el STATUS de 20 bytes.
- La cola de comandos evita ráfagas: cada comando espera ACK/NACK/timeout antes del siguiente.
- `query_status` se confirma con el STATUS de 20 bytes (no con un ACK corto).
- El lockout de arranque impide enviar actuadores antes del primer STATUS.
- La prueba con depósito vacío bloquea el power-on y no transmite la trama de encendido.

## Hipótesis pendientes de validar

- **Pines UART:** GPIO16 (RX) / GPIO17 (TX) para ESP32-SOLO, o GPIO18/19 para ESP32-C3. Procede de documentación de terceros; no verificado en firmware ni en la PCB.
- **Instancia UART:** el firmware inicializa UART0 en `0x40080f58`, pero no se ha confirmado que el enlace A5 use UART0, UART1 o UART2.
- **MCU SC92F84A y display AiP650E:** procede de notas de hardware de terceros; no verificado en la PCB.
- **Niveles eléctricos:** la cabecera sería de 5 V con adaptación en la placa del módulo; no medido.
- **Display binario:** el display solo aceptaría ON/OFF (`0x64`/`0x00`) y devolvería NACK `0x34` a valores intermedios; no reproducido.
- **Errores:** `0x01` se asocia a E1 (Hall del depósito) y `0x02` a E2; no confirmado.
- **Horas de funcionamiento:** no está claro si el MCU las mantiene o si el ESP las cuenta; el componente las cuenta localmente.
- **Temporizador:** el MCU solo mostraría el icono; la duración la cuenta el ESP; no verificado.
- **Comandos AUTO/SLEEP:** el payload `TT LL HH 09 05 01` se deduce del firmware; la semántica exacta de los bytes `09 05 01` no está decodificada.
- **`0xA129` (sync preamble):** el propósito de los campos no está decodificado; se envía antes de cambiar de modo.
- **Simulador:** modela el MCU a partir de la documentación A5, no de capturas reales.
- **Fail-safe:** el power OFF ante pérdida de enlace es una decisión de diseño; no se ha probado en hardware.

## Funciones relevantes en REA

| Dirección | Nombre tentativo | Evidencia |
|---|---|---|
| `0x40081048` | `entry` | Entry point del ELF; tabla de divisores de baudios |
| `0x40080f58` | init UART0 | `l32r` a `0x3ff40020`, máscara `0xf7ffffff`, `movi a11,138` |
| `0x40121d30` | constructor cabecera A5 | `s8i 1`, longitud LE, tipo, payload |
| `0x40121da0` | parser A5 | magic `0xA5`, estados 1→5, bytes en `+0/+1/+2-3`, estado en `+8` |
| `0x401812c0` | `vesync_uart_send` | `malloc(len+4)`, cabecera, envío, free |
| `0x401815f8` | parser/lector A5 | lectura y despacho |
| `0x4017667c` | `set_power` | `0xA000` |
| `0x40176758` | `set_tgt_humidity` | `0xA2E8`, rango 30–80 |
| `0x40176850` | `set_nightlight_brightness` | `0xA003` |
| `0x40176924` | `set_display` | `0xA105` |
| `0x40176a00` | `set_manual_mode_lvl` | `0xA260`, nivel 1–9 |
| `0x40176b1c` | `set_auto_stop` | `0xA5E5` |
| `0x40176bf8` | `set_timer_logo` | `0xA26A` |
| `0x40176cc8` | `set_auto_mode` | `0x4080`, banda ±5 |
| `0x40176dbc` | `set_sleep_auto_mode` | `0x4082`, banda ±5 |
| `0x40176eb0` | `set_production_result` | `0xD004` |
| `0x40176f38` | `set_production_progress` | `0xD005` |
| `0x40176fb8` | `query_mcu_status` | `0x4084` |
| `0x40177060` | `set_uart_test` | `0xD101` |
| `0x401770ec` | `reboot_mcu` | `0xD007` |
| `0x4017717c` | `ack_handle` | gestión de ACK/NACK |

## Problemas encontrados

- `esptool.py image_info` no acepta el dump completo (`invalid magic number: 0xff`); se parseó a mano.
- El decompilador de Ghidra 12.2 no es utilizable con este firmware Xtensa (módulo sin windowed ABI → `halt_baddata`).
- Las referencias `xrefs` de REA salen vacías por la doble indirección `l32r → pool IROM → DROM`; se resolvieron con un escáner propio.
- Los símbolos `humidifier_uart_*` no están en la tabla de símbolos; se localizaron por las cadenas y el pool.
- El componente necesitó `enum` sin ámbito para que el codegen de ESPHome emitiera los valores correctamente.
- Los `.cpp` de plataformas no usadas se compilaban igualmente; se añadieron guardas `USE_LIGHT`, `USE_NUMBER`, `USE_SELECT`, `USE_BUTTON`, `USE_SWITCH`.
- El primer arranque podía encolar un power-on antes del primer STATUS; se añadió el lockout de arranque.
- El `light` enviaba un comando por cada paso de transición; se corrigió usando `remote_values` y deduplicación.
- `query_status` se marcaba como timeout aunque llegara el STATUS; se corrigió limpiando `pending_` al recibir el STATUS completo.
- El `loop()` llamaba a `read_byte()` sin comprobar `available()`; `UARTComponent::read_byte()` espera hasta 100 ms si no hay byte, lo que producía el aviso `took a long time for an operation (101 ms)`. Se corrigió leyendo solo cuando `available() > 0`; el aviso desapareció en host.

## Decisiones técnicas

- Analizar `ota_1` por ser la app activa y más reciente.
- Usar el `objdump` oficial de Espressif como fuente de verdad para el desensamblado; Ghidra solo para inventario.
- Tratar la documentación A5 pública como hipótesis a verificar contra el firmware.
- No usar `humidifier:` (no existe en ESPHome 2026.11.1); modelar con plataformas nativas.
- El MCU conserva los interlocks; el ESP no acciona actuadores directamente.
- Extraer el protocolo a `a5_protocol.h` sin dependencias de ESPHome para tests en host.
- Usar buffer en pila en `write_frame_` para evitar fragmentación.
- Serializar comandos con una cola ring de 8 entradas.
- Enviar el brillo objetivo (`remote_values`) y deduplicar con `last_sent_percent_`.
- Bloquear actuadores hasta el primer STATUS y bloquear power-on con agua vacía/depósito retirado.
- Modo pasivo para capturas sin transmitir.
- No flashear ni modificar eFuses sin autorización.

## Resultados de pruebas

| Prueba | Comando | Resultado |
|---|---|---|
| Configuración YAML | `esphome config examples/levoit_classic_300s.yaml` | `INFO Configuration is valid!` |
| Compilación ESP32 | `esphome compile examples/levoit_classic_300s.yaml` | `INFO Successfully compiled program.` |
| Tests C++ | `g++ -std=c++17 -Wall -Wextra tests/test_a5_protocol.cpp` | `All A5 protocol tests passed` |
| Tests Python | `python3 -m unittest discover -s tests -p "test_*.py" -v` | 13/13 OK |
| Integración host | `tests/run_host_test.sh 8` | `HOST TEST: PASS` (sin aviso de bloqueo) |
| Seguridad agua vacía | `tests/run_host_test_safety.sh 8` | `SAFETY TEST: PASS` (sin aviso de bloqueo) |
| Configuración YAML debug | `esphome config examples/levoit_debug.yaml` | `INFO Configuration is valid!` |
| Compilación debug (sin plataformas) | `esphome compile examples/levoit_debug.yaml` | `INFO Successfully compiled program.` |
| Pruebas físicas | — | Pendientes |

## Prueba de contenedor y YAML de hardware (2026-12-03)

- Contenedor Podman `humidifier-esphome:test` con ESPHome desde el snapshot de
  `hermes/esphome-humidifier`; `config` y compilación host correctos
  (`config_hash=0x7a148380`).
- HA aislada: `PASS: HA services, actual endpoint calls, delayed mode, local updates, rejected switch`.
- YAML de hardware `examples/levoit_humidifier_hardware.yaml` válido y compilado
  para ESP32 (`config_hash=0x212d587c`, RAM 25,6 %, flash 44,4 %).
- Detalle y rutas del firmware en `docs/test_results_container.md`.
- OTA real al Levoit: `OTA successful`; el dispositivo quedó
  en ESPHome `2026.12.0-dev`, componente `0.3.1`, y el API anuncia
  `HumidifierInfo` (rango 30–80, modos AUTO/MANUAL/SLEEP).
- HA estándar sigue sin crear `humidifier.*`; las entidades existentes funcionan.
- El dump original sigue intacto en `/root/.hermes/attachments/levoit.bin`.
- Detalle en `docs/test_results_container.md`.

## Corrección de actividad del humidificador (2026-12-03)

- Causa: el `template.humidifier` del prototipo no publicaba `HumidifierState.active`;
  HA recibía `active=False` y mostraba «Inactivo» aunque el aparato estuviera
  nebulizando.
- Cambio: `active:` opcional enlazado a un `binary_sensor`; requiere `power`.
  En el YAML del Levoit se enlazó `levoit_mist_active`.
- Verificación host: `LINKED_ACTIVE_PASS`, más `LINKED_REGRESSION_PASS` y
  `TRAITS_MISMATCH_PASS`; 9 pruebas de validación y 4 subtests.
- Firmware compilado (`config_hash=0xa114b769`, RAM 25,8 %, flash 47,7 %) y
  actualizado por OTA al Levoit.
- Post-OTA: API `HumidifierState(active=True)`; HA muestra `humidifying` con
  70 % actual, objetivo 75 %, modo AUTO.
- Repositorio beta: `https://github.com/ChriSoftIO/esphome-humidifier`.

## Publicación

- Repositorio GitHub: `https://github.com/ChriSoftIO/levoit-classic-300s-esphome`
- Release: `https://github.com/ChriSoftIO/levoit-classic-300s-esphome/releases/tag/v0.3.1`
- ZIP: `dist/levoit-classic-300s-esphome-0.3.1.zip`
- SHA-256 del ZIP: en `dist/SHA256SUMS` (se adjunta también en la release)
- El ZIP **no** incluye el dump, las particiones, el desensamblado, el proyecto Ghidra
  ni credenciales; ese material permanece en `/root/levoit/firmware_analysis/` y
  `/root/levoit/ghidra_project/`.

## Próximos pasos

1. Obtener fotos de la PCB y referencias de componentes.
2. Medir continuidad y niveles en la cabecera UART del módulo ESP32.
3. Capturar el UART real a 9600 8N1 en modo pasivo durante arranque y operación.
4. Confirmar la instancia UART y los pines usados por el firmware original.
5. Verificar Secure Boot / Flash Encryption antes de cualquier flasheo.
6. Realizar una primera prueba física en modo pasivo (sin transmitir).
7. Probar comandos uno a uno con el aparato real, empezando por `query_status`.
8. Validar las protecciones (agua vacía, depósito retirado, stop-at-target).
9. Probar el flasheo serie y la recuperación con el dump original.
10. Continuar con las pruebas físicas (fotos, continuidad, captura UART y autorización de flasheo).
