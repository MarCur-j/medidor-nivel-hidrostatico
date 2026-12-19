// Medidor de nivel hidrostático - MPX5010GP + ESP32
// Salida del sensor (pin 1) -> 10k -> GPIO13 (D13) -> 10k -> GND
//
// Fórmula usada:  Δp = ρ · g · h   ->   h = Δp / (ρ · g)
//



const int   PIN_SENSOR      = 13;      // D13 (ADC2: no funciona con WiFi activo)
const float VS              = 5.09;    // Voltaje real de alimentación del sensor
const float R_ARRIBA        = 10000.0; // Resistencia entre Vout del sensor y D13
const float R_ABAJO         = 10000.0; // Resistencia entre D13 y GND
const int   MUESTRAS        = 64;      // Promedio para reducir ruido

// Constantes físicas (fórmula del ingeniero)
const float RHO = 1000.0;              // Densidad del agua [kg/m3]
const float G   = 9.81;                // Gravedad [m/s2]

// Datos del recipiente
const float ALTURA_TUBO_CM   = 1.0;    // Distancia de la punta del tubo a la base
const float ALTURA_RECIP_CM  = 24.0;   // Altura total del recipiente
const float DIAMETRO_INT_CM  = 0.0;    // Diámetro interior del recipiente (0 = no calcular volumen)


float V_CERO     = 0.388;              // Voltaje del sensor sin presión
float FACTOR_CAL = 1.3465;              // Corrección de sensibilidad

const float FACTOR_DIV = R_ABAJO / (R_ARRIBA + R_ABAJO); // 0.5

void setup() {
  Serial.begin(115200);
  analogReadResolution(12);   
  delay(500);
  Serial.println("Medidor de nivel MPX5010GP listo");
  Serial.println("Comandos: 't' = cero (tubo fuera del agua) | 'c4' = nivel real 4 cm");
}

float leerVoltajePin() {
  long suma = 0;
  for (int i = 0; i < MUESTRAS; i++) {
    suma += analogReadMilliVolts(PIN_SENSOR);
    delay(2);
  }
  return (suma / (float)MUESTRAS) / 1000.0;
}

void loop() {
  // 1) Voltajes
  float vPin    = leerVoltajePin();           // voltaje que llega al ESP32
  float vSensor = vPin / FACTOR_DIV;          // voltaje real en la salida del sensor

  // 2) Presión (datasheet: Vout = Vs·(0.09·P + 0.04), P en kPa)
  float kPa = (vSensor - V_CERO) / (0.09 * VS) * FACTOR_CAL;
  if (kPa < 0) kPa = 0;
  float Pa = kPa * 1000.0;                    // Δp en Pa

  // 3) Altura con la fórmula h = Δp / (ρ·g)
  float h_m  = Pa / (RHO * G);                // columna de agua sobre la punta del tubo [m]
  float h_cm = h_m * 100.0;

  // 4) Nivel desde la base del recipiente
  float nivelCm    = (h_cm > 0.05) ? h_cm + ALTURA_TUBO_CM : 0;
  float porcentaje = nivelCm / ALTURA_RECIP_CM * 100.0;

  // 5) Comandos de calibración
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd == "t") {
      V_CERO = vSensor;
      Serial.print(">> Cero ajustado. V_CERO = "); Serial.println(V_CERO, 3);
    } else if (cmd.startsWith("c")) {
      float nivelReal = cmd.substring(1).toFloat();
      float colReal   = nivelReal - ALTURA_TUBO_CM;
      if (colReal > 0 && h_cm > 0.05) {
        FACTOR_CAL *= colReal / h_cm;
        Serial.print(">> Calibrado. FACTOR_CAL = "); Serial.println(FACTOR_CAL, 4);
        Serial.print(">> Copia en el codigo: V_CERO = "); Serial.print(V_CERO, 3);
        Serial.print("  FACTOR_CAL = "); Serial.println(FACTOR_CAL, 4);
      } else {
        Serial.println(">> No se pudo calibrar: el agua debe estar por encima de la punta del tubo");
      }
    }
  }

  // 6) Mostrar resultados
  Serial.print("V D13: ");       Serial.print(vPin, 3);    Serial.print(" V");
  Serial.print(" | V sensor: "); Serial.print(vSensor, 3); Serial.print(" V");
  Serial.print(" | Δp: ");       Serial.print(Pa, 0);      Serial.print(" Pa (");
  Serial.print(kPa, 3);          Serial.print(" kPa)");
  Serial.print(" | h: ");        Serial.print(h_cm, 2);    Serial.print(" cm");
  Serial.print(" | Nivel: ");    Serial.print(nivelCm, 1); Serial.print(" cm (");
  Serial.print(porcentaje, 0);   Serial.print(" %)");

  if (DIAMETRO_INT_CM > 0) {
    float radio_cm = DIAMETRO_INT_CM / 2.0;
    float litros   = 3.1416 * radio_cm * radio_cm * nivelCm / 1000.0; // V = π·r²·h
    Serial.print(" | Vol: "); Serial.print(litros, 2); Serial.print(" L");
  }
  Serial.println();

  delay(500);
}
