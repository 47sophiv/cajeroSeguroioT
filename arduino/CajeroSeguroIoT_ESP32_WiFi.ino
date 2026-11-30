/*
  Proyecto: Cajero Automático Seguro IoT - Módulo Wi-Fi ESP32
  Asignatura: TI3042 - Aplicaciones Móviles para IoT (INACAP)
  Integrantes: Sophia Caro - Ximena Ortiz (Evaluación Grupal)
  Unidad 3: Integración de Smart Devices con Aplicaciones Externas (Sumativa 35%)
  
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

// Variables de estado del cajero sincronizadas con Arduino
String rfidUid = "Sin tarjeta";
bool tarjetaPresente = false;
int servoAngulo = 90; // 90° Reposo, 180° Dispensador, 0° Alerta
bool sistemaBloqueado = false;
int intentosFallidos = 0;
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
  
  // Extraer comando y Nonce
  // Formato: CMD:ACCION:NONCE
  int firstColon = payload.indexOf(":");
  int secondColon = payload.indexOf(":", firstColon + 1);
  String action = payload.substring(firstColon + 1, secondColon);
  String nonceStr = payload.substring(secondColon + 1);
  unsigned long nonce = nonceStr.toInt();
  
  if (nonce <= ultimoNonceProcesado && ultimoNonceProcesado != 0) {
    server.send(403, "text/plain", "Ataque de repeticion detectado (Nonce invalido)");
    return;
  }
  ultimoNonceProcesado = nonce;
  ultimoComando = action;
  
  // Ejecutar comando en actuadores
  if ((action == "SERVO_OPEN" || action == "USER_LOGIN" || action == "SERVO_CONNECT") && !sistemaBloqueado) {
    servoAngulo = 180;
    Serial2.println("CMD:SERVO_OPEN");
    server.send(200, "text/plain", "OK:SERVO_MOVED");
  } else if (action == "SERVO_IDLE") {
    servoAngulo = 90;
    Serial2.println("CMD:SERVO_IDLE");
    server.send(200, "text/plain", "OK:SERVO_IDLE_EXECUTED");
  } else if (action == "LOCK_SYSTEM") {
    sistemaBloqueado = true;
    servoAngulo = 0;
    Serial2.println("CMD:LOCK_SYSTEM");
    server.send(200, "text/plain", "OK:SYSTEM_LOCKED");
  } else if (action == "RESET_SYSTEM") {
    sistemaBloqueado = false;
    intentosFallidos = 0;
    servoAngulo = 90;
    Serial2.println("CMD:RESET_SYSTEM");
    server.send(200, "text/plain", "OK:SYSTEM_RESET");
  } else {
    server.send(200, "text/plain", "OK:COMMAND_PROCESSED");
  }
}

void setup() {
  Serial.begin(115200);
  // Comunicación serial con Arduino Uno (Pines 16 RX2, 17 TX2 a 9600 baudios)
  Serial2.begin(9600, SERIAL_8N1, 16, 17);
  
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
  
  // Escuchar telemetría que llega desde el Arduino Uno por Serial2
  if (Serial2.available() > 0) {
    String line = Serial2.readStringUntil('\n');
    line.trim();
    if (line.startsWith("SENS:RFID:DETECTED:")) {
      rfidUid = line.substring(19);
      tarjetaPresente = true;
    } else if (line == "SENS:RFID:REMOVED") {
      tarjetaPresente = false;
      rfidUid = "Sin tarjeta";
    } else if (line == "SENS:ATM:BLOCKED") {
      sistemaBloqueado = true;
      servoAngulo = 0;
    } else if (line == "SENS:ATM:RESET") {
      sistemaBloqueado = false;
      intentosFallidos = 0;
      servoAngulo = 90;
    }
  }
}
