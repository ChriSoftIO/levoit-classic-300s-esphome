# Changelog

## [0.3.1] — 2026-12-01

Limpieza del ejemplo: el selector de 3 modos es el control principal.

### Cambiado

- El ejemplo `examples/levoit_classic_300s.yaml` ya **no declara** la entidad
  `light` de luz nocturna; el `select` `night_light_mode` (Apagada/Media/Alta)
  cubre el uso normal y evita un control duplicado en Home Assistant.
- El bloque `light` queda comentado como opcional para quien quiera brillo libre
  0–100 %.
- Sin cambios en el código del componente: la plataforma `light` sigue disponible
  si se declara.

## [0.3.0] — 2026-12-01

Control directo de las dos intensidades de la luz nocturna.

### Añadido

- Nuevo `select` `night_light_mode` con tres opciones: **Apagada**, **Media**
  (50 %) y **Alta** (100 %). Envía `0xA003` con `00`, `32` o `64`.
- El selector refleja el nivel reportado en el STATUS (`p[18]`); si la luz se
  ajusta a un brillo personalizado desde la entidad `light`, el selector muestra
  el preset más cercano (≤ 50 % → Media, > 50 % → Alta).

### Confirmado

- El manual oficial del Classic 300S indica que el botón físico cicla
  **50 %, 100 % y Off**.
- El MCU acepta valores intermedios de brillo (0–100) por `0xA003`, además de los
  dos presets; la entidad `light` sigue disponible para brillo personalizado.

## [0.2.0] — 2026-12-01

Mejoras de usabilidad tras la primera prueba física.

### Añadido

- La humedad objetivo se puede guardar en **cualquier modo**, también en MANUAL
  o con el aparato apagado. En MANUAL no se envía al MCU; se aplica al pasar a
  AUTO o SLEEP o al encender si el modo ya es AUTO/SLEEP.
- El `number` de humedad objetivo usa **slider** por defecto (si no se especifica
  `mode`); sigue siendo configurable como `box`.
- Los sensores y textos de diagnóstico se crean **deshabilitados por defecto** en
  Home Assistant (`disabled_by_default: true`), incluidos `comm_state`,
  `comm_ok`, contadores, versión y tramas. Se pueden activar manualmente.
- El sensor `target_humidity` del hub es ahora el valor **reportado** por el MCU;
  el `number` muestra el objetivo deseado por el usuario.

### Corregido

- El cambio de objetivo en AUTO/SLEEP usa el comando de modo (`0x4080`/`0x4082`)
  con la banda de histéresis, como el firmware original.
- Un NACK restaura el objetivo reportado.
- El estado optimista de power/modo evita rechazos mientras llega el STATUS.

## [0.1.1] — 2026-12-01

Corrección del control de humedad objetivo detectada en la primera prueba física.

### Corregido

- El `number` de humedad objetivo ya no envía `0xA2E8` en AUTO/SLEEP: usa el
  comando de modo con la banda de histéresis (`0x4080` en AUTO, `0x4082` en
  SLEEP), que es el que usa el firmware original para fijar el objetivo.
- Se rechaza el cambio con un log explícito si el aparato está apagado, en
  MANUAL, sin agua o sin el primer STATUS; el número vuelve al valor reportado.
- Un NACK del MCU restaura el último objetivo recibido en el STATUS en lugar de
  dejar un valor optimista en Home Assistant.
- Nuevo log de aceptación: `Target humidity set to N% in AUTO/SLEEP mode`.

## [0.1.0] — 2026-12-01

Primer prototipo funcional del componente externo `levoit_classic_300s`.

### Añadido

- Hub `LevoitClassic300S` sobre `Component` + `UARTDevice`.
- Parser incremental de tramas A5 (`0xA5`, tipo, id, longitud LE, checksum, payload).
- Decodificación del STATUS completo de 20 bytes y de los eventos cortos `A5-02 len=5`.
- Cola de comandos de 8 entradas con ACK/NACK, reintentos y timeouts.
- Comandos: power, target humidity, night light, display, manual mode/mist level,
  auto mode, sleep mode, stop-at-target, timer icon, query status y sync preamble.
- Plataformas: `switch` (power/display/stop-at-target), `number` (target humidity,
  timer), `select` (mode, mist level), `light` (night light, brightness only) y
  `button` (reset maintenance, query status).
- Sensores, binary sensors y text sensors de estado y diagnóstico.
- Triggers `on_power_button_hold_5s` y `on_power_button_hold_15s`.
- Modo pasivo de monitorización sin transmisión.
- Lockout de arranque: ningún actuador hasta el primer STATUS.
- Bloqueo de power-on y nebulización con depósito vacío/retirado.
- Fail-safe: power OFF si se pierde el enlace durante `status_timeout`.
- Contador de horas de funcionamiento persistente y botón de reinicio.
- Temporizador local con logo en el MCU.

### Herramientas

- `tools/firmware_analyzer.py`: particiones, extracción, segmentos, strings y `l32r`.
- `tools/protocol_decoder.py`: decodificación/codificación A5 con salida JSON.
- `tools/mcu_simulator.py`: simulador del SC92F84A por PTY/TCP/script, con estados
  de agua vacía y depósito retirado.
- `tests/test_a5_protocol.cpp`: pruebas C++ del protocolo sin dependencias de ESPHome.
- `tests/test_protocol.py`: 13 pruebas de tramas y simulador.
- `tests/run_host_test.sh`: integración real del binario host contra el simulador.
- `tests/run_host_test_safety.sh`: prueba de bloqueo con depósito vacío.

### Análisis

- Dump completo de 4 MiB identificado y preservado intacto.
- Tabla de particiones extraída y app activa `Vesync-RTOS v3.0-831-ge75d2533b`.
- ELF Xtensa reconstruido para Ghidra; inventario de 6977 funciones y 4015 cadenas.
- Parser A5 localizado en `0x40121da0`, constructor de cabecera en `0x40121d30` y
  `vesync_uart_send` en `0x401812c0`.
- Bloque de funciones `humidifier_uart_*` localizado en `0x4017667c–0x4017717c`;
  opcodes y payloads verificados con el `objdump` oficial de Espressif.

### Corregido

- El `loop()` leía con `read_byte()` sin comprobar `available()`; la implementación
  de ESPHome espera hasta 100 ms si no hay byte y generaba el aviso
  `took a long time for an operation (101 ms)`. Ahora solo lee cuando hay datos.
- Los `.cpp` de plataformas no usadas se compilaban igualmente; se añadieron guardas
  `USE_LIGHT`, `USE_NUMBER`, `USE_SELECT`, `USE_BUTTON` y `USE_SWITCH`.

### Validación

- `esphome config`: válida.
- `esphome compile` para ESP32: correcta (build limpio).
- Tests C++ y Python: correctos.
- Integración host contra simulador: PASS, sin aviso de bloqueo.
- Seguridad con depósito vacío: PASS, sin aviso de bloqueo.
- Pruebas físicas: pendientes.

### Limitaciones conocidas

- Pines UART, niveles eléctricos y comportamiento real del MCU sin verificar en hardware.
- El decompilador de Ghidra no es utilizable para este firmware Xtensa; el análisis
  semántico se hizo con `objdump` y resolución propia de `l32r`.
- El simulador deriva de la documentación A5, no de capturas reales.
- No se ha flasheado ningún dispositivo ni se han modificado eFuses.
