# Seguridad y funcionamiento autónomo

## Principio de diseño

El ESP32 **no acciona actuadores directamente**. Solo envía comandos A5 al MCU
secundario, que conserva los interlocks de fábrica (sin agua, depósito ausente,
parada por humedad objetivo). El componente añade una capa de seguridad en el ESP
para no enviar comandos peligrosos cuando el estado es desconocido.

## Protecciones del MCU (no se eluden)

| Protección | Comportamiento esperado | Confianza |
|---|---|---|
| Funcionamiento sin agua | El MCU rechaza o apaga la nebulización | **Alta** (documentación y STATUS) |
| Depósito ausente | El MCU rechaza o apaga la nebulización | **Alta** (documentación y STATUS) |
| Parada por humedad objetivo | El MCU detiene la nebulización al alcanzar el objetivo | **Alta** (documentación) |
| Sobretemperatura | No identificada; posible protección del MCU | **Baja** |
| Sensor defectuoso | Reporte de error en el STATUS | **Media** |
| Watchdog | FreeRTOS/ESP-IDF en el ESP; el MCU tiene el suyo | **Media** |

El componente **no** intenta sustituir estos interlocks ni accionar el transductor
por GPIO.

## Protecciones del componente

### 1. Lockout de arranque

Antes del primer STATUS completo:

- Se permite `query_status`, `timer_logo`, `sync_preamble` y `power OFF`.
- Se rechazan todos los demás comandos de actuador.
- `set_power(true)` se bloquea explícitamente.

Motivo: al arrancar, el ESP no conoce el estado de agua/depósito; un power-on
prematuro podría ser inseguro.

### 2. Bloqueo por agua/depósito

Con `block_on_water_empty: true` (por defecto):

- `set_power(true)` se bloquea si `water_empty_` o `tank_removed_`.
- `set_mode`, `set_manual_level`, `set_auto_target`, `set_sleep_target` se bloquean
  si `block_mist_without_water` está activo y el estado reporta agua vacía/depósito
  retirado.
- El apagado (`set_power(false)`) **nunca** se bloquea.

### 3. Fail-safe por pérdida de enlace

Con `fail_safe: true` (por defecto):

- Si no llega ningún STATUS durante `status_timeout` (45 s por defecto), el estado
  pasa a `STALE`.
- Se envía un `power OFF` una sola vez.
- Al recibir un STATUS nuevo, se rearma.

### 4. Modo pasivo

`passive_mode: true`:

- No se transmite nada.
- Solo se leen y decodifican tramas.
- Útil para las primeras capturas y para verificar pines sin riesgo.

### 5. Comandos no expuestos

No se exponen `0xD004`, `0xD005`, `0xD101` ni `0xD007` (reboot MCU) porque su efecto
no está suficientemente verificado o es peligroso.

## Estados seguros

| Situación | Estado seguro |
|---|---|
| Arranque sin STATUS | Sin actuadores; solo query/timer/sync/power-off |
| STATUS con `water_empty` | Nebulización bloqueada; power-on bloqueado |
| STATUS con `tank_removed` | Nebulización bloqueada; power-on bloqueado |
| Enlace perdido | Power OFF de fail-safe |
| Comando rechazado (NACK) | No se reintenta; se informa del NACK |
| Comando sin respuesta | Reintentos y timeout; se libera la cola |
| Error del MCU | Se publica el código; no se fuerza el actuador |
| Pérdida de Wi-Fi/HA | El MCU sigue funcionando; el ESP no envía comandos nuevos |
| OTA | El estado seguro depende del MCU; no se envían comandos durante el reinicio |

## Pérdida de Wi-Fi o Home Assistant

El humidificador puede funcionar de forma autónoma: el MCU mantiene el control local
y los botones físicos. El ESPHome no necesita Internet para hablar por UART con el
MCU. Si se pierde Wi-Fi, el ESP sigue leyendo el STATUS y aplicando el fail-safe si
el enlace UART falla.

## OTA y reinicios

- Durante una actualización OTA, el ESP se reinicia; el MCU conserva su estado.
- El componente no envía comandos de actuador hasta recibir el primer STATUS tras el
  reinicio.
- No se ha probado una OTA en hardware real.

## Limitaciones y advertencias

- **No se ha realizado ninguna prueba física.** Las protecciones del MCU se deducen
  de la documentación y del STATUS, no de una traza real.
- El fail-safe es una decisión de diseño; no está confirmado que el MCU acepte el
  power OFF en todos los estados.
- El lockout de arranque puede hacer que un switch configurado como `restore_mode`
  ON no encienda el aparato hasta que llegue el primer STATUS; es intencional.
- No se debe flashear ni modificar eFuses sin verificar antes Secure Boot/Flash
  Encryption.
- Las primeras pruebas físicas deben hacerse en modo pasivo y, después, comando a
  comando, empezando por `query_status`.
