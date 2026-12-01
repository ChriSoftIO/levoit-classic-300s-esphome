# Recuperación del firmware original

## Requisitos

- Dump original intacto:
  `/root/levoit/firmware_analysis/original/levoit_full_flash.bin`
- SHA-256 esperado:
  `5fdd9e276bf1c78981d05eedda495a1ef3aeba4ec504aa8542e48eeb4b4fe403`
- Adaptador USB-UART de 3.3 V.
- Acceso a los pads de bootloader (GPIO0 a GND en ESP32; GPIO9 en C3).

## 1. Verificar el dump

```bash
sha256sum /root/levoit/firmware_analysis/original/levoit_full_flash.bin
```

Debe coincidir con el hash esperado. Si no coincide, **no lo uses**: busca otra copia.

## 2. Entrar en modo bootloader

- ESP32: GPIO0 a GND durante el reset; suelta GPIO0 después.
- C3: GPIO9 a GND durante el reset.
- Comprueba que el puerto aparece:

```bash
esptool.py --chip esp32 --port /dev/ttyUSB0 chip_id
```

## 3. Restaurar el dump completo

```bash
esptool.py --chip esp32 --port /dev/ttyUSB0 --baud 460800 \
  write_flash 0x0 /root/levoit/firmware_analysis/original/levoit_full_flash.bin
```

- Se escribe en `0x0` porque es un dump completo (bootloader + tabla + otadata +
  apps + NVS + usercfg + historydata + log).
- No escribas solo la app: perderías la tabla de particiones y otadata.

## 4. Verificar

```bash
esptool.py --chip esp32 --port /dev/ttyUSB0 verify_flash 0x0 \
  /root/levoit/firmware_analysis/original/levoit_full_flash.bin
```

Después, reinicia y comprueba el log serie. Debe aparecer la versión
`Vesync-RTOS_v3.0-831-ge75d2533b`.

## 5. Si no arranca

1. Comprueba la alimentación (3.3 V/5 V según la placa).
2. Comprueba que GPIO0/GPIO9 estén en el nivel correcto.
3. Prueba a 115200 baudios.
4. Verifica que el chip es ESP32 (no C3) y que el flash es de 4 MiB.
5. Lee el estado de los eFuses:
   ```bash
   esptool.py --chip esp32 --port /dev/ttyUSB0 read_mac
   esptool.py --chip esp32 --port /dev/ttyUSB0 summary
   ```
6. Si Secure Boot/Flash Encryption están activos, el dump puede no arrancar en otro
   chip o tras un borrado; **no modifiques eFuses**.
7. Si el bootloader está dañado, el dump completo debería restaurarlo; si no,
   necesitarás un programador externo o un recovery por UART.

## 6. OTA y rollback

- El firmware original usa `otadata` para elegir `ota_0`/`ota_1`. Al restaurar el dump
  completo se restauran ambas apps y `otadata`.
- Si solo necesitas volver a la app original y conservas la tabla de particiones,
  puedes escribir `ota_0`/`ota_1` y `otadata` por separado, pero es más arriesgado.
- Recomendación: restaura siempre el dump completo.

## 7. Advertencias

- **No borres el dump original.**
- **No modifiques eFuses.**
- **No flashees sin autorización.**
- Si no estás seguro, para y pide ayuda.
