# Hardware del Levoit Classic 300S

Este documento separa lo **confirmado por el firmware**, lo **deducido** y lo
**pendiente de verificación física**. No se ha abierto ni medido el aparato.

## Arquitectura general

El Classic 300S no es un ESP32 que controle directamente todos los actuadores.
Es un **módulo ESP32 de comunicaciones** conectado por UART a un **microcontrolador
secundario** que gobierna el humidificador. El ESP32 aporta Wi-Fi, la nube y la app;
el MCU conserva los controles locales, los sensores y las protecciones.

```
        Wi-Fi / nube                         UART 9600 8N1
  App / HA  <---->  ESP32 (módulo)  <-------------------------->  MCU secundario
                                                                    |
                                          +-------------------------+-------------------------+
                                          |            |            |            |            |
                                       sensor       display      botones      relé fan    transductor
                                       humedad/temp  AiP650E     táctiles     /LEDs       ultrasónico
```

## Componentes

| Elemento | Identificación | Fuente | Confianza |
|---|---|---|---|
| Módulo ESP32 | ESP32-SOLO-1C / ESP32-S0WD (variante del dump, Xtensa) | Firmware (segmentos Xtensa) + notas de terceros | **Alta** para ESP32 Xtensa; **media** para el módulo exacto |
| Variante C3 | ESP32-C3-SOLO-1 en otras revisiones | Notas de terceros | **Baja**; no es la del dump analizado |
| MCU secundario | SinOne SC92F84A (8051 1T, 16 KB flash, 1 KB SRAM, TouchKey, ADC 12 bits, 6 PWM) | Notas de hardware de terceros | **Media**, no verificado en PCB |
| Display | AiP650E | Notas de hardware de terceros | **Media**, no verificado en PCB |
| Enlace ESP32–MCU | UART 9600 8N1 | Documentación A5 + firmware (parser/sender) | **Alta** para el protocolo; **baja** para los pines |
| Pines UART | GPIO16 (RX) / GPIO17 (TX) en ESP32-SOLO; GPIO18/19 en C3 | Notas de terceros | **Baja**, pendiente de continuidad |
| Alimentación | Cabecera de 5 V con adaptación de nivel en la placa del módulo | Notas de terceros | **Baja**, pendiente de medición |

## Sensores y actuadores

| Elemento | Información requerida | Estado |
|---|---|---|
| Sensor de humedad | Modelo, interfaz y procesamiento | **No identificado**; el MCU lo lee y reporta el valor en el STATUS |
| Sensor de temperatura | Modelo e interfaz | **No identificado**; el MCU reporta °C en el STATUS |
| Sensor de nivel de agua | Funcionamiento y detección | **No identificado**; el MCU reporta `water_empty` en el STATUS |
| Sensor de depósito | Presencia y estado | **No identificado**; el MCU reporta `tank_removed` en el STATUS |
| Transductor ultrasónico | Control y regulación | Gobernado por el MCU; el ESP solo envía nivel/modo |
| Ventilador | Encendido y regulación | Gobernado por el MCU; no hay GPIO del ESP confirmado |
| Pantalla | Protocolo y control | AiP650E (terceros); el ESP envía `display` ON/OFF por A5 |
| Botones | GPIO o protocolo | Táctiles, gestionados por el MCU; el ESP recibe eventos `A5-02` |
| Iluminación | Control y regulación | LED de luz nocturna; el ESP envía brillo 0–100 por A5 |
| Indicadores LED | Asignación y comportamiento | No identificados |
| Zumbador | Control, si existe | No identificado |
| MCU secundario | Protocolo de comunicación | A5 por UART; ver `protocol.md` |
| Protecciones | Condiciones y mecanismos | El MCU conserva los interlocks; el ESP añade bloqueos de seguridad |

## Tabla de GPIO

La tabla completa está en `gpio_mapping.md`. Resumen:

- **Confirmado en firmware:** el ESP32 inicializa UART0 en `0x40080f58`, pero no se
  ha confirmado que el enlace A5 use UART0, UART1 o UART2.
- **Deducido de terceros:** GPIO16/17 para ESP32-SOLO (UART2) y GPIO18/19 para C3.
- **No confirmado:** ningún GPIO de actuador en el ESP32; los actuadores están en
  el MCU.

## Alimentación y niveles

- La cabecera entre el módulo y la placa principal sería de **5 V**.
- La adaptación de nivel estaría en la placa del módulo, no en la placa principal.
- **No conectar un TX de 5 V directamente a un RX de 3.3 V.** Verificar con multímetro
  y, si hace falta, usar un adaptador de nivel.
- El ESP32 se alimenta a 3.3 V; el módulo tiene su propio regulador.

## Programación / flasheo

- El dump es de un ESP32 Xtensa (no C3): los segmentos y el ISA lo confirman.
- Para flashear el ESP32 hará falta acceso a los pines de arranque/UART0 o a los pads
  del módulo. No se ha identificado físicamente el conector.
- En la variante C3, el flasheo iría por GPIO20/21 y GPIO9 como BOOT (terceros).
- **No modificar eFuses ni Secure Boot sin verificar antes.**

## Pendiente de verificación física

1. Fotos de la PCB por ambas caras.
2. Referencias de los chips (ESP32, MCU, display, sensores).
3. Continuidad de GPIO16/17 (o 18/19) hasta el MCU.
4. Medición de niveles en la cabecera UART en reposo y durante la comunicación.
5. Captura UART a 9600 8N1 durante el arranque.
6. Confirmación del modelo exacto del módulo ESP32.
