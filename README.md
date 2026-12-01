# ParkSense — asistencia de estacionamiento

Prototipo para FRDM-MCXA156, C, MCUXpresso SDK 26.9.0 (versión del segundo parcial). Sin motor ni teclado. Compilación ARM y pruebas físicas pendientes. No es un sistema de seguridad automotriz certificado.

## Inicio rápido

1. Clonar este repositorio con GitHub Desktop. Abrir su carpeta en VS Code.
2. En MCUXpresso for VS Code agregar el proyecto existente (CMakeLists.txt), asociar el SDK y la placa frdmmcxa156, con Arm GNU Toolchain y LinkServer previamente instalados. La ruta PROJECT_BOARD_PORT_PATH reutiliza la configuración SDK de lpadc/polling; no hace falta importar otro ejemplo. Elegir Debug.
3. Build Project. Si falla, guardar el primer mensaje de error. No conectar periféricos aún.
4. Conectar solo USB MCU-Link J21, grabar y reanudar si se detiene en main. Abrir el puerto COM asignado a 115200 8N1. Enviar HELP o STATUS. Sin sensor se espera VALID=0 y FALLA; TEMP_OK=1 si responde el sensor integrado.
5. Con USB desconectado, conectar los periféricos uno a uno; enviar RESET después de conectar el HC-SR04.

## Conexiones propuestas

Verificar el esquema y la serigrafía antes de energizar. Tierras comunes. No aplicar 5 V directamente a ningún pin del MCU.

| Elemento | Placa | Observaciones |
|---|---|---|
| Potenciómetro | A0/J4-2 P1_10 ADC1_A8 | Extremos 3.3 V y GND; cursor A0 |
| LED PWM | J1-15 P3_12 | Resistencia 330 ohm–1 kohm |
| HC-SR04 TRIG | J1-6 P3_1 D2 | Salida 3.3 V |
| HC-SR04 ECHO | P3_28 J5-6 (verificar) | Divisor: ECHO — 1.2 kohm — nodo — 2 kohm — GND; nodo al MCU. Si solo dispone de 1 kohm, verificar tensión y tolerancias antes de conectar. |
| HC-SR04 VCC | 5 V | GND común |
| LCD SDA | P0_16 J2-18 | LPI2C0 |
| LCD SCL | P0_17 J2-20 | LPI2C0 |
| LCD VCC | 3.3 V solo si compatible | Si requiere 5 V, usar conversor de niveles bidireccional; no conectar pull-ups a 5 V al MCU. Ajustar contraste. |
| Buzzer activo | J1-10 P3_31 D4 | Señal activa alta; comprobar tensión y corriente. Si es de dos pines o corriente desconocida, usar transistor/MOSFET y alimentación adecuada; diodo si inductivo. No alimentar directamente desde GPIO. |
| DAC | P2_2 J2-9 | Medir con multímetro de alta impedancia; no conectar LED ni buzzer |
| SW2 | P1_7 | Integrado, activo bajo |

## Funcionamiento

AUTO: mide distancia, regula LED y activa alarma bajo el límite. Potenciómetro configura 10–100 cm, promedio de ocho muestras, histéresis 5 cm. PAUSA: desactiva alertas y conserva mediciones. MANUAL: ajusta PWM. FALLA: cinco medidas inválidas, recuperación mediante RESET o SW2. LCD muestra distancia, temperatura y modo/límite. DAC proporcional a distancia, 0–3723 para 0–300 cm (aprox. 0–3 V si referencia 3.3 V). P3T1755 a 0x48, respaldo 20 °C si falla. LCD con PCF8574, direcciones 0x27/0x3F, mapa típico RS=P0 RW=P1 E=P2 BL=P3 D4–D7=P4–P7.

Comandos: HELP, STATUS, START, STOP, RESET, MODE AUTO, MODE MANUAL, DUTY 0..100 (solo manual). Telemetría cada segundo; Dmm en mm, TEMPc100 en centésimas, VALID=0 indica medida inválida.

## Recursos

CTIMER0 captura ECHO (CT_INP12), 1 us nominal; timeout 30 ms, medición cada 70 ms. CTIMER1 PWM 1 kHz, MAT2 salida, MAT3 período. CTIMER2 tick 1 ms. ADC1 A8; DAC0 12 bits. LPI2C0 100 kHz; LPUART0 115200 8N1 con buffers circulares. GPIO SW2 interrupción por flancos y antirrebote 30 ms.

## Pruebas

Ejecutar en PC: `cc -std=c11 -Wall -Wextra -Werror -Isrc tests/test_logic.c -o test_logic` y `./test_logic`. La prueba lógica no verifica periféricos. Pendientes: compilación SDK, monitor serial, LCD, temperatura, ADC, distancia, LED PWM, buzzer con adaptación segura, pausa/reanudación, fallo/recuperación y DAC con multímetro. Registrar resultados reales.

Código adaptado de los parciales anteriores (https://github.com/thaliaaminishapimentel/thaliaparcial2micro y https://github.com/thaliaaminishapimentel/Examen_1_Microcontrollers_Thalia). Referencias: https://github.com/nxp-mcuxpresso/mcuxsdk-examples y https://www.nxp.com/docs/en/user-manual/UM12121.pdf.
