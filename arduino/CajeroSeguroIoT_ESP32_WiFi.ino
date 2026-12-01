/*
  Proyecto: Cajero Automático Seguro IoT - Módulo Wi-Fi ESP32
  Asignatura: TI3042 - Internet de las Cosas y Smart Devices (INACAP)
  Estudiante: Sophia Caro
  Unidad 2: Modelo Híbrido Inalámbrico (Bluetooth HC-05 Local + Wi-Fi ESP32 Remoto)
  
  Descripción del módulo ESP32:
  Este sketch implementa el Gateway Wi-Fi para el rol de "Supervisor Remoto" (Criterio 2.1.2.5).
  Permite monitorear la telemetría del cajero por red local / IP y enviar comandos remotos
  cifrados con Nonce y Checksum XOR, operando en conjunto con el Arduino Uno y el HC-05.
  
  Arquitectura del Modelo Híbrido:
  1. Canal Bluetooth HC-05 (Local): El Operador en sitio o usuario presencial opera en PAN (<10m).
  2. Canal Wi-Fi ESP32 (Remoto): El Supervisor monitorea telemetría en tiempo real a través de LAN/WLAN.
  3. Enlace UART entre placas: Pines 16 (RX2) y 17 (TX2) del ESP32 conectados a pines Serial del Arduino.
*/

#include <WiFi.h>
#include <WebServer.h>

// Configuración de Punto de Acceso (AP) Wi-Fi del Cajero Seguro
const char* AP_SSID = "ESP32_CAJERO_GATEWAY";
const char* AP_PASS = "InacapIot2026"; // Clave WPA2-PSK segura

// Servidor Web HTTP en puerto 80 para la aplicación móvil
WebServer server(80);

// Pines de salida digital en ESP32 para los 2 pines de sirena (parpadeo alternado)
#define ESP32_SIREN_PIN_1 2
#define ESP32_SIREN_PIN_2 4

// Variables de estado del cajero sincronizadas con Arduino y la App
String rfidUid = "Sin tarjeta";
bool tarjetaPresente = false;
String keypadPin = "";
int servoAngulo = 90; // 90° Reposo, 180° Derecha/Abierto, 0° Izquierda/Alerta/Sesión Cerrada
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
String ultimoComando = "NINGUNO";
unsigned long ultimoNonceProcesado = 0;

// Verificación de Checksum XOR de la trama recibida
bool validarChecksum(String payload, String checksumHex) {
  int calculatedXor = 0;
  for (int i = 0; i < payload.length(); i++) {
    calculatedXor ^= (int)payload.charAt(i);
  }
  char hexBuffer[5];
  sprintf(hexBuffer, "%02X", calculatedXor);
  return (String(hexBuffer).equalsIgnoreCase(checksumHex));
}

// Endpoint: Página de inicio / diagnóstico
void handleRoot() {
  String html = "<!DOCTYPE html><html><head><title>Cajero Seguro IoT - ESP32 Gateway</title>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += "<style>body{font-family:sans-serif;background:#0f172a;color:#f8fafc;padding:20px;}";
  html += ".card{background:#1e293b;padding:16px;border-radius:12px;margin-bottom:12px;}";
  html += ".status{color:#10b981;font-weight:bold;}.alert{color:#ef4444;font-weight:bold;}</style></head><body>";
  html += "<h2>Cajero Automático Seguro IoT</h2><p>Gateway Wi-Fi ESP32 (Supervisor Remoto)</p>";
  html += "<div class='card'><h3>Estado del Cajero</h3>";
  html += "<p>Estado: " + String(sistemaBloqueado ? "<span class='alert'>BLOQUEADO POR FUERZA BRUTA</span>" : "<span class='status'>OPERATIVO NORMAL</span>") + "</p>";
  html += "<p>Compuerta Servomotor: " + String(servoAngulo) + "&deg;</p>";
  html += "<p>Tarjeta RFID UID: " + rfidUid + "</p>";
  html += "<p>Intentos fallidos: " + String(intentosFallidos) + "/3</p></div></body></html>";
  server.send(200, "text/html", html);
}

// Endpoint: Telemetría en vivo en formato JSON para la App Android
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

// Endpoint: Prueba de Ping para medición cuantitativa de RTT en tiempo real
void handlePing() {
  unsigned long now = millis();
  String pong = "PONG:" + String(now);
  server.send(200, "text/plain", pong);
}

// Endpoint: Recepción de comandos seguros desde la App Android
void handleCommand() {
  if (!server.hasArg("frame")) {
    server.send(400, "text/plain", "Falta parametro frame");
    return;
  }
  
  String frame = server.arg("frame"); // Ejemplo: $CMD:SERVO_OPEN:12345#5A
  frame.trim();
  
  if (!frame.startsWith("$") || frame.indexOf("#") == -1) {
    server.send(400, "text/plain", "Trama malformada");
    return;
  }
  
  int hashIdx = frame.indexOf("#");
  String payload = frame.substring(1, hashIdx); // CMD:SERVO_OPEN:12345
  String checksumHex = frame.substring(hashIdx + 1);
  
  if (!validarChecksum(payload, checksumHex)) {
    server.send(403, "text/plain", "Checksum XOR invalido (Integridad vulnerada)");
    return;
  }
  
  // Extraer comando y Nonce usando el último ':' para soportar parámetros (ej: USER_LOGIN:admin, SET_PIN:1:1)
  // Formato: CMD:ACCION:NONCE
  int firstColon = payload.indexOf(":");
  int lastColon = payload.lastIndexOf(":");
  String action = (lastColon > firstColon)
    ? payload.substring(firstColon + 1, lastColon)
    : payload.substring(firstColon + 1);
  String nonceStr = (lastColon > firstColon) ? payload.substring(lastColon + 1) : "0";
  unsigned long nonce = nonceStr.toInt();

  if (nonce <= ultimoNonceProcesado && ultimoNonceProcesado != 0 && nonce != 0) {
    server.send(403, "text/plain", "Ataque de repeticion detectado (Nonce invalido)");
    return;
  }
  ultimoNonceProcesado = nonce;
  ultimoComando = action;

  // Ejecutar comando en actuadores y reenviar a Arduino Uno por Serial2
  if (action == "USER_LOGIN" || action.startsWith("USER_LOGIN:")) {
    String user = action.startsWith("USER_LOGIN:") ? action.substring(11) : "Usuario";
    servoAngulo = 180;
    lcdLine1 = "BANCO INACAP";
    lcdLine2 = "Bienvenido " + user;
    Serial2.println("CMD:" + action);
    server.send(200, "text/plain", "OK:USER_LOGIN");
  } else if (action == "SERVO_CONNECT") {
    servoAngulo = 180;
    lcdLine1 = "Bluetooth HC-05";
    lcdLine2 = "BT Conectado OK";
    Serial2.println("CMD:SERVO_CONNECT");
    server.send(200, "text/plain", "OK:SERVO_CONNECT");
  } else if (action == "WIFI_CONNECT") {
    servoAngulo = 180;
    lcdLine1 = "Wi-Fi ESP32";
    lcdLine2 = "WiFi Conectado";
    Serial2.println("CMD:WIFI_CONNECT");
    server.send(200, "text/plain", "OK:WIFI_CONNECT");
  } else if (action.startsWith("SET_SENSITIVITY:")) {
    sensibilidadCajero = constrain(action.substring(16).toInt(), 0, 100);
    String nivel = (sensibilidadCajero <= 33) ? "Baja" : ((sensibilidadCajero <= 66) ? "Media" : "Alta");
    lcdLine1 = "Sensibilidad ATM";
    lcdLine2 = nivel + " (" + String(sensibilidadCajero) + "%)";
    Serial2.println("CMD:" + action);
    server.send(200, "text/plain", "OK:SENSITIVITY_UPDATED");
  } else if (action == "EMIT_ALERT") {
    sirenaActiva = true;
    pin1State = true;
    pin2State = false;
    ultimoParpadeoMs = millis();
    digitalWrite(ESP32_SIREN_PIN_1, HIGH);
    digitalWrite(ESP32_SIREN_PIN_2, LOW);
    servoAngulo = 0; // Izquierda indicando sesión cerrada
    lcdLine1 = "ALERTA SIRENA";
    lcdLine2 = "Sesion Cerrada";
    Serial2.println("CMD:EMIT_ALERT");
    server.send(200, "text/plain", "OK:ALERT_SIREN_ACTIVE");
  } else if (action == "STOP_ALERT") {
    sirenaActiva = false;
    pin1State = false;
    pin2State = false;
    digitalWrite(ESP32_SIREN_PIN_1, LOW);
    digitalWrite(ESP32_SIREN_PIN_2, LOW);
    Serial2.println("CMD:STOP_ALERT");
    server.send(200, "text/plain", "OK:ALERT_STOPPED");
  } else if (action == "SESSION_CLOSED") {
    sirenaActiva = false;
    pin1State = false;
    pin2State = false;
    digitalWrite(ESP32_SIREN_PIN_1, LOW);
    digitalWrite(ESP32_SIREN_PIN_2, LOW);
    servoAngulo = 0;
    lcdLine1 = "BANCO INACAP";
    lcdLine2 = "Sesion Cerrada";
    Serial2.println("CMD:SESSION_CLOSED");
    server.send(200, "text/plain", "OK:SESSION_CLOSED");
  } else if (action.startsWith("SET_PIN:")) {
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
    Serial2.println("CMD:" + action);
    server.send(200, "text/plain", "OK:PIN_UPDATED");
  } else if ((action == "SERVO_OPEN" || action == "AUTH_WITHDRAW") && !sistemaBloqueado) {
    servoAngulo = 180;
    lcdLine1 = "BANCO INACAP";
    lcdLine2 = (action == "AUTH_WITHDRAW") ? "Retiro Movil OK" : "Dispensando...";
    Serial2.println("CMD:" + action);
    server.send(200, "text/plain", "OK:SERVO_MOVED");
  } else if (action == "SERVO_IDLE") {
    servoAngulo = 90;
    Serial2.println("CMD:SERVO_IDLE");
    server.send(200, "text/plain", "OK:SERVO_IDLE_EXECUTED");
  } else if (action == "SERVO_ALERT") {
    servoAngulo = 0;
    lcdLine1 = "BANCO INACAP";
    lcdLine2 = "Alerta Seguridad";
    Serial2.println("CMD:SERVO_ALERT");
    server.send(200, "text/plain", "OK:SERVO_ALERT_EXECUTED");
  } else if (action.startsWith("SERVO_ANGLE:")) {
    servoAngulo = constrain(action.substring(12).toInt(), 0, 180);
    lcdLine1 = "BANCO INACAP";
    lcdLine2 = "Servo: " + String(servoAngulo) + " deg";
    Serial2.println("CMD:" + action);
    server.send(200, "text/plain", "OK:SERVO_ANGLE_UPDATED");
  } else if (action == "LOCK_SYSTEM") {
    sistemaBloqueado = true;
    servoAngulo = 0;
    lcdLine1 = "BANCO INACAP";
    lcdLine2 = "SISTEMA BLOQUEO";
    Serial2.println("CMD:LOCK_SYSTEM");
    server.send(200, "text/plain", "OK:SYSTEM_LOCKED");
  } else if (action == "RESET_SYSTEM") {
    sirenaActiva = false;
    pin1State = false;
    pin2State = false;
    digitalWrite(ESP32_SIREN_PIN_1, LOW);
    digitalWrite(ESP32_SIREN_PIN_2, LOW);
    sistemaBloqueado = false;
    intentosFallidos = 0;
    keypadPin = "";
    servoAngulo = 90;
    lcdLine1 = "BANCO INACAP";
    lcdLine2 = "Inserte Tarjeta";
    Serial2.println("CMD:RESET_SYSTEM");
    server.send(200, "text/plain", "OK:SYSTEM_RESET");
  } else {
    Serial2.println("CMD:" + action);
    server.send(200, "text/plain", "OK:COMMAND_PROCESSED");
  }
}

void setup() {
  Serial.begin(115200);
  // Comunicación serial con Arduino Uno (Pines 16 RX2, 17 TX2 a 9600 baudios)
  Serial2.begin(9600, SERIAL_8N1, 16, 17);

  pinMode(ESP32_SIREN_PIN_1, OUTPUT);
  pinMode(ESP32_SIREN_PIN_2, OUTPUT);
  digitalWrite(ESP32_SIREN_PIN_1, LOW);
  digitalWrite(ESP32_SIREN_PIN_2, LOW);

  Serial.println("\nIniciando Gateway Wi-Fi ESP32 para Cajero Seguro IoT...");

  // Configurar Access Point independiente
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  IPAddress IP = WiFi.softAPIP();

  Serial.print("Punto de Acceso Wi-Fi activo: ");
  Serial.println(AP_SSID);
  Serial.print("Direccion IP para la App Android: ");
  Serial.println(IP);

  // Registrar rutas REST
  server.on("/", handleRoot);
  server.on("/telemetry", handleTelemetry);
  server.on("/ping", handlePing);
  server.on("/command", HTTP_POST, handleCommand);
  server.on("/command", HTTP_GET, handleCommand);

  server.begin();
  Serial.println("Servidor Web HTTP activo en puerto 80 (Supervisor Remoto)");
}

void loop() {
  server.handleClient();

  // Alternar los 2 pines del ESP32 simulando sirena cuando esté activa
  if (sirenaActiva) {
    unsigned long ahora = millis();
    if (ahora - ultimoParpadeoMs >= INTERVALO_SIRENA_MS) {
      ultimoParpadeoMs = ahora;
      pin1State = !pin1State;
      pin2State = !pin1State;
      digitalWrite(ESP32_SIREN_PIN_1, pin1State ? HIGH : LOW);
      digitalWrite(ESP32_SIREN_PIN_2, pin2State ? HIGH : LOW);
    }
  }

  // Escuchar telemetría que llega desde el Arduino Uno por Serial2
  if (Serial2.available() > 0) {
    String line = Serial2.readStringUntil('\n');
    line.trim();
    if (line.startsWith("SENS:RFID:DETECTED:")) {
      rfidUid = line.substring(19);
      tarjetaPresente = true;
      keypadPin = "";
    } else if (line == "SENS:RFID:REMOVED") {
      tarjetaPresente = false;
      rfidUid = "Sin tarjeta";
      keypadPin = "";
    } else if (line.startsWith("SENS:KEYPAD:DIGIT:")) {
      if (keypadPin.length() < 4) {
        keypadPin += line.substring(18);
      }
    } else if (line == "SENS:KEYPAD:CLEAR") {
      keypadPin = "";
    } else if (line.startsWith("SENS:SERVO:STATE:")) {
      servoAngulo = line.substring(17).toInt();
    } else if (line.startsWith("SENS:PINS:")) {
      int sep = line.indexOf(':', 10);
      if (sep != -1) {
        pin1State = line.substring(10, sep) == "1";
        pin2State = line.substring(sep + 1) == "1";
      }
    } else if (line.startsWith("SENS:SIREN:")) {
      sirenaActiva = line.substring(11) == "1";
    } else if (line.startsWith("SENS:SENSITIVITY:")) {
      sensibilidadCajero = line.substring(17).toInt();
    } else if (line.startsWith("SENS:LCD:")) {
      String content = line.substring(9);
      int bar = content.indexOf('|');
      if (bar != -1) {
        lcdLine1 = content.substring(0, bar);
        lcdLine2 = content.substring(bar + 1);
      }
    } else if (line.startsWith("SENS:ATM:ATTEMPT:")) {
      intentosFallidos = line.substring(17).toInt();
    } else if (line == "SENS:ATM:AUTH_SUCCESS") {
      intentosFallidos = 0;
      sistemaBloqueado = false;
    } else if (line == "SENS:ATM:BLOCKED") {
      sistemaBloqueado = true;
      intentosFallidos = 3;
      servoAngulo = 0;
    } else if (line == "SENS:ATM:RESET" || line == "SENS:ATM:RESET_OK") {
      sistemaBloqueado = false;
      intentosFallidos = 0;
      keypadPin = "";
      sirenaActiva = false;
      pin1State = false;
      pin2State = false;
      servoAngulo = 90;
    }
  }
}
