/*
  TRANSMISOR DE NIVEL HIDROSTATICO · 2 canales · 4-20 mA
  Placa: ESP32 DevKit (modulo ISM 2.4G, FCC ID 2B77-ESP32-32)
  Seleccionar en Arduino IDE: "ESP32 Dev Module"

  Librerias (Gestor de librerias):
    Adafruit ADS1X15, Adafruit MCP4725, U8g2 (OLED), OneWire, DallasTemperature

  Pines ESP32 (todos del mismo lado, el de 3V3): SDA=21 SCL=22 ALERT=23 (sin uso) 1-Wire=19 SW1=18
  Unico pin del otro lado: VIN (5 V desde D7)
  ADS1115 (0x48): A0-A1 = MPX10DP (z = zC, diferencial) · A2 = OUT_A (MPX5010, z = 0) · A3 = RS_TOP
  MCP4725 (0x60): VDAC = 0,4 a 2,0 V  ->  4 a 20 mA sobre Rs = 100 ohm
  OLED SSD1306 (0x3C) · DS18B20 en GPIO19

  Unidades internas: presion en "cm de agua equivalente" (cmH2O).
  Modo 1: un solo liquido.  Modo 2: aceite sobre agua (C ancla el nivel total).
*/
#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include <Adafruit_ADS1X15.h>
#include <Adafruit_MCP4725.h>
#include <U8g2lib.h>
#include <OneWire.h>
#include <DallasTemperature.h>

// ---------------- Pines ----------------
const int PIN_SDA = 21, PIN_SCL = 22, PIN_ALERT = 23, PIN_1W = 19, PIN_SW1 = 18;

// ---------------- Parametros (se guardan en memoria) ----------------
float v0A   = 0.23f;    // V de OUT_A con presion cero
float kA    = 0.032f;   // V por cm de agua (canal A)
float m0C   = 0.0f;     // mV diferenciales con presion cero (canal C)
float kC    = 0.38f;    // mV por cm de agua (canal C, a 3,3 V)
float sgnC  = 1.0f;     // +1 / -1 si A0-A1 sube al reves
float sLiq  = 1.0f;     // densidad relativa del liquido (Modo 1)
float sOil  = 0.92f;    // densidad relativa del aceite (Modo 2)
float zC    = 12.0f;    // cm: altura de la punta del tubo C
float lrvCm = 0.0f;     // LRV: nivel (cm) que da 4 mA
float rangeCm = 25.0f;  // URV: nivel (cm) que da 20 mA
float vddDac  = 3.30f;  // 3V3 real (medir con multimetro)
int   mode  = 1;        // 1 o 2

const float RS_OHM = 100.0f;

// ---------------- Objetos ----------------
Adafruit_ADS1115 ads;
Adafruit_MCP4725 dac;
// ---- TIPO DE PANTALLA: cambia este numero si se ve mal ----
//  1 = SSD1306 128x64 (0.96")   2 = SH1106 128x64 (1.3")   3 = SSD1306 128x32 (0.91")
#define OLED_TIPO 2
#if OLED_TIPO == 1
U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE);
#elif OLED_TIPO == 2
U8G2_SH1106_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE);
#else
U8G2_SSD1306_128X32_UNIVISION_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE);
#endif
OneWire ow(PIN_1W);
DallasTemperature ds(&ow);
Preferences pref;

bool okADS = false, okDAC = false, okOLED = false;
float tempC = NAN;
float forceMA = 0;               // >0: corriente forzada (prueba del lazo)
volatile bool btnFlag = false;
volatile uint32_t lastIsr = 0;

void IRAM_ATTR isrBtn() {
  uint32_t n = millis();
  if (n - lastIsr > 250) { btnFlag = true; lastIsr = n; }
}

// ---------------- Memoria ----------------
void saveCal() {
  pref.begin("nivel", false);
  pref.putFloat("v0A", v0A); pref.putFloat("kA", kA);
  pref.putFloat("m0C", m0C); pref.putFloat("kC", kC); pref.putFloat("sgnC", sgnC);
  pref.putFloat("sLiq", sLiq); pref.putFloat("sOil", sOil);
  pref.putFloat("zC", zC); pref.putFloat("rng", rangeCm); pref.putFloat("lrv", lrvCm); pref.putFloat("vdd", vddDac);
  pref.putInt("mode", mode);
  pref.end();
}
void loadCal() {
  pref.begin("nivel", true);
  v0A = pref.getFloat("v0A", v0A); kA = pref.getFloat("kA", kA);
  m0C = pref.getFloat("m0C", m0C); kC = pref.getFloat("kC", kC); sgnC = pref.getFloat("sgnC", sgnC);
  sLiq = pref.getFloat("sLiq", sLiq); sOil = pref.getFloat("sOil", sOil);
  zC = pref.getFloat("zC", zC); rangeCm = pref.getFloat("rng", rangeCm); lrvCm = pref.getFloat("lrv", lrvCm); vddDac = pref.getFloat("vdd", vddDac);
  mode = pref.getInt("mode", mode);
  pref.end();
}

// ---------------- Lectura ADS1115 ----------------
float readV(uint8_t ch, adsGain_t g, int n) {          // volts, single-ended
  ads.setGain(g);
  double acc = 0;
  for (int i = 0; i < n; i++) acc += ads.computeVolts(ads.readADC_SingleEnded(ch));
  return acc / n;
}
float readDiff_mV(int n) {                              // mV, A0 - A1
  ads.setGain(GAIN_SIXTEEN);                            // +-0,256 V
  double acc = 0;
  for (int i = 0; i < n; i++) acc += ads.computeVolts(ads.readADC_Differential_0_1());
  return (float)(acc / n * 1000.0 * sgnC);
}

// ---------------- Densidad del agua (Tanaka) ----------------
float rhoWater(float T) {
  float d = T - 3.9863f;
  return 1000.0f * (1.0f - ((T + 288.9414f) / (508929.2f * (T + 68.12963f))) * d * d);
}

// ---------------- Lazo 4-20 mA ----------------
void setLoopMA(float mA) {
  if (mA < 3.8f) mA = 3.8f;
  if (mA > 20.5f) mA = 20.5f;
  float v = mA * 0.001f * RS_OHM;                       // 0,4 .. 2,05 V
  int code = (int)lroundf(v / vddDac * 4095.0f);
  if (code < 0) code = 0; if (code > 4095) code = 4095;
  if (okDAC) dac.setVoltage((uint16_t)code, false);
}

// ---------------- Resultados ----------------
struct Res {
  float vA, mC, pA, pC;      // volts, mV, cm agua equiv.
  float h;                   // variable principal (cm)
  float H;                   // nivel total (Modo 2)
  float densRel;             // densidad relativa medida A-C (Modo 1)
  float mA;                  // corriente enviada
  float mAmeas;              // corriente medida (RS_TOP)
  const char* status;
} r;

void compute() {
  r.vA = readV(2, GAIN_TWO, 32);
  r.mC = readDiff_mV(32);
  r.pA = (r.vA - v0A) / kA;
  r.pC = (r.mC - m0C) / kC;
  r.H = NAN; r.densRel = NAN; r.status = "OK";

  if (mode == 1) {
    r.h = r.pA / sLiq;
    if (r.pC > 1.0f && zC > 3.0f) r.densRel = (r.pA - r.pC) / zC;   // solo si C esta sumergido
  } else {
    // C solo ve aceite: pC = sOil*(H - zC)  ->  H = zC + pC/sOil
    if (r.pC < 0.5f) {                       // el aceite no llega a C
      r.status = "C SECO";
      r.h = r.pA; r.H = NAN;
    } else {
      r.H = zC + r.pC / sOil;
      // pA = sOil*H + (1 - sOil)*hw
      r.h = (r.pA - sOil * r.H) / (1.0f - sOil);
      if (r.h < 0) { r.h = 0; r.status = "hw<0"; }
      if (r.h > zC) r.status = "AGUA>zC";
    }
  }
  float span = rangeCm - lrvCm; if (span < 1.0f) span = 1.0f;
  r.mA = 4.0f + 16.0f * ((r.h - lrvCm) / span);   // 4 mA en LRV, 20 mA en URV
  if (forceMA > 0) r.mA = forceMA;
  setLoopMA(r.mA);
  delay(30);                                  // deja asentar el lazo
  float vrs = readV(3, GAIN_ONE, 8);
  r.mAmeas = vrs / RS_OHM * 1000.0f;
}

// ---------------- OLED (U8g2: imagen fija, sin desplazamiento) ----------------
void draw() {
  if (!okOLED) return;
  char b[40], tmp[12];
  float span = rangeCm - lrvCm; if (span < 1.0f) span = 1.0f;
  float fr = (r.h - lrvCm) / span; if (fr < 0) fr = 0; if (fr > 1) fr = 1;
  if (isnan(tempC)) snprintf(tmp, sizeof tmp, "--C"); else snprintf(tmp, sizeof tmp, "%.1fC", tempC);
  oled.clearBuffer();
#if OLED_TIPO == 3
  // ----- 128x32 -----
  oled.setFont(u8g2_font_logisoso16_tf);
  snprintf(b, sizeof b, "%.1fcm", r.h);      oled.drawStr(0, 15, b);
  snprintf(b, sizeof b, "%.2fmA", r.mAmeas); oled.drawStr(0, 31, b);
  oled.setFont(u8g2_font_5x7_tf);
  snprintf(b, sizeof b, "M%d", mode);        oled.drawStr(100, 7, b);
  oled.drawStr(100, 15, tmp);
  oled.drawStr(92, 23, "pide");
  snprintf(b, sizeof b, "%.1f", r.mA);       oled.drawStr(92, 31, b);
#else
  // ----- 128x64 -----
  oled.setFont(u8g2_font_6x10_tf);
  if (mode == 2) {
    if (strcmp(r.status, "OK") != 0) snprintf(b, sizeof b, "M2 %s", r.status);
    else snprintf(b, sizeof b, "M2 AGUA Tot%.1f", isnan(r.H) ? 0.0f : r.H);
  } else snprintf(b, sizeof b, "M1 NIVEL");
  oled.drawStr(0, 9, b);
  oled.drawStr(128 - oled.getStrWidth(tmp), 9, tmp);
  oled.drawHLine(0, 12, 128);
  oled.drawStr(0, 29, "Nivel");
  oled.drawStr(0, 48, "Lazo");
  oled.setFont(u8g2_font_logisoso16_tf);
  snprintf(b, sizeof b, "%.1f cm", r.h);      oled.drawStr(40, 30, b);
  snprintf(b, sizeof b, "%.2f mA", r.mAmeas); oled.drawStr(40, 49, b);
  oled.drawFrame(0, 53, 128, 4);
  oled.drawBox(1, 54, (int)(126 * fr), 2);
  oled.setFont(u8g2_font_5x7_tf);
  snprintf(b, sizeof b, "%.0f", lrvCm);       oled.drawStr(0, 63, b);
  snprintf(b, sizeof b, "pide %.1fmA", r.mA); oled.drawStr(36, 63, b);
  snprintf(b, sizeof b, "%.0fcm", rangeCm);   oled.drawStr(128 - oled.getStrWidth(b), 63, b);
#endif
  oled.sendBuffer();
}

// ---------------- Comandos por Serial ----------------
void help() {
  Serial.println(F("\n== COMANDOS =="));
  Serial.println(F("t        tara: cero de A y C (mangueras desconectadas, sensores al aire)"));
  Serial.println(F("a <cm>   span canal A con agua a <cm> sobre la punta del tubo A"));
  Serial.println(F("c <cm>   span canal C con agua a <cm> sobre la punta del tubo C"));
  Serial.println(F("n        invierte el signo del canal C"));
  Serial.println(F("m        cambia Modo 1 / Modo 2 (igual que SW1)"));
  Serial.println(F("d <rel>  densidad relativa del liquido (Modo 1)"));
  Serial.println(F("o <rel>  densidad relativa del aceite (Modo 2)"));
  Serial.println(F("z <cm>   altura zC del tubo C"));
  Serial.println(F("l <cm>   LRV: nivel que da 4 mA (normal 0)"));
  Serial.println(F("r <cm>   URV: nivel que da 20 mA (ej. r 30)"));
  Serial.println(F("v <V>    tension real 3V3 (para el DAC)"));
  Serial.println(F("i <mA>   fuerza corriente de lazo (prueba); i 0 = automatico"));
  Serial.println(F("p        imprime parametros   x = valores de fabrica   h = ayuda"));
}
void printParams() {
  Serial.printf("v0A=%.4f V  kA=%.5f V/cm | m0C=%.3f mV  kC=%.4f mV/cm  sgnC=%+.0f\n", v0A, kA, m0C, kC, sgnC);
  Serial.printf("sLiq=%.3f sOil=%.3f zC=%.1f lazo: %.1f cm = 4 mA, %.1f cm = 20 mA | vddDac=%.3f modo=%d\n", sLiq, sOil, zC, lrvCm, rangeCm, vddDac, mode);
}
void handleCmd(String s) {
  s.trim(); if (!s.length()) return;
  char c = s[0]; float v = s.substring(1).toFloat();
  switch (c) {
    case 't': { float a = readV(2, GAIN_TWO, 64); float b = readDiff_mV(64);
                v0A = a; m0C = b; saveCal();
                Serial.printf("TARA: v0A=%.4f V  m0C=%.3f mV\n", v0A, m0C); } break;
    case 'a': if (v > 0.5f) { float a = readV(2, GAIN_TWO, 64); kA = (a - v0A) / v; saveCal();
                Serial.printf("kA=%.5f V/cm\n", kA); } else Serial.println(F("uso: a <cm>")); break;
    case 'c': if (v > 0.5f) { float b = readDiff_mV(64); kC = (b - m0C) / v; saveCal();
                Serial.printf("kC=%.4f mV/cm\n", kC); } else Serial.println(F("uso: c <cm>")); break;
    case 'n': sgnC = -sgnC; m0C = -m0C; saveCal(); Serial.printf("sgnC=%+.0f (repetir tara)\n", sgnC); break;
    case 'm': mode = (mode == 1) ? 2 : 1; saveCal(); Serial.printf("Modo %d\n", mode); break;
    case 'd': if (v > 0.3f && v < 3) { sLiq = v; saveCal(); } printParams(); break;
    case 'o': if (v > 0.3f && v < 0.99f) { sOil = v; saveCal(); } printParams(); break;
    case 'z': if (v > 1) { zC = v; saveCal(); } printParams(); break;
    case 'l': if (v >= 0 && v < rangeCm - 1) { lrvCm = v; saveCal(); } printParams(); break;
    case 'r': if (v > lrvCm + 1) { rangeCm = v; saveCal(); } printParams(); break;
    case 'v': if (v > 2.8f && v < 3.6f) { vddDac = v; saveCal(); } printParams(); break;
    case 'i': forceMA = v; Serial.printf("lazo forzado: %.2f mA\n", forceMA); break;
    case 'p': printParams(); break;
    case 'x': pref.begin("nivel", false); pref.clear(); pref.end(); Serial.println(F("Borrado. Reinicia el ESP32.")); break;
    default: help();
  }
}

// ---------------- Setup / Loop ----------------
void setup() {
  Serial.begin(115200); delay(300);
  Serial.println(F("\nTransmisor de nivel - ESP32"));
  pinMode(PIN_SW1, INPUT_PULLUP);
  pinMode(PIN_ALERT, INPUT);
  attachInterrupt(digitalPinToInterrupt(PIN_SW1), isrBtn, FALLING);
  Wire.begin(PIN_SDA, PIN_SCL); Wire.setClock(100000);
  loadCal();

  okADS = ads.begin(0x48, &Wire);
  ads.setDataRate(RATE_ADS1115_128SPS);
  uint8_t dacAddr = 0;                          // el MCP4725 puede estar en 0x60..0x63 segun el modulo
  for (uint8_t a = 0x60; a <= 0x63 && !okDAC; a++) { if (dac.begin(a, &Wire)) { okDAC = true; dacAddr = a; } }
  okOLED = oled.begin();
  if (okOLED) oled.setBusClock(100000);
  Serial.printf("ADS1115:%s  MCP4725:%s  OLED:%s\n", okADS ? "OK" : "FALLA", okDAC ? "OK" : "FALLA", okOLED ? "OK" : "FALLA");
  if (okDAC) Serial.printf("MCP4725 encontrado en 0x%02X\n", dacAddr);
  if (okDAC) setLoopMA(4.0f);

  ds.begin(); ds.setWaitForConversion(false); ds.requestTemperatures();
  printParams(); help();
  if (!okADS) { Serial.println(F("ADS1115 no responde: revisar SDA/SCL, 3V3 y ADDR a GND")); }
}

void loop() {
  if (btnFlag) { btnFlag = false; mode = (mode == 1) ? 2 : 1; saveCal(); Serial.printf("Modo %d\n", mode); }
  while (Serial.available()) { String s = Serial.readStringUntil('\n'); handleCmd(s); }
  if (!okADS) { delay(1000); return; }

  float t = ds.getTempCByIndex(0); ds.requestTemperatures();
  if (t > -100) tempC = t;

  compute();
  draw();
  Serial.printf("M%d vA=%.4fV mC=%.3fmV | pA=%.2f pC=%.2f cm | h=%.2f cm", mode, r.vA, r.mC, r.pA, r.pC, r.h);
  if (mode == 2) Serial.printf(" H=%.2f %s", isnan(r.H) ? 0.0f : r.H, r.status);
  else if (!isnan(r.densRel)) Serial.printf(" dens=%.3f", r.densRel);
  Serial.printf(" | T=%.1fC | lazo=%.2f mA (med %.2f)\n", isnan(tempC) ? 0.0f : tempC, r.mA, r.mAmeas);
}