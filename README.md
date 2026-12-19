# Medidor de nivel hidrostático con transmisor 4–20 mA para dos líquidos inmiscibles

Transmisor de nivel basado en presión hidrostática con **dos tomas de presión** (MPX5010GP en el fondo y MPX10DP a 12 cm), conversión de 16 bits (ADS1115), procesamiento en **ESP32**, pantalla OLED y **salida 4–20 mA** tipo sumidero. Mide el nivel de un líquido homogéneo (Modo 1) o el nivel total y la interfaz agua–aceite (Modo 2).

<p align="center">
  <img src="docs/img/placa_montada.jpg" width="48%" alt="Placa de una cara montada">
  <img src="docs/img/prototipo_caja.jpg" width="48%" alt="Prototipo terminado con pantalla OLED">
</p>

## Datos académicos

| | |
|---|---|
| **Universidad** | Universidad Nacional de Piura |
| **Facultad** | Facultad de Ciencias |
| **Carrera** | Ingeniería Electrónica y Telecomunicaciones |
| **Curso** | Instrumentación Industrial |
| **Docente** | Mg. Ing. Yonatan Aguirre |
| **Entregable** | 3 – Diseño final, placa en KiCad, firmware definitivo e integración |
| **Año** | 2026 |

### Integrantes
- Bruno Córdova, Antonella Stefany
- Curo Jacinto, Mario Alberto
- Lizana Huancas, Fransel

## Principio de medición

```
Δp = ρ · g · h      →      h = Δp / (ρ · g)
```

| Modo | Líquido | Cálculo |
|---|---|---|
| 1 | Un solo líquido | `h = pA / s` (pA en cm de agua equivalente, s = densidad relativa) |
| 2 | Aceite sobre agua | `H = zC + pC / s_aceite` (nivel total) y `h_agua = (pA − s_aceite·H) / (1 − s_aceite)` |

- Toma A: MPX5010GP en z = 0 cm, con acondicionador analógico (MCP6002).
- Toma C: MPX10DP en z = 12 cm, leído en diferencial por el ADS1115 (PGA ±0,256 V).
- Columna de prueba de 35 cm; lazo configurable (por defecto 0 cm = 4 mA y 25 cm = 20 mA).

## Arquitectura

| Bloque | Componentes |
|---|---|
| Entrada 12 V | PTC 0,5 A, protección de polaridad con IRF9540N, zéner de 15 V |
| Fuente | Buck LM2576HV-ADJ de 12 V a 5,0 V; el ESP32 genera el riel de 3,3 V |
| Adquisición | ADS1115 (0x48): A0–A1 = MPX10DP, A2 = canal A, A3 = lectura de Rs |
| Salida 4–20 mA | DAC MCP4725 + MCP6002 + BS170, Rs = 100 Ω 0,1 %; el equipo mide su propia corriente |
| Interfaz | OLED 1,3" I²C (SH1106, librería U8g2), pulsador de modo, DS18B20 |

<p align="center">
  <img src="docs/img/esquematico.png" width="80%" alt="Esquemático">
</p>

## Contenido del repositorio

```
├── README.md
├── docs/
│   ├── Entregable3_Compendio_Final_v4.pdf     Informe completo (Entregables 1, 2 y 3)
│   └── img/                                   Fotos del prototipo, esquemático y PCB
├── firmware/
│   ├── v1/medidor_nivel/                      Firmware del prototipo V1 (ADC interno del ESP32)
│   └── v2_final/Transmisor_nivel/                 Firmware definitivo (ADS1115, MCP4725, OLED, 2 modos)
└── hardware/
    ├── kicad/                                 Proyecto KiCad 7 (esquemático + PCB de una cara) y BOM
    └── fabricacion_1_cara/                    Gerber, taladros, PDF para planchado, plano de montaje y puentes
```

## Firmware (v2)

**Entorno:** Arduino IDE 2.x con el core *esp32* de Espressif, placa **"ESP32 Dev Module"**.

**Librerías** (Gestor de librerías): Adafruit ADS1X15, Adafruit MCP4725, U8g2, OneWire, DallasTemperature.

**Pines:** SDA = 21, SCL = 22, 1-Wire = 19, SW1 = 18, alimentación por VIN (5 V). Si la pantalla se ve mal, cambiar `OLED_TIPO` (1 = SSD1306 128×64, 2 = SH1106 128×64, 3 = SSD1306 128×32).

**Comandos por monitor serie** (115200 baudios, con salto de línea). La calibración se guarda en memoria no volátil.

| Comando | Acción |
|---|---|
| `t` | Tara: cero de los dos canales (mangueras desconectadas) |
| `a <cm>` / `c <cm>` | Span del canal A / C con agua a `<cm>` sobre la punta del tubo |
| `n` | Invierte el signo del canal C |
| `m` | Cambia Modo 1 / Modo 2 (igual que SW1) |
| `d <rel>` / `o <rel>` | Densidad relativa del líquido (Modo 1) / del aceite (Modo 2) |
| `z <cm>` | Altura zC de la toma C |
| `l <cm>` / `r <cm>` | Nivel que da 4 mA (LRV) / 20 mA (URV) |
| `v <V>` | Tensión real del riel de 3,3 V (referencia del DAC) |
| `i <mA>` | Fuerza la corriente del lazo para pruebas; `i 0` vuelve a automático |
| `p` / `x` / `h` | Imprime parámetros / borra la calibración / ayuda |

## Hardware

La placa se diseñó en **KiCad 7** y se fabricó en **una cara** (baquelita, transferencia por planchado). Todo el cobre va en B.Cu y las 8 conexiones que no se pudieron enrutar se hacen con puentes de cable (`hardware/fabricacion_1_cara/puentes_de_cable.csv`). Los módulos (ESP32, ADS1115, MCP4725, OLED) van en zócalos hembra.

<p align="center">
  <img src="docs/img/pcb_1_cara.png" width="70%" alt="PCB de una cara">
</p>

Para fabricar:
1. Imprimir `plancha_pistas_espejo.pdf` a escala 100 % en impresora láser y transferir a la placa.
2. Atacar con ácido férrico, perforar según `Transmisor_nivel.drl`.
3. Soldar siguiendo `montaje_piezas_y_puentes.pdf` y colocar los 8 puentes.

## Puesta en marcha

1. Conectar 12 V en J1: debe encender el LED verde; medir 5,0 V en TP2 y 3,3 V en TP5.
2. Con RL = 250 Ω, forzar `i 4`, `i 12` e `i 20` y comparar con el multímetro en JP1. Ajustar `v` con el 3,3 V real si hay diferencia.
3. Desconectar las mangueras y enviar `t`.
4. Reconectar, llenar hasta un nivel conocido (por ejemplo 20 cm) y enviar `a 20` y `c 20`.
5. Fijar el rango con `l 0` y `r 25`. En Modo 2, ingresar la densidad del aceite con `o`.

## Resultados

- **V1:** barrido de 4 a 19 cm con error absoluto máximo de 0,2 cm y R² = 0,9998.
- **V2:** fuente en 5,04 V, pendiente del AFE ≈ 32 mV/cm, lectura diferencial estable del MPX10DP y lazo en 4,0 mA a nivel cero.
- Incertidumbre expandida (solo fuentes tipo B): U ≈ 0,08 cm.
- Costo del prototipo: ≈ S/ 350 (detalle en la Tabla 27 del informe).

## Datasheets

- [MPX5010 (NXP)](https://www.alldatasheet.es/datasheet-pdf/view/5186/MOTOROLA/MPX5010GP.html)
- [ADS1115 (Texas Instruments)](https://www.alldatasheet.es/datasheet-pdf/pdf/292735/TI/ADS1115.html)
