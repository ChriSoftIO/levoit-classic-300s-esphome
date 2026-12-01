# Mapa de GPIO

> **Aviso:** no se ha verificado físicamente ningún pin. Las filas marcadas como
> **terceros** proceden de documentación pública de otros usuarios; las marcadas
> como **firmware** proceden del análisis del dump, pero no identifican el pin.

## Tabla

| GPIO | Dirección | Función | Modo | Estado inicial | Referencia en firmware | Confianza |
|---|---|---|---|---|---|---|
| GPIO16 | Entrada | UART RX del enlace A5 (ESP32-SOLO, UART2) | UART | Flotante/alta | No confirmado; notas de terceros | **Baja** |
| GPIO17 | Salida | UART TX del enlace A5 (ESP32-SOLO, UART2) | UART | Alta | No confirmado; notas de terceros | **Baja** |
| GPIO18 | Entrada | UART RX del enlace A5 (ESP32-C3) | UART | Flotante/alta | No aplica al dump Xtensa | **Baja** |
| GPIO19 | Salida | UART TX del enlace A5 (ESP32-C3) | UART | Alta | No aplica al dump Xtensa | **Baja** |
| GPIO20 | Entrada | UART RX de flasheo (C3) | UART | — | No aplica al dump Xtensa | **Baja** |
| GPIO21 | Salida | UART TX de flasheo (C3) | UART | — | No aplica al dump Xtensa | **Baja** |
| GPIO9 | Entrada | BOOT (C3) | GPIO | Alta | No aplica al dump Xtensa | **Baja** |
| GPIO1 | Salida | UART0 TX (consola/Log o A5) | UART | Alta | UART0 inicializada en `0x40080f58` | **Media** (UART0 existe; uso no confirmado) |
| GPIO3 | Entrada | UART0 RX (consola/Log o A5) | UART | Flotante/alta | UART0 inicializada en `0x40080f58` | **Media** (UART0 existe; uso no confirmado) |

## Implementación de `uart_set_pin` localizada

En el análisis del IROM se localizó una función compatible con `uart_set_pin` en
`0x40132364`:

- Valida `uart_num < 3` y los rangos de pin (`<= 39`, `<= 33`).
- Llama a `gpio_matrix_out` (`0x40009f0c`) para TX/RTS y a `gpio_matrix_in`
  (`0x40009edc`) para RX/CTS.
- Usa la tabla de señales UART en `0x3f41c600`.

Sin embargo, **no se ha encontrado ninguna llamada ni puntero a `0x40132364`** en
el dump. Esto indica que esa copia de `uart_set_pin` no se usa, o que la
configuración de pines se hace en ROM o por defecto. Por tanto, no se puede
confirmar que el enlace A5 use GPIO16/17; también es posible que use los pines por
defecto de UART0 (GPIO1/3) o que el módulo tenga la conexión en otro pin.

## Lo que **no** está confirmado

- No se ha identificado ningún GPIO del ESP32 que controle directamente el ventilador,
  el transductor ultrasónico, el display, los LEDs o los botones. Esos elementos
  pertenecen al MCU secundario.
- No se ha confirmado que el enlace A5 use UART2 (GPIO16/17) ni UART0 (GPIO1/3).
  El firmware inicializa UART0, pero el enlace podría usar otra instancia.
- No se ha confirmado el nivel lógico de la cabecera (3.3 V o 5 V).
- No se ha confirmado la asignación de pines en la PCB del módulo.

## Cómo verificarlo

1. Localizar en la PCB del módulo los pads o la cabecera que van al MCU.
2. Con el aparato apagado, medir continuidad entre esos pads y GPIO16/17 (o 18/19).
3. Con el aparato encendido, medir en reposo y durante la comunicación:
   - TX del ESP32: debe oscilar alrededor de 3.3 V (o el nivel adaptado).
   - RX del ESP32: no debe superar 3.3 V.
4. Capturar con un analizador lógico o un adaptador USB-UART a 9600 8N1.
5. Comparar la captura con las tramas de `protocol.md`.

## Nota sobre el firmware

El bloque `0x4017667c–0x4017717c` contiene las funciones `humidifier_uart_*` y los
opcodes A5; el parser está en `0x40121da0` y el sender en `0x401812c0`. Eso confirma
que el ESP32 habla A5, pero **no** dice qué pines usa. La asignación de pines debe
salir de la PCB o de una captura física.
