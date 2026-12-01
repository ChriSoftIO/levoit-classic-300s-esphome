# Pendientes y verificación física

Este documento enumera lo que **no** se ha podido confirmar con el dump y lo que
hace falta para cerrar el proyecto. No se ha flasheado ni medido el aparato.

## 1. Hardware

| Pendiente | Qué necesito |
|---|---|
| Modelo exacto del módulo ESP32 | Foto de la PCB y lectura de la serigrafía del módulo |
| MCU secundario | Foto y referencia del chip (¿SinOne SC92F84A?) |
| Display | Foto y referencia (¿AiP650E?) |
| Pines UART | Continuidad entre los pads del módulo y GPIO16/17 (o 18/19) |
| Niveles eléctricos | Medición en reposo y durante la comunicación (3.3 V/5 V) |
| Alimentación | Esquema o medición de la cabecera de 5 V |
| Sensores | Modelo y conexión del sensor de humedad/temperatura, nivel de agua y depósito |
| Actuadores | Conexión del ventilador, transductor ultrasónico y LEDs |
| Botones | Tipo (táctil/capacitivo) y conexión al MCU |
| Zumbador | Existencia y control |

## 2. Protocolo

| Pendiente | Cómo verificarlo |
|---|---|
| Instancia UART (0/1/2) | Captura en los pines y comparación con el firmware |
| Velocidad real | Analizador lógico a 9600 8N1; probar 9600 y 115200 |
| Tiempos de ACK/NACK | Captura con timestamps |
| Semántica de AUTO/SLEEP | Probar `0x4080`/`0x4082` con distintos objetivos y observar el STATUS |
| Bytes `09 05 01` | Comparar capturas con distintos modos |
| `0xA129` (sync preamble) | Captura del arranque y de los cambios de modo |
| Códigos de error | Provocar agua vacía, depósito retirado y sensor desconectado |
| NACK `0x34`/`0x14` | Probar valores fuera de rango y estados bloqueados |
| Eventos de botón | Capturar pulsaciones de 5 s y 15 s |
| Comportamiento del display | Probar ON/OFF y valores intermedios |
| Temporizador | Ver si el MCU cuenta o solo muestra el icono |
| Horas de funcionamiento | Ver si el MCU las reporta o solo el ESP las cuenta |
| Aviso de mantenimiento | Ver qué comando/estado lo activa |

## 3. Firmware

| Pendiente | Cómo verificarlo |
|---|---|
| Secure Boot | Leer eFuses (`espefuse.py summary`) |
| Flash Encryption | Leer eFuses y comprobar si el dump está cifrado |
| Bootloader | Extraer y analizar la región `0x1000` |
| Tareas FreeRTOS | Reconstruir la tabla de tareas (no realizada) |
| `usercfg` | Analizar la partición `0x310000` |
| `historydata` | Analizar la partición `0x330000` |
| `log` | Analizar la partición `0x370000` |
| Librerías | Identificar Wi-Fi, lwIP, mbedTLS y componentes de VeSync |
| Funciones no mapeadas | Revisar el resto de `humidifier_uart_*` y el bloque `0x4017717c+` |

## 4. Componente

| Pendiente | Estado |
|---|---|
| Prueba con hardware real | No realizada |
| Prueba de OTA | No realizada |
| Prueba de recuperación | No realizada |
| Prueba de pérdida de Wi-Fi | No realizada |
| Prueba de pérdida de UART | Solo simulada (fail-safe) |
| Prueba de botones físicos | Solo simulada con eventos |
| Prueba de temporizador | Solo en host |
| Prueba de horas de funcionamiento | Solo en host |
| Prueba de mantenimiento | Solo en host |
| Prueba de display | Solo en host/simulador |
| Prueba de luz nocturna | Solo en host/simulador; el manual oficial confirma 50/100/Off |
| Prueba del selector Apagada/Media/Alta | Validado en host y `esphome config`; falta verlo en HA y en el aparato |
| Prueba de modos AUTO/SLEEP | Solo en host/simulador |
| Objetivo guardado en MANUAL/apagado | Solo en host; falta confirmar en el MCU real que se aplica al pasar a AUTO/SLEEP |
| Slider de humedad objetivo en HA | Validado en `esphome config`; falta verlo en Home Assistant real |
| Diagnóstico oculto por defecto en HA | `disabled_by_default: true` generado; falta confirmar que HA lo respeta |
| `comm_state = OK` en el logbook de HA | Entidad deshabilitada por defecto; falta confirmar que no aparece |

## 5. Seguridad

| Pendiente | Riesgo |
|---|---|
| Confirmar interlocks del MCU | No se pueden eludir sin verificar |
| Confirmar fail-safe | El MCU podría no aceptar power OFF en todos los estados |
| Confirmar niveles 5 V/3.3 V | Riesgo de dañar el ESP32 o el MCU |
| Confirmar pines | Riesgo de cortocircuito o comunicación errónea |
| Confirmar Secure Boot/Flash Encryption | Riesgo de brick irreversible |
| No modificar eFuses | Regla absoluta |

## 6. Lo que necesito de Christopher

Para continuar más allá de lo que permite el dump:

1. **Fotos de la PCB** por ambas caras, con buena luz y enfoque.
2. **Referencias de los chips** (ESP32, MCU, display, sensores).
3. **Mediciones de continuidad** entre los pads del módulo y el MCU.
4. **Mediciones de tensión** en la cabecera UART (reposo y comunicación).
5. **Captura UART** a 9600 8N1 durante el arranque y una operación normal.
6. **Confirmación del modelo** del módulo ESP32 (¿SOLO-1C? ¿C3?).
7. **Autorización expresa** para flashear y para hacer pruebas físicas.
8. **Estado de los eFuses** (Secure Boot/Flash Encryption) antes de flashear.

Sin esos datos, el componente está implementado y validado en host, pero **no** se
puede declarar validado en hardware real.

## 7. Orden recomendado de pruebas físicas

1. Modo pasivo: escuchar el UART y decodificar el STATUS.
2. `query_status` solamente.
3. `power off` (seguro).
4. `display` ON/OFF.
5. `night light` 0/50/100.
6. `target humidity` 30/55/80.
7. `manual level` 1/5/9.
8. `stop-at-target` ON/OFF.
9. `AUTO`/`SLEEP` con objetivos.
10. `power on` con agua y depósito correctos.
11. Protecciones: agua vacía, depósito retirado.
12. Fail-safe: desconectar UART.
13. Temporizador y botones físicos.
14. OTA y recuperación.

Cada paso debe repetirse con captura UART y comparación con `protocol.md`.
