# Instalación y flasheo

> **No flashees el aparato sin autorización expresa de Christopher.** Este documento
> es un procedimiento; no se ha ejecutado sobre hardware real.

## 0. Antes de empezar

- El dump analizado es de un **ESP32 Xtensa** (no C3). Usa `--chip esp32`.
- El firmware original está en `firmware_analysis/original/levoit_full_flash.bin`
  (4 MiB, SHA-256 `5fdd9e27…`). **No lo modifiques.**
- Comprueba si hay Secure Boot o Flash Encryption leyendo los eFuses antes de
  escribir. No modifiques eFuses.
- Verifica los niveles de la cabecera UART: no conectes un TX de 5 V a un RX de 3.3 V.
- Ten a mano un adaptador USB-UART de 3.3 V y cables dupont.

## 1. Copia de seguridad completa

```bash
esptool.py --chip esp32 --port /dev/ttyUSB0 --baud 460800 \
  read_flash 0x0 0x400000 /root/levoit/backup_levoit_$(date +%Y%m%d).bin
sha256sum /root/levoit/backup_levoit_*.bin
```

- El tamaño debe ser exactamente `4194304` bytes.
- Guarda el SHA-256 y una copia en otro sitio.
- Compara con el dump original:

```bash
sha256sum /root/levoit/firmware_analysis/original/levoit_full_flash.bin
```

## 2. Verificar la integridad

```bash
esptool.py --chip esp32 --port /dev/ttyUSB0 verify_flash 0x0 \
  /root/levoit/backup_levoit_YYYYMMDD.bin
```

Si el backup no coincide, **no continúes**: repite la lectura con otra velocidad o
comprueba la alimentación.

## 3. Entrar en modo bootloader

- ESP32: GPIO0 a GND durante el reset; suelta GPIO0 después de entrar.
- ESP32-C3: GPIO9 a GND durante el reset.
- Si el módulo no expone los pads, localiza el conector de programación en la PCB.
- La alimentación debe ser estable; no alimentes el ESP32 desde el pin de 5 V sin
  verificar la adaptación.

## 4. Compilar

```bash
cd /root/levoit
./venv/bin/esphome compile examples/levoit_classic_300s.yaml
```

Salida esperada:

```
INFO Successfully compiled program.
```

Artefactos:

- `examples/.esphome/build/levoit-classic300s/build/firmware.factory.bin` — imagen
  completa para flasheo serie en `0x0`.
- `examples/.esphome/build/levoit-classic300s/build/firmware.ota.bin` — imagen OTA.

## 5. Flashear por serie

Opción A (recomendada, ESPHome gestiona bootloader/particiones):

```bash
./venv/bin/esphome run examples/levoit_classic_300s.yaml
```

Selecciona el puerto serie cuando lo pida.

Opción B (esptool directo con la imagen factory):

```bash
esptool.py --chip esp32 --port /dev/ttyUSB0 --baud 460800 \
  write_flash 0x0 examples/.esphome/build/levoit-classic300s/build/firmware.factory.bin
```

- No uses `firmware.ota.bin` para flasheo serie en `0x0`; es solo para OTA.
- Si el flasheo falla a 460800, baja a 115200.

## 6. Primeras pruebas seguras

1. **Modo pasivo:** usa `examples/levoit_debug.yaml` (`passive_mode: true`) para
   escuchar el UART sin transmitir. Comprueba que llegan tramas A5 y que el STATUS se
   decodifica.
2. **Solo lectura:** conecta el ESPHome a Home Assistant y observa humedad, temperatura,
   agua, depósito y modo.
3. **Consulta de estado:** pulsa el botón "Consultar estado" o llama a
   `request_status()`; debe llegar un `A5-12 len=20`.
4. **Comandos uno a uno:** empieza por `power off` (seguro), luego `display`, luego
   `night light`, y deja para el final `power on` y los modos de nebulización.
5. **Protecciones:** prueba con el depósito vacío y retirado; el componente debe
   bloquear el power-on y la nebulización.
6. **Fail-safe:** desconecta el UART y comprueba que, tras `status_timeout`, se envía
   un power OFF (si `fail_safe: true`).

## 7. OTA

- Configura `ota` con una contraseña en `secrets.yaml`.
- La primera OTA requiere que el dispositivo esté ya flasheado por serie y en la red.
- `esphome run examples/levoit_classic_300s.yaml` por red.
- No se ha probado en hardware real.

## 8. Recuperación

Ver `recovery.md`. En resumen:

```bash
esptool.py --chip esp32 --port /dev/ttyUSB0 --baud 460800 \
  write_flash 0x0 /root/levoit/firmware_analysis/original/levoit_full_flash.bin
```

## 9. Advertencias

- **No modifiques eFuses.**
- **No borres el dump original.**
- **No flashees sin autorización.**
- Si el aparato no arranca después del flasheo, no sigas probando a ciegas: vuelve al
  dump original y revisa la alimentación y el modo bootloader.
- Las primeras pruebas deben ser en modo pasivo; no actives actuadores hasta confirmar
  que el protocolo y los pines son correctos.
