# Resultados de compilación y pruebas

**Fecha:** 2026-12-01 (CET)
**Versión del componente:** `0.1.1`
**Entorno:** ESPHome 2026.11.1, Python 3.13, host Linux (contenedor Hermes), toolchain ESP32.

> **Aviso:** no se ha capturado el UART real ni se ha flasheado el aparato desde
> este entorno. El usuario ha realizado una primera prueba física básica; el
> arreglo de humedad objetivo de 0.1.1 está validado en host/simulador, pero
> queda pendiente de confirmación en el aparato. Los resultados de abajo son de
> host, simulación y compilación.

## 1. Configuración YAML

| Comando | Resultado |
|---|---|
| `esphome config examples/levoit_classic_300s.yaml` | `INFO Configuration is valid!` |
| `esphome config examples/levoit_debug.yaml` | `INFO Configuration is valid!` |

## 2. Compilación ESP32

### Ejemplo completo

```text
INFO Build Info: config_hash=0x4df4aa96 build_time_str=2026-12-01 01:10:33 +0100
RAM:   [==        ]  24.4% (used 44160 bytes from 180736 bytes)
Flash: [=====     ]  47.7% (used 875485 bytes from 1835008 bytes)
INFO Successfully compiled program.
```

Artefactos:

- `examples/.esphome/build/levoit-classic300s/build/firmware.factory.bin`
- `examples/.esphome/build/levoit-classic300s/build/firmware.ota.bin`
- `examples/.esphome/build/levoit-classic300s/build/firmware.elf`

### Diagnóstico pasivo

```text
INFO Build Info: config_hash=0x925d1cc2 build_time_str=2026-12-01 01:12:19 +0100
RAM:   [==        ]  24.0% (used 43440 bytes from 180736 bytes)
Flash: [=====     ]  46.6% (used 854301 bytes from 1835008 bytes)
INFO Successfully compiled program.
```

El YAML de diagnóstico **no declara** switch, number, select, light ni button; la
compilación confirma que las guardas `USE_*` permiten compilar solo el hub y los
sensores.

## 3. Pruebas unitarias

| Prueba | Comando | Resultado |
|---|---|---|
| C++ del protocolo A5 | `g++ -std=c++17 -Wall -Wextra tests/test_a5_protocol.cpp -o /tmp/test_a5 && /tmp/test_a5` | `All A5 protocol tests passed` |
| Python de protocolo/simulador | `python3 -m unittest discover -s tests -p "test_*.py"` | `Ran 13 tests … OK` |

## 4. Integración host contra el simulador

```text
$ tests/run_host_test.sh 8
...
[01:10:02][I][levoit_classic_300s:364]: First status: power=NO mode=AUTO humidity=52% target=45% temp=21 C water_empty=NO tank_removed=NO
HOST TEST: PASS (status frame received and decoded)
```

- El binario host se ejecuta contra `tools/mcu_simulator.py` por PTY.
- Se reciben ACK de los comandos y el STATUS de 20 bytes.
- **No** aparece el aviso `took a long time for an operation (101 ms)` tras el
  arreglo del `loop()`.

## 5. Prueba de seguridad con agua vacía

```text
$ tests/run_host_test_safety.sh 8
...
[01:10:16][W][levoit_classic_300s:568]: Power-on blocked by safety policy (water_empty=YES tank_removed=NO)
[01:10:19][W][levoit_classic_300s:568]: Power-on blocked by safety policy (water_empty=YES tank_removed=NO)
[01:10:22][W][levoit_classic_300s:568]: Power-on blocked by safety policy (water_empty=YES tank_removed=NO)
SAFETY TEST: PASS (power-on blocked with water empty)
```

- El simulador arranca con `water_empty=True`.
- El componente no transmite la trama de power-on.
- El lockout de arranque y la política de seguridad funcionan en conjunto.

## 6. Resultados no realizados

| Prueba | Estado |
|---|---|
| Flasheo serie | No realizado |
| Flasheo OTA | No realizado |
| Recuperación con el dump original | No realizado |
| Captura UART real | No realizada |
| Medición de pines/niveles | No realizada |
| Comportamiento real del MCU | No realizado |
| Botones físicos | Solo simulado con eventos |
| Pérdida de Wi-Fi/HA | No realizado |
| Pérdida de UART en hardware | Solo simulada (fail-safe) |
| Temporizador/horas de funcionamiento | Solo host |
| Secure Boot/Flash Encryption | Parcial: sin firma ni cifrado en el dump; eFuses sin leer |

## 7. Conclusión

El componente está **implementado**, **compila para ESP32** y **validado en host y
simulación**. No está validado en hardware real; las pruebas físicas quedan
pendientes de autorización, mediciones y captura UART (ver `docs/pending.md`).
