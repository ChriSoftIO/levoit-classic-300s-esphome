# Levoit Classic 300S — componente externo para ESPHome

Componente externo de ESPHome que sustituye el firmware original del humidificador
**Levoit Classic 300S** por un firmware local, sin nube, sin VeSync y sin Levoit.
El ESP32 habla por UART con el microcontrolador SinOne SC92F84A del aparato mediante
el protocolo propietario **A5**; el MCU conserva los interlocks de seguridad y el
ESPHome expone el estado y los controles en Home Assistant.

> **Estado:** prototipo `0.3.1`. El componente compila para ESP32, pasa las pruebas
> de host contra un simulador del MCU y valida la configuración YAML. Hay una
> primera prueba física básica del usuario; el control de humedad objetivo se ha
> corregido y ahora se puede guardar en cualquier modo (en MANUAL se aplica al
> pasar a AUTO/SLEEP). **No se ha capturado aún el UART real**: los pines, niveles
> eléctricos y algunos comandos siguen pendientes de verificación física.

## Contenido

| Ruta | Qué es |
|---|---|
| `components/levoit_classic_300s/` | Componente externo (hub + plataformas switch, number, select, light, button, sensores) |
| `examples/levoit_classic_300s.yaml` | Configuración funcional de ejemplo para ESP32 |
| `examples/levoit_debug.yaml` | Configuración de diagnóstico en modo pasivo (solo escucha) |
| `tools/firmware_analyzer.py` | Análisis del dump: particiones, extracción, segmentos, strings, `l32r` |
| `tools/protocol_decoder.py` | Decodificador/codificador de tramas A5 |
| `tools/mcu_simulator.py` | Simulador del MCU SC92F84A (PTY/TCP/script) |
| `tests/` | Pruebas unitarias, de protocolo y de integración host |
| `docs/` | Hardware, GPIO, firmware, protocolo, comandos, máquina de estados, seguridad, flasheo, recuperación y pendientes |
| `firmware_analysis/` | Dump original intacto, particiones extraídas, desensamblado y informes (material privado; no incluir en distribuciones públicas) |
| `PROGRESS.md` | Registro de fases, hallazgos, hipótesis y próximos pasos |

## Inicio rápido

```bash
cd /root/levoit

# 1. Validar la configuración
./venv/bin/esphome config examples/levoit_classic_300s.yaml

# 2. Compilar para ESP32
./venv/bin/esphome compile examples/levoit_classic_300s.yaml

# 3. Pruebas de protocolo en host
g++ -std=c++17 -Wall -Wextra tests/test_a5_protocol.cpp -o /tmp/test_a5 && /tmp/test_a5
python3 -m unittest discover -s tests -p "test_*.py" -v

# 4. Integración real contra el simulador (PTY)
tests/run_host_test.sh 14

# 5. Prueba de seguridad: depósito vacío, no debe enviarse un power-on
tests/run_host_test_safety.sh 8
```

El binario ESP32 se genera en
`examples/.esphome/build/levoit-classic300s/build/firmware.factory.bin`
(para flasheo serie) y `firmware.ota.bin` (para OTA).

## Entidades

El ejemplo en español expone:

- **Sensores:** humedad actual, humedad objetivo, temperatura, nivel de luz nocturna,
  nivel de salida, horas de funcionamiento y contadores de diagnóstico.
- **Binary sensors:** encendido, depósito retirado, sin agua, nebulización activa,
  pantalla, parada por humedad objetivo, error y comunicación OK.
- **Text sensors:** modo, código de error, estado de comunicación, versión del
  componente, última trama RX y última trama TX.
- **Switches:** encendido, pantalla y parar al alcanzar objetivo.
- **Numbers:** humedad objetivo (30–80 %, slider por defecto) y temporizador (minutos).
- **Selects:** modo (AUTO/MANUAL/SLEEP), intensidad de nebulización (1–9) y modo
  de luz nocturna (Apagada/Media/Alta).
- **Light (opcional):** luz nocturna, solo brillo (0–100 %); el ejemplo no la
  declara para no duplicar el control del selector de 3 modos.

Notas de uso:

- El `number` de humedad objetivo acepta el valor en cualquier modo. En AUTO/SLEEP
  se envía al MCU; en MANUAL o con el aparato apagado se guarda y se aplica al
  encender o al pasar a AUTO/SLEEP.
- El sensor `target_humidity` muestra el valor **reportado** por el MCU; el
  `number` muestra el valor deseado. Para evitar duplicados, el sensor se llama
  «Humedad objetivo (reportada)» en el ejemplo y viene oculto por defecto.
- La luz nocturna tiene dos intensidades según el botón físico: **Media (50 %)** y
  **Alta (100 %)**, además de apagada. El `select` `night_light_mode` permite
  elegirlas directamente; el ejemplo no declara la entidad `light` para no
  duplicar el control. Si quieres brillo libre 0–100 %, descomenta el bloque
  `light` del YAML (el MCU acepta valores intermedios).
- Los sensores y textos de diagnóstico (`comm_state`, `comm_ok`, contadores,
  versión y tramas) vienen **deshabilitados por defecto** en Home Assistant. Se
  activan manualmente desde la entidad.
- Si actualizas desde una versión anterior, Home Assistant puede conservar esas
  entidades ya habilitadas en su registro. Deshabilítalas una vez desde
  **Ajustes → Entidades → entidad → Avanzado**; el `comm_state` dejará de
  aparecer en el logbook.
- **Buttons:** reiniciar aviso de mantenimiento y consultar estado.
- **Triggers:** pulsación larga del botón físico de 5 s y de 15 s.

No se usa la plataforma `humidifier` porque **ESPHome 2026.11.1 no la incluye**; el
aparato se modela con las plataformas nativas anteriores. Ver `docs/state_machine.md`.

## Seguridad

- El ESP32 **no acciona actuadores directamente**: solo envía comandos A5 al MCU.
- El MCU conserva sus interlocks (sin agua, depósito ausente, parada por objetivo).
- El componente bloquea el encendido y los comandos de nebulización si el último
  estado reporta `water_empty` o `tank_removed`.
- **Lockout de arranque:** no se envía ningún comando de actuador hasta recibir el
  primer STATUS completo; solo se permiten `query_status`, `timer_logo`, el preámbulo
  de sincronización y el apagado.
- Si se pierde el enlace durante `status_timeout`, se envía un **power OFF** de
  seguridad (configurable con `fail_safe: true`).
- El modo pasivo (`passive_mode: true`) no transmite nada: solo escucha y decodifica.

Ver `docs/safety.md` para el detalle y las limitaciones.

## Validación realizada

| Prueba | Resultado |
|---|---|
| `esphome config` | **Válida** (ESPHome 2026.11.1) |
| `esphome compile` para ESP32 | **Correcta**; genera `firmware.factory.bin` y `firmware.ota.bin` |
| Tests C++ de `a5_protocol.h` | **Pasan** (`All A5 protocol tests passed`) |
| Tests Python de protocolo/simulador | **13/13 OK** |
| Integración host contra simulador | **PASS**; estado de 20 bytes decodificado |
| Seguridad con depósito vacío | **PASS**; power-on bloqueado, sin trama de encendido |
| Pruebas físicas | **Pendientes** (no realizadas) |

## Repositorio y release

- **Gitea:** `http://10.0.10.157:3000/opencode/levoit-classic-300s-esphome`
- **Release v0.3.1:** `http://10.0.10.157:3000/opencode/levoit-classic-300s-esphome/releases/tag/v0.3.1`
- **ZIP:** `dist/levoit-classic-300s-esphome-0.3.1.zip`
- **SHA-256:** en `dist/SHA256SUMS` (se adjunta también en la release)
- El ZIP no contiene el firmware propietario, el dump, las particiones, el proyecto
  Ghidra ni credenciales; ese material se mantiene en privado en el entorno de análisis.

## Documentación

- `docs/hardware.md` — hardware conocido y nivel de confianza.
- `docs/gpio_mapping.md` — GPIOs documentados y pendientes.
- `docs/firmware_analysis.md` — análisis del dump y del código.
- `docs/report.md` — informe completo de ingeniería inversa.
- `docs/protocol.md` — protocolo A5 completo.
- `docs/commands.md` — tabla de comandos y respuestas.
- `docs/state_machine.md` — parser, cola, reintentos y sincronización.
- `docs/safety.md` — protecciones y estados seguros.
- `docs/flashing.md` — instalación paso a paso.
- `docs/recovery.md` — recuperación del firmware original.
- `docs/pending.md` — lo que falta por verificar físicamente.
- `docs/test_results.md` — resultados de compilación y pruebas.

## Licencia y atribución

El código del componente es original. El protocolo A5 se documenta a partir de la
documentación pública de **Taxom / Maxim Pivovarov** (`levoit-classic-300s-uart-protocol`,
CC BY-NC-SA 4.0) y del análisis del firmware Vesync-RTOS v3.0-831. El componente de
`alray31` se usó solo como referencia de diseño de entidades; no se copió su código.
Ver `LICENSE` y `docs/protocol.md` para la atribución.
