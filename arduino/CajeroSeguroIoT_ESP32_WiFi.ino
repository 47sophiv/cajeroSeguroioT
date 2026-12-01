/*
  Proyecto: Cajero Automático Seguro IoT - Firmware Integral ESP32
  Asignatura: TI3042 - Aplicaciones Móviles para IoT (INACAP)
  Integrantes: Sophia Caro - Ximena Ortiz

  Descripción:
  Firmware completo ambientado directamente a ESP32 con:
  - Wi-Fi Access Point + Servidor Web HTTP (/telemetry, /command, /ping)
  - Módulo Bluetooth HC-05 en Serial2 (RX2 = GPIO 16, TX2 = GPIO 17, 9600 baudios)
  - Lector RFID-RC522 en bus SPI nativo ESP32 (SS=5, RST=22, SCK=18, MISO=19, MOSI=23)
  - Pantalla LCD 16x2 (RS=13, E=21, D4=14, D5=27, D6=26, D7=25)
  - Servomotor SG90 por PWM LEDC ESP32 (GPIO 4)
  - 2 Pines Digitales para Sirena de Alerta (GPIO 2 y GPIO 15)
  - Teclado Matricial 4x4 (y entrada por Monitor Serial USB)

  Conexiones ESP32:
  - HC-05 Bluetooth: TXD -> GPIO 16 (RX2) | RXD -> GPIO 17 (TX2) | VCC -> 5V | GND -> GND
  - RFID-RC522:      3.3V -> 3.3V | GND -> GND | SDA -> GPIO 5 | RST -> GPIO 22
                     SCK -> GPIO 18 | MISO -> GPIO 19 | MOSI -> GPIO 23
  - LCD 16x2:        RS -> 13 | E -> 21 | D4 -> 14 | D5 -> 27 | D6 -> 26 | D7 -> 25
  - Servomotor SG90: Señal -> GPIO 4 | VCC -> 5V | GND -> GND
  - 2 Pines Sirena:  Pin 1 (LED Rojo / LED placa) -> GPIO 2 | Pin 2 (LED Azul) -> GPIO 15
*/

#include <WiFi.h>
#include <WebServer.h>
#include <SPI.h>
#include <MFRC522.h>
#include <LiquidCrystal.h>
#include "BluetoothSerial.h"

// ===================== CONFIGURACIÓN DE PINES ESP32 =====================
// Wi-Fi AP del ESP32
const char* AP_SSID = "ESP32_CAJERO_GATEWAY";
const char* AP_PASS = "InacapIot2026";
WebServer server(80);

// Bluetooth Clásico SPP integrado en ESP32
BluetoothSerial SerialBT;
String bufferBT = "";

// Bluetooth HC-05 conectado a Serial2 del ESP32
#define HC05_RX_PIN 16
#define HC05_TX_PIN 17

// Lector RFID-RC522 (Bus SPI ESP32)
#define RFID_SS_PIN  5
#define RFID_RST_PIN 22
MFRC522 rfid(RFID_SS_PIN, RFID_RST_PIN);

// Pantalla LCD 16x2 en pines ESP32
LiquidCrystal lcd(13, 21, 14, 27, 26, 25);

// Servomotor SG90 (PWM nativo ESP32 en GPIO 4)
#define SERVO_PIN 4
#define SERVO_PWM_CHANNEL 0
const int POS_ALERTA  = 0;    // Izquierda: Alerta / Sesión cerrada
const int POS_CENTRO  = 90;   // Centro: Reposo
const int POS_DERECHA = 180;  // Derecha: Compuerta abierta

// 2 Pines Digitales de Sirena / Alerta en ESP32
#define ESP32_SIREN_PIN_1 2
#define ESP32_SIREN_PIN_2 15

// Teclado Matricial 4x4 (Cambiar a true cuando el teclado físico con pull-ups esté cableado)
#define USAR_TECLADO_MATRICIAL false
const int FILAS_PINES[4] = {32, 33, 12, 0};
const int COLS_PINES[4]  = {34, 35, 36, 39};
const char MAPA_TECLAS[4][4] = {
  {'1','2','3','A'},
  {'4','5','6','B'},
  {'7','8','9','C'},
  {'*','0','#','D'}
};
char ultimaTeclaLeida = '\0';
unsigned long ultimoDebounceMs = 0;

// ===================== ESTADO DEL SISTEMA =====================
const String CLAVE_CORRECTA = "1234";
const int MAX_INTENTOS = 3;

String rfidUid = "Sin tarjeta";
bool tarjetaPresente = false;
String keypadPin = "";
int servoAngulo = POS_CENTRO;
bool sistemaBloqueado = false;
int intentosFallidos = 0;
int sensibilidadCajero = 50;
String lcdLine1 = "BANCO INACAP";
String lcdLine2 = "Inserte Tarjeta";

bool pin1State = false;
bool pin2State = false;
bool sirenaActiva = false;
unsigned long ultimoParpadeoMs = 0;
const unsigned long INTERVALO_SIRENA_MS = 250;

bool retornoServoPendiente = false;
unsigned long tiempoRetornoServoMs = 0;

String ultimoComando = "NINGUNO";
unsigned long ultimoNonceProcesado = 0;
String bufferHC05 = "";

// ===================== FUNCIONES AUXILIARES =====================
void moverServoESP32(int grados) {
  grados = constrain(grados, 0, 180);
  servoAngulo = grados;
  // Pulso estándar SG90: 500 us (0°) a 2400 us (180°) en 50 Hz (periodo 20000 us, 16 bits -> 65535)
  uint32_t pulsoUs = map(grados, 0, 180, 500, 2400);
  uint32_t duty = (pulsoUs * 65535UL) / 20000UL;
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  ledcWrite(SERVO_PIN, duty);
#else
  ledcWrite(SERVO_PWM_CHANNEL, duty);
#endif
}

void enviarTelemetria(String msg) {
  SerialBT.println(msg); // Envía por Bluetooth ESP32 (CajeroESP32)
  Serial2.println(msg);  // Envía por HC-05
  Serial.println(msg);   // Envía por USB
}

void mostrarLcd2Lineas(String l1, String l2) {
  lcdLine1 = l1;
  lcdLine2 = l2;
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(l1.substring(0, min((int)l1.length(), 16)));
  lcd.setCursor(0, 1);
  lcd.print(l2.substring(0, min((int)l2.length(), 16)));
  enviarTelemetria("SENS:LCD:" + l1 + "|" + l2);
}

void mostrarInicio() {
  mostrarLcd2Lineas("  BANCO INACAP  ", "Inserte Tarjeta ");
}

bool validarChecksum(String payload, String checksumHex) {
  int calculatedXor = 0;
  for (int i = 0; i < payload.length(); i++) {
    calculatedXor ^= (int)payload.charAt(i);
  }
  char hexBuffer[5];
  sprintf(hexBuffer, "%02X", calculatedXor);
  return String(hexBuffer).equalsIgnoreCase(checksumHex);
}

// ===================== PROCESAMIENTO DE COMANDOS =====================
String aplicarAccion(String action) {
  ultimoComando = action;

  if (action == "USER_LOGIN" || action.startsWith("USER_LOGIN:")) {
    String user = action.startsWith("USER_LOGIN:") ? action.substring(11) : "Usuario";
    String linea = "Bienvenido " + user;
    if (linea.length() <= 16) {
      mostrarLcd2Lineas("  BANCO INACAP  ", linea);
    } else {
      mostrarLcd2Lineas("Bienvenido      ", user);
    }
    moverServoESP32(POS_DERECHA);
    enviarTelemetria("SENS:SERVO:STATE:180");
    retornoServoPendiente = true;
    tiempoRetornoServoMs = millis() + 2500;
    return "OK:USER_LOGIN";
  }
  if (action == "SERVO_CONNECT") {
    mostrarLcd2Lineas("Bluetooth HC-05 ", "BT Conectado OK ");
    moverServoESP32(POS_DERECHA);
    enviarTelemetria("SENS:SERVO:STATE:180");
    retornoServoPendiente = true;
    tiempoRetornoServoMs = millis() + 2500;
    return "OK:SERVO_CONNECT";
  }
  if (action == "WIFI_CONNECT") {
    mostrarLcd2Lineas("Wi-Fi ESP32     ", "WiFi Conectado  ");
    moverServoESP32(POS_DERECHA);
    enviarTelemetria("SENS:SERVO:STATE:180");
    retornoServoPendiente = true;
    tiempoRetornoServoMs = millis() + 2500;
    return "OK:WIFI_CONNECT";
  }
  if (action.startsWith("SET_SENSITIVITY:")) {
    sensibilidadCajero = constrain(action.substring(16).toInt(), 0, 100);
    String nivel = (sensibilidadCajero <= 33) ? "Baja" : ((sensibilidadCajero <= 66) ? "Media" : "Alta");
    mostrarLcd2Lineas("Sensibilidad ATM", nivel + " (" + String(sensibilidadCajero) + "%)");
    enviarTelemetria("SENS:SENSITIVITY:" + String(sensibilidadCajero));
    return "OK:SENSITIVITY_UPDATED";
  }
  if (action == "EMIT_ALERT") {
    sirenaActiva = true;
    pin1State = true;
    pin2State = false;
    ultimoParpadeoMs = millis();
    digitalWrite(ESP32_SIREN_PIN_1, HIGH);
    digitalWrite(ESP32_SIREN_PIN_2, LOW);
    moverServoESP32(POS_ALERTA); // Izquierda (0°) indicando cierre de sesión
    mostrarLcd2Lineas("ALERTA SIRENA   ", "Sesion Cerrada  ");
    enviarTelemetria("SENS:SERVO:STATE:0");
    enviarTelemetria("SENS:SIREN:1");
    enviarTelemetria("SENS:PINS:1:0");
    return "OK:ALERT_SIREN_ACTIVE";
  }
  if (action == "STOP_ALERT") {
    sirenaActiva = false;
    pin1State = false;
    pin2State = false;
    digitalWrite(ESP32_SIREN_PIN_1, LOW);
    digitalWrite(ESP32_SIREN_PIN_2, LOW);
    enviarTelemetria("SENS:SIREN:0");
    enviarTelemetria("SENS:PINS:0:0");
    return "OK:ALERT_STOPPED";
  }
  if (action == "SESSION_CLOSED") {
    sirenaActiva = false;
    pin1State = false;
    pin2State = false;
    digitalWrite(ESP32_SIREN_PIN_1, LOW);
    digitalWrite(ESP32_SIREN_PIN_2, LOW);
    moverServoESP32(POS_ALERTA);
    mostrarLcd2Lineas("  BANCO INACAP  ", "Sesion Cerrada  ");
    enviarTelemetria("SENS:SERVO:STATE:0");
    enviarTelemetria("SENS:SIREN:0");
    enviarTelemetria("SENS:PINS:0:0");
    return "OK:SESSION_CLOSED";
  }
  if (action.startsWith("SET_PIN:")) {
    sirenaActiva = false;
    int pinNum = action.substring(8, 9).toInt();
    bool pinVal = action.substring(10).toInt() == 1;
    if (pinNum == 1) {
      pin1State = pinVal;
      digitalWrite(ESP32_SIREN_PIN_1, pinVal ? HIGH : LOW);
    } else if (pinNum == 2) {
      pin2State = pinVal;
      digitalWrite(ESP32_SIREN_PIN_2, pinVal ? HIGH : LOW);
    }
    enviarTelemetria("SENS:PINS:" + String(pin1State ? "1" : "0") + ":" + String(pin2State ? "1" : "0"));
    return "OK:PIN_UPDATED";
  }
  if ((action == "SERVO_OPEN" || action == "AUTH_WITHDRAW") && !sistemaBloqueado) {
    mostrarLcd2Lineas("  BANCO INACAP  ", (action == "AUTH_WITHDRAW") ? "Retiro Movil OK " : "Dispensando...  ");
    moverServoESP32(POS_DERECHA);
    enviarTelemetria("SENS:SERVO:STATE:180");
    retornoServoPendiente = true;
    tiempoRetornoServoMs = millis() + 3000;
    return "OK:SERVO_MOVED";
  }
  if (action == "SERVO_IDLE") {
    retornoServoPendiente = false;
    moverServoESP32(POS_CENTRO);
    enviarTelemetria("SENS:SERVO:STATE:90");
    mostrarInicio();
    return "OK:SERVO_IDLE_EXECUTED";
  }
  if (action == "SERVO_ALERT") {
    retornoServoPendiente = false;
    moverServoESP32(POS_ALERTA);
    enviarTelemetria("SENS:SERVO:STATE:0");
    mostrarLcd2Lineas("  BANCO INACAP  ", "Alerta Seguridad");
    return "OK:SERVO_ALERT_EXECUTED";
  }
  if (action.startsWith("SERVO_ANGLE:")) {
    retornoServoPendiente = false;
    int ang = constrain(action.substring(12).toInt(), 0, 180);
    moverServoESP32(ang);
    enviarTelemetria("SENS:SERVO:STATE:" + String(ang));
    mostrarLcd2Lineas("  BANCO INACAP  ", "Servo: " + String(ang) + " deg");
    return "OK:SERVO_ANGLE_UPDATED";
  }
  if (action == "LOCK_SYSTEM") {
    sistemaBloqueado = true;
    moverServoESP32(POS_ALERTA);
    mostrarLcd2Lineas("  BANCO INACAP  ", "SISTEMA BLOQUEO ");
    enviarTelemetria("SENS:ATM:BLOCKED");
    return "OK:SYSTEM_LOCKED";
  }
  if (action == "RESET_SYSTEM") {
    sirenaActiva = false;
    pin1State = false;
    pin2State = false;
    digitalWrite(ESP32_SIREN_PIN_1, LOW);
    digitalWrite(ESP32_SIREN_PIN_2, LOW);
    sistemaBloqueado = false;
    tarjetaPresente = false;
    rfidUid = "Sin tarjeta";
    intentosFallidos = 0;
    keypadPin = "";
    retornoServoPendiente = false;
    moverServoESP32(POS_CENTRO);
    mostrarInicio();
    enviarTelemetria("SENS:SIREN:0");
    enviarTelemetria("SENS:PINS:0:0");
    enviarTelemetria("SENS:ATM:RESET");
    enviarTelemetria("SENS:SERVO:STATE:90");
    return "OK:SYSTEM_RESET";
  }
  if (action.startsWith("PING:")) {
    String seq = action.substring(5);
    enviarTelemetria("SENS:PONG:" + seq);
    return "PONG:" + seq;
  }

  return "OK:COMMAND_PROCESSED";
}

void procesarTramaBluetooth(String trama) {
  trama.trim();
  Serial.print("Dato recibido por Bluetooth: ");
  Serial.println(trama);
  if (trama == "1") {
    String r = aplicarAccion("SERVO_OPEN");
    SerialBT.println(r);
    return;
  }
  if (trama == "0") {
    String r = aplicarAccion("SERVO_IDLE");
    SerialBT.println(r);
    return;
  }
  String cmd = trama;
  if (trama.startsWith("$CMD:")) {
    int hashIndex = trama.indexOf('#');
    int finPayload = (hashIndex != -1) ? hashIndex : trama.length();
    int ultimoColon = trama.lastIndexOf(':', finPayload - 1);
    cmd = (ultimoColon > 5) ? trama.substring(5, ultimoColon) : trama.substring(5, finPayload);
  } else if (trama.startsWith("CMD:")) {
    cmd = trama.substring(4);
  }
  String resp = aplicarAccion(cmd);
  SerialBT.println(resp);
}

// ===================== ENDPOINTS HTTP WI-FI =====================
void handleRoot() {
  String html = "<!DOCTYPE html><html><head><title>Cajero Seguro IoT - ESP32</title>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += "<style>body{font-family:sans-serif;background:#0f172a;color:#f8fafc;padding:20px;}";
  html += ".card{background:#1e293b;padding:16px;border-radius:12px;margin-bottom:12px;}";
  html += ".status{color:#10b981;font-weight:bold;}.alert{color:#ef4444;font-weight:bold;}</style></head><body>";
  html += "<h2>Cajero Automático Seguro IoT - ESP32</h2>";
  html += "<div class='card'><h3>Estado en Tiempo Real</h3>";
  html += "<p>Estado: " + String(sistemaBloqueado ? "<span class='alert'>BLOQUEADO</span>" : "<span class='status'>OPERATIVO</span>") + "</p>";
  html += "<p>LCD: " + lcdLine1 + " | " + lcdLine2 + "</p>";
  html += "<p>Servomotor (GPIO 4): " + String(servoAngulo) + "&deg;</p>";
  html += "<p>Tarjeta RFID: " + rfidUid + "</p>";
  html += "<p>Sensibilidad: " + String(sensibilidadCajero) + "%</p>";
  html += "<p>Sirena (GPIO 2 / GPIO 15): " + String(sirenaActiva ? "ACTIVA" : "INACTIVA") + "</p>";
  html += "<p>Intentos fallidos: " + String(intentosFallidos) + "/3</p></div></body></html>";
  server.send(200, "text/html", html);
}

void handleTelemetry() {
  String json = "{";
  json += "\"status\":\"" + String(sistemaBloqueado ? "BLOQUEADO" : "OPERATIVO") + "\",";
  json += "\"isLocked\":" + String(sistemaBloqueado ? "true" : "false") + ",";
  json += "\"servoAngle\":" + String(servoAngulo) + ",";
  json += "\"rfidCardUid\":\"" + rfidUid + "\",";
  json += "\"isCardPresent\":" + String(tarjetaPresente ? "true" : "false") + ",";
  json += "\"failedAttempts\":" + String(intentosFallidos) + ",";
  json += "\"keypadPin\":\"" + keypadPin + "\",";
  json += "\"lcdLine1\":\"" + lcdLine1 + "\",";
  json += "\"lcdLine2\":\"" + lcdLine2 + "\",";
  json += "\"pin1State\":" + String(pin1State ? "true" : "false") + ",";
  json += "\"pin2State\":" + String(pin2State ? "true" : "false") + ",";
  json += "\"sirenActive\":" + String(sirenaActiva ? "true" : "false") + ",";
  json += "\"sensitivity\":" + String(sensibilidadCajero) + ",";
  json += "\"lastCommand\":\"" + ultimoComando + "\"";
  json += "}";
  server.send(200, "application/json", json);
}

void handlePing() {
  server.send(200, "text/plain", "PONG:" + String(millis()));
}

void handleCommand() {
  if (!server.hasArg("frame")) {
    server.send(400, "text/plain", "Falta parametro frame");
    return;
  }
  String frame = server.arg("frame");
  frame.trim();

  if (!frame.startsWith("$") || frame.indexOf("#") == -1) {
    server.send(400, "text/plain", "Trama malformada");
    return;
  }

  int hashIdx = frame.indexOf("#");
  String payload = frame.substring(1, hashIdx);
  String checksumHex = frame.substring(hashIdx + 1);

  if (!validarChecksum(payload, checksumHex)) {
    server.send(403, "text/plain", "Checksum XOR invalido");
    return;
  }

  int firstColon = payload.indexOf(":");
  int lastColon = payload.lastIndexOf(":");
  String action = (lastColon > firstColon)
    ? payload.substring(firstColon + 1, lastColon)
    : payload.substring(firstColon + 1);
  String nonceStr = (lastColon > firstColon) ? payload.substring(lastColon + 1) : "0";
  unsigned long nonce = nonceStr.toInt();

  if (nonce <= ultimoNonceProcesado && ultimoNonceProcesado != 0 && nonce != 0) {
    server.send(403, "text/plain", "Ataque de repeticion detectado");
    return;
  }
  ultimoNonceProcesado = nonce;

  String resp = aplicarAccion(action);
  server.send(200, "text/plain", resp);
}

// ===================== TECLADO MATRICIAL Y PIN =====================
void evaluarPin() {
  if (keypadPin == CLAVE_CORRECTA) {
    mostrarLcd2Lineas("  BANCO INACAP  ", "Clave Correcta! ");
    enviarTelemetria("SENS:ATM:AUTH_SUCCESS");
    moverServoESP32(POS_DERECHA);
    enviarTelemetria("SENS:SERVO:STATE:180");
    retornoServoPendiente = true;
    tiempoRetornoServoMs = millis() + 3000;
    tarjetaPresente = false;
    rfidUid = "Sin tarjeta";
    keypadPin = "";
    intentosFallidos = 0;
  } else {
    intentosFallidos++;
    moverServoESP32(POS_ALERTA);
    enviarTelemetria("SENS:SERVO:STATE:0");
    if (intentosFallidos < MAX_INTENTOS) {
      mostrarLcd2Lineas("  BANCO INACAP  ", "Error PIN: " + String(intentosFallidos) + "/3");
      enviarTelemetria("SENS:ATM:ATTEMPT:" + String(intentosFallidos));
      keypadPin = "";
      retornoServoPendiente = true;
      tiempoRetornoServoMs = millis() + 2000;
    } else {
      sistemaBloqueado = true;
      mostrarLcd2Lineas("  BANCO INACAP  ", "TARJETA BLOQUEO ");
      enviarTelemetria("SENS:ATM:BLOCKED");
    }
  }
}

void procesarTecla(char tecla) {
  if (sistemaBloqueado) return;
  if (tecla == '*') {
    keypadPin = "";
    mostrarLcd2Lineas("  BANCO INACAP  ", "PIN:            ");
    enviarTelemetria("SENS:KEYPAD:CLEAR");
    return;
  }
  if (isDigit(tecla) && keypadPin.length() < 4) {
    keypadPin += tecla;
    String mask = "PIN: ";
    for (int i = 0; i < keypadPin.length(); i++) mask += "*";
    mostrarLcd2Lineas("  BANCO INACAP  ", mask);
    enviarTelemetria("SENS:KEYPAD:DIGIT:" + String(tecla));
    if (keypadPin.length() == 4) {
      evaluarPin();
    }
  }
}

char leerTecladoMatricial() {
  for (int f = 0; f < 4; f++) {
    for (int i = 0; i < 4; i++) digitalWrite(FILAS_PINES[i], HIGH);
    digitalWrite(FILAS_PINES[f], LOW);
    delayMicroseconds(20);
    for (int c = 0; c < 4; c++) {
      if (digitalRead(COLS_PINES[c]) == LOW) {
        return MAPA_TECLAS[f][c];
      }
    }
  }
  return '\0';
}

// ===================== SETUP Y LOOP =====================
void setup() {
  Serial.begin(115200);
  // Bluetooth Clásico SPP nativo del ESP32 (anuncia servicio como CajeroESP32)
  SerialBT.begin("CajeroESP32");
  Serial.println("Bluetooth ESP32 iniciado como: CajeroESP32");

  // Bluetooth HC-05 en UART2 del ESP32
  Serial2.begin(9600, SERIAL_8N1, HC05_RX_PIN, HC05_TX_PIN);

  // 2 Pines Digitales de Sirena
  pinMode(ESP32_SIREN_PIN_1, OUTPUT);
  pinMode(ESP32_SIREN_PIN_2, OUTPUT);
  digitalWrite(ESP32_SIREN_PIN_1, LOW);
  digitalWrite(ESP32_SIREN_PIN_2, LOW);

  // Servomotor SG90 por PWM LEDC ESP32
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  ledcAttach(SERVO_PIN, 50, 16);
#else
  ledcSetup(SERVO_PWM_CHANNEL, 50, 16);
  ledcAttachPin(SERVO_PIN, SERVO_PWM_CHANNEL);
#endif
  moverServoESP32(POS_CENTRO);

  // Pantalla LCD 16x2
  lcd.begin(16, 2);
  mostrarInicio();

  // Bus SPI y Lector RFID-RC522
  SPI.begin(18, 19, 23, RFID_SS_PIN);
  rfid.PCD_Init();

  // Teclado Matricial 4x4 (si está habilitado)
  if (USAR_TECLADO_MATRICIAL) {
    for (int f = 0; f < 4; f++) {
      pinMode(FILAS_PINES[f], OUTPUT);
      digitalWrite(FILAS_PINES[f], HIGH);
    }
    for (int c = 0; c < 4; c++) {
      pinMode(COLS_PINES[c], INPUT);
    }
  }

  // Configurar Access Point Wi-Fi ESP32
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  IPAddress IP = WiFi.softAPIP();

  Serial.println("\n=== Cajero Seguro IoT - ESP32 Iniciado ===");
  Serial.print("SSID Wi-Fi AP: "); Serial.println(AP_SSID);
  Serial.print("IP ESP32: "); Serial.println(IP);

  server.on("/", handleRoot);
  server.on("/telemetry", handleTelemetry);
  server.on("/ping", handlePing);
  server.on("/command", HTTP_POST, handleCommand);
  server.on("/command", HTTP_GET, handleCommand);
  server.begin();

  enviarTelemetria("SENS:ATM:INITIALIZED");
}

void loop() {
  server.handleClient();

  // 1A. Leer órdenes inalámbricas por Bluetooth Clásico ESP32 (BluetoothSerial)
  while (SerialBT.available()) {
    char c = (char)SerialBT.read();
    if (c == '\n' || c == '\r') {
      if (bufferBT.length() > 0) {
        procesarTramaBluetooth(bufferBT);
        bufferBT = "";
      }
    } else {
      bufferBT += c;
    }
  }

  // 1B. Leer órdenes inalámbricas desde HC-05 (Serial2 del ESP32)
  while (Serial2.available()) {
    char c = Serial2.read();
    if (c == '\n' || c == '\r') {
      if (bufferHC05.length() > 0) {
        procesarTramaBluetooth(bufferHC05);
        bufferHC05 = "";
      }
    } else {
      bufferHC05 += c;
    }
  }

  // 2. Retorno automático del servomotor a 90° sin bloquear Wi-Fi
  if (retornoServoPendiente && millis() >= tiempoRetornoServoMs) {
    retornoServoPendiente = false;
    moverServoESP32(POS_CENTRO);
    enviarTelemetria("SENS:SERVO:STATE:90");
  }

  // 3. Parpadeo alternado de sirena en los 2 pines del ESP32
  if (sirenaActiva) {
    unsigned long ahora = millis();
    if (ahora - ultimoParpadeoMs >= INTERVALO_SIRENA_MS) {
      ultimoParpadeoMs = ahora;
      pin1State = !pin1State;
      pin2State = !pin1State;
      digitalWrite(ESP32_SIREN_PIN_1, pin1State ? HIGH : LOW);
      digitalWrite(ESP32_SIREN_PIN_2, pin2State ? HIGH : LOW);
      enviarTelemetria(pin1State ? "SENS:PINS:1:0" : "SENS:PINS:0:1");
    }
  }

  if (sistemaBloqueado) return;

  // 4. Lectura de tarjeta RFID-RC522 en ESP32
  if (!tarjetaPresente) {
    if (rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) {
      tarjetaPresente = true;
      keypadPin = "";
      intentosFallidos = 0;
      rfidUid = "";
      for (byte i = 0; i < rfid.uid.size; i++) {
        rfidUid += (rfid.uid.uidByte[i] < 0x10 ? "0" : "");
        rfidUid += String(rfid.uid.uidByte[i], HEX);
        if (i < rfid.uid.size - 1) rfidUid += ":";
      }
      rfidUid.toUpperCase();
      enviarTelemetria("SENS:RFID:DETECTED:" + rfidUid);
      mostrarLcd2Lineas("  BANCO INACAP  ", "PIN:            ");
      rfid.PICC_HaltA();
      rfid.PCD_StopCrypto1();
    }
  }

  // 5. Lectura de Teclado Matricial 4x4 o Monitor Serial USB
  if (USAR_TECLADO_MATRICIAL) {
    char t = leerTecladoMatricial();
    if (t != '\0' && t != ultimaTeclaLeida && (millis() - ultimoDebounceMs > 200)) {
      ultimaTeclaLeida = t;
      ultimoDebounceMs = millis();
      procesarTecla(t);
    } else if (t == '\0') {
      ultimaTeclaLeida = '\0';
    }
  }

  if (Serial.available()) {
    char c = Serial.read();
    procesarTecla(c);
  }
}