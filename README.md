# Medidor de nivel hidrostático con transmisor 4–20 mA para dos líquidos inmiscibles

Prototipo **V1** de un medidor de nivel basado en presión hidrostática (sensor MPX5010GP + ESP32), con diseño de acondicionamiento analógico (AFE) y lazo de corriente 4–20 mA verificados en simulación.

## Datos académicos

| | |
|---|---|
| **Universidad** | Universidad Nacional de Piura |
| **Facultad** | Facultad de Ciencias |
| **Carrera** | Ingeniería Electrónica y Telecomunicaciones |
| **Curso** | Instrumentación Industrial |
| **Docente** | Mg. Ing. Yonatan Aguirre |
| **Entregable** | 2 – Implementación del prototipo V1 y verificación funcional de la cadena de medición |
| **Año** | 2026 |

### Integrantes
- Bruno Córdova, Antonella Stefany
- Curo Jacinto, Mario Alberto
- Lizana Huancas, Fransel

## Descripción del proyecto

El sistema mide el nivel de una columna de líquido a partir de la presión hidrostática:

```
Δp = ρ · g · h      →      h = Δp / (ρ · g)
```

- **Rango de diseño:** 0 a 85 cm, salida normalizada 4–20 mA (4 mA = 0 cm, 20 mA = 85 cm).
- **Aplicación final:** columna con dos líquidos inmiscibles (agua y aceite), con tres sensores a 0, 10 y 35 cm.

### Estado del V1

| Bloque | Estado |
|---|---|
| Sensor MPX5010GP + ESP32 (lectura de nivel en cm) | **Implementado y medido (real)**, de 4 a 19 cm |
| AFE de 3 canales (offset, buffer, diferencial, filtro, clamps) | Simulado en Proteus |
| Lazo 4–20 mA (etapa V/I, Rs = 100 Ω) | Simulado en Proteus |
| Protección de polaridad inversa | Simulada en Proteus |
| ADS1115, MCP4725, OLED, DS18B20, RS-485, modo agua-aceite | Diseño y cálculo; pruebas en V2 |


## Firmware

**Hardware:** ESP32 + sensor MPX5010GP alimentado con 5 V. La salida del sensor pasa por un divisor 10 kΩ / 10 kΩ hacia el **GPIO13**.

```
Vout sensor ─ 10k ─┬─ GPIO13 (ESP32)
                   └─ 10k ─ GND
```

**Qué hace:**
1. Lee el pin con promedio de 64 muestras.
2. Convierte a tensión del sensor y luego a presión (datasheet: `Vout = Vs·(0,09·P + 0,04)`).
3. Calcula `h = Δp/(ρ·g)` y suma la altura de la punta del tubo (1 cm) para obtener el nivel.
4. Imprime los resultados por el monitor serie a **115200 baudios** (≈ 1,6 lecturas/s).

**Calibración por monitor serie** (enviar el comando con salto de línea):

| Comando | Acción |
|---|---|
| `t` | Ajusta el cero con el tubo fuera del agua (guarda `V_CERO`) |
| `cN` (ej. `c4`) | Ajusta `FACTOR_CAL` con un nivel real de N cm medido con regla |

Los valores obtenidos deben copiarse a las constantes `V_CERO` y `FACTOR_CAL` del código.

**Entorno:** Arduino IDE 2.x con el core *esp32* de Espressif. No requiere librerías externas.

## Resultados del V1 (datos reales)

Barrido de 4 a 19 cm con regla como referencia: pendiente nivel medido vs. referencia de 1,005 (R² = 0,9998) y error absoluto máximo de 0,2 cm. Detalles, limitaciones y plan V2 en el informe entregado en el aula virtual.

> El ensayo cubre ≈ 22 % del rango de diseño. Los resultados no se extrapolan a 85 cm.

## Contenido del repositorio

```
├── README.md
├── .gitignore
└── firmware/medidor_nivel/medidor_nivel.ino   Firmware de adquisición y procesamiento (ESP32)
```

Las simulaciones (Proteus), los datos en CSV, el video y el informe se entregan en el aula virtual.

## Datasheets

- [MPX5010 (Motorola/NXP)](https://www.alldatasheet.es/datasheet-pdf/view/5186/MOTOROLA/MPX5010GP.html)
- [ADS1115 (Texas Instruments)](https://www.alldatasheet.es/datasheet-pdf/pdf/292735/TI/ADS1115.html)
