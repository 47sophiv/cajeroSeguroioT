/*
  Proyecto: Cajero Automático Seguro IoT con Arduino y Bluetooth
  Asignatura: TI3042 - Aplicaciones Móviles para IoT (INACAP)
  Integrantes: Sophia Caro - Ximena Ortiz (Evaluación Grupal)
  Unidad 3: Integración de Smart Devices con Aplicaciones Externas (Sumativa 35%)
  
  Descripción del proyecto:
  Este programa controla un prototipo de cajero automático usando un lector RFID (RC522),
  un teclado matricial para ingresar el PIN, una pantalla LCD 16x2 y un servomotor SG90
  que funciona como la compuerta dispensadora de dinero.
  
  Para esta entrega corregimos las observaciones de la Unidad 1 agregando la comunicación
  inalámbrica con el módulo Bluetooth HC-05 (usando SoftwareSerial en los pines A0 y A1).
  De esta forma el cajero envía telemetría de sensores a la app de Android (tarjetas e intentos)
  y recibe comandos para abrir la compuerta, bloquearse o autorizar retiros móviles.

  Conexiones en Arduino Uno:
  - Módulo Bluetooth HC-05:
      VCC -> 5V
      GND -> GND
      TXD -> Pin A0 (RX en Arduino)
      RXD -> Pin A1 (TX en Arduino)
  - Lector RFID-RC522:
      3.3V -> Pin 3.3V (Importante: no conectar a 5V)
      GND  -> GND
      RST  -> Pin 9
      SDA (SS) -> Pin 10
      MOSI -> Pin 11
      MISO -> Pin 12
      SCK  -> Pin 13
  - Pantalla LCD 16x2:
      Pines RS, E, D4, D5, D6, D7 -> Pines 7, 6, 5, 4, 3, 2
  - Servomotor SG90:
      Señal (cable naranja) -> Pin 8 (PWM)
      VCC y GND -> 5V y GND
*/

#include <SPI.h>
#include <MFRC522.h>
#include <LiquidCrystal.h>
#include <Servo.h>
#include <SoftwareSerial.h>

// Conexión del Bluetooth HC-05 en pines analógicos como serial digital
#define BT_RX_PIN A0
#define BT_TX_PIN A1
SoftwareSerial BTSerial(BT_RX_PIN, BT_TX_PIN);

// Pines del Lector RFID RC522 (Bus SPI)
#define SS_PIN 10
#define RST_PIN 9
MFRC522 rfid(SS_PIN, RST_PIN);

// Configuración de la pantalla LCD (Pines 7, 6, 5, 4, 3, 2)
LiquidCrystal lcd(7, 6, 5, 4, 3, 2);

// Configuración de los 2 Pines Digitales de Alerta / Sirena
#define SIREN_PIN_1 A2
#define SIREN_PIN_2 A3

// Configuración del Servomotor SG90
#define SERVO_PIN 8
Servo miServo;

// Posiciones del servomotor (en grados)
const int POS_ALERTA   = 0;    // 0°: Izquierda / Alerta / Sesión cerrada
const int POS_CENTRO   = 90;   // 90°: Reposo / Compuerta cerrada
const int POS_DERECHA  = 180;  // 180°: Derecha / Compuerta abierta

// Clave correcta y límite de intentos para seguridad
const String CLAVE_CORRECTA = "1234";
const int MAX_INTENTOS = 3;

// Variables para controlar el estado del cajero
bool tarjetaDetectada = false;
String uidTarjetaActual = "";
String claveIngresada = "";
int intentosFallidos = 0;
bool sistemaBloqueado = false;
int sensibilidadCajero = 50;

// Variables para la sirena alternada en los 2 pines
bool sirenaActiva = false;
bool estadoSirena = false;
unsigned long ultimoParpadeoMs = 0;
const unsigned long INTERVALO_SIRENA_MS = 250;

// Buffers para leer lo que llega por Bluetooth o UART (ESP32)
String comandoBluetooth = "";
String comandoSerial = "";

void enviarTelemetria(String msg) {
  BTSerial.println(msg);
  Serial.println(msg);
}

// Función unificada para visualizar dos líneas personalizadas en la LCD 16x2
void mostrarLcd2Lineas(String linea1, String linea2) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(linea1.substring(0, min((int)linea1.length(), 16)));
  lcd.setCursor(0, 1);
  lcd.print(linea2.substring(0, min((int)linea2.length(), 16)));
  enviarTelemetria("SENS:LCD:" + linea1 + "|" + linea2);
}

// Función unificada para que el LCD 16x2 visualice 'BANCO INACAP' en la fila 0
void mostrarLcd(String linea2) {
  mostrarLcd2Lineas("  BANCO INACAP  ", linea2);
}

void setup() {
  // Iniciamos la comunicación serial para depurar en el PC / ESP32 y con el Bluetooth
  Serial.begin(9600);
  BTSerial.begin(9600); // Velocidad estándar del módulo HC-05

  // Configuramos los 2 pines digitales para la sirena de alerta
  pinMode(SIREN_PIN_1, OUTPUT);
  pinMode(SIREN_PIN_2, OUTPUT);
  digitalWrite(SIREN_PIN_1, LOW);
  digitalWrite(SIREN_PIN_2, LOW);

  enviarTelemetria(F("SENS:ATM:INITIALIZED"));

  // Iniciamos el bus SPI y el lector RFID
  SPI.begin();
  rfid.PCD_Init();

  // Conectamos el servomotor y lo dejamos cerrado en reposo (90°)
  miServo.attach(SERVO_PIN);
  miServo.write(POS_CENTRO);

  // Iniciamos la pantalla LCD
  lcd.begin(16, 2);
  mostrarInicio();

  Serial.println(F("Esperando tarjeta o comandos por Bluetooth/UART..."));
}

// Alterna los 2 pines digitales simulando una sirena sin bloquear el loop
void actualizarSirena() {
  if (!sirenaActiva) return;
  unsigned long ahora = millis();
  if (ahora - ultimoParpadeoMs >= INTERVALO_SIRENA_MS) {
    ultimoParpadeoMs = ahora;
    estadoSirena = !estadoSirena;
    digitalWrite(SIREN_PIN_1, estadoSirena ? HIGH : LOW);
    digitalWrite(SIREN_PIN_2, estadoSirena ? LOW : HIGH);
    enviarTelemetria(estadoSirena ? F("SENS:PINS:1:0") : F("SENS:PINS:0:1"));
  }
}

void loop() {
  // 1. Revisar si la app de Android nos mandó alguna orden por Bluetooth o UART (ESP32)
  leerComandosBluetooth();
  leerComandosSerial();

  // 2. Actualizar parpadeo alternado de la sirena en los 2 pines si está activa
  actualizarSirena();

  // Si el sistema está bloqueado por seguridad no permitimos operar hasta desbloquearlo
  if (sistemaBloqueado) {
    return;
  }

  // 3. Leer si hay una tarjeta puesta en el lector RFID
  if (!tarjetaDetectada) {
    if (rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) {
      tarjetaDetectada = true;
      claveIngresada = "";
      intentosFallidos = 0;

      // Obtenemos el código UID de la tarjeta
      uidTarjetaActual = "";
      for (byte i = 0; i < rfid.uid.size; i++) {
        uidTarjetaActual += (rfid.uid.uidByte[i] < 0x10 ? "0" : "");
        uidTarjetaActual += String(rfid.uid.uidByte[i], HEX);
        if (i < rfid.uid.size - 1) uidTarjetaActual += ":";
      }
      uidTarjetaActual.toUpperCase();

      // Le avisamos a la app (Bluetooth y ESP32 UART) que hay tarjeta
      enviarTelemetria("SENS:RFID:DETECTED:" + uidTarjetaActual);

      // Mostramos en la pantalla LCD física manteniendo BANCO INACAP en fila 0
      mostrarLcd("Tarjeta Valida  ");
      delay(1200);
      mostrarLcd("PIN:            ");

      rfid.PICC_HaltA();
      rfid.PCD_StopCrypto1();
    }
  }
}

// Lee las órdenes inalámbricas que envía el celular por HC-05
void leerComandosBluetooth() {
  while (BTSerial.available()) {
    char c = BTSerial.read();
    if (c == '\n' || c == '\r') {
      if (comandoBluetooth.length() > 0) {
        ejecutarOrden(comandoBluetooth);
        comandoBluetooth = "";
      }
    } else {
      comandoBluetooth += c;
    }
  }
}

// Lee órdenes por Serial (UART desde ESP32) o teclas del teclado
void leerComandosSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (comandoSerial.length() > 0) {
        if (comandoSerial.startsWith("$CMD:") || comandoSerial.startsWith("CMD:")) {
          ejecutarOrden(comandoSerial);
        } else if (comandoSerial.length() == 1) {
          procesarTecla(comandoSerial.charAt(0));
        }
        comandoSerial = "";
      }
    } else if (comandoSerial.length() == 0 && (isDigit(c) || c == '*' || c == '#')) {
      procesarTecla(c);
    } else {
      comandoSerial += c;
    }
  }
}

// Ejecuta la acción física según el comando recibido desde la app (BT o Wi-Fi ESP32)
void ejecutarOrden(String trama) {
  trama.trim();

  // Extraemos el comando si viene como $CMD:COMANDO:NONCE#CHECKSUM o CMD:COMANDO
  String cmd = trama;
  if (trama.startsWith("$CMD:")) {
    int hashIndex = trama.indexOf('#');
    int finPayload = (hashIndex != -1) ? hashIndex : trama.length();
    int ultimoColon = trama.lastIndexOf(':', finPayload - 1);
    if (ultimoColon > 5) {
      cmd = trama.substring(5, ultimoColon);
    } else {
      cmd = trama.substring(5, finPayload);
    }
  } else if (trama.startsWith("CMD:")) {
    cmd = trama.substring(4);
  }

  // Orden: Inicio de sesión -> Mostrar "Bienvenido <usuario>" en LCD y mover servo
  if (cmd == "USER_LOGIN" || cmd.startsWith("USER_LOGIN:")) {
    String usuario = cmd.startsWith("USER_LOGIN:") ? cmd.substring(11) : "Usuario";
    String lineaBienvenida = "Bienvenido " + usuario;
    if (lineaBienvenida.length() <= 16) {
      mostrarLcd2Lineas("  BANCO INACAP  ", lineaBienvenida);
    } else {
      mostrarLcd2Lineas("Bienvenido      ", usuario);
    }
    miServo.write(POS_DERECHA);
    enviarTelemetria(F("SENS:SERVO:STATE:180"));
    delay(2500);
    miServo.write(POS_CENTRO);
    enviarTelemetria(F("SENS:SERVO:STATE:90"));
  }
  // Orden: Conexión Bluetooth HC-05 establecida -> Mostrar en LCD y mover servo
  else if (cmd == "SERVO_CONNECT") {
    mostrarLcd2Lineas("Bluetooth HC-05 ", "BT Conectado OK ");
    miServo.write(POS_DERECHA);
    enviarTelemetria(F("SENS:SERVO:STATE:180"));
    delay(2500);
    miServo.write(POS_CENTRO);
    enviarTelemetria(F("SENS:SERVO:STATE:90"));
  }
  // Orden: Conexión Wi-Fi ESP32 establecida -> Mostrar en LCD y mover servo
  else if (cmd == "WIFI_CONNECT") {
    mostrarLcd2Lineas("Wi-Fi ESP32     ", "WiFi Conectado  ");
    miServo.write(POS_DERECHA);
    enviarTelemetria(F("SENS:SERVO:STATE:180"));
    delay(2500);
    miServo.write(POS_CENTRO);
    enviarTelemetria(F("SENS:SERVO:STATE:90"));
  }
  // Orden: Abrir compuerta (180°) por retiro
  else if (cmd == "SERVO_OPEN") {
    mostrarLcd("Dispensando...  ");
    miServo.write(POS_DERECHA);
    enviarTelemetria(F("SENS:SERVO:STATE:180"));
    delay(2500);
    miServo.write(POS_CENTRO);
    enviarTelemetria(F("SENS:SERVO:STATE:90"));
    mostrarInicio();
  }
  // Orden: Modificar sensibilidad del cajero -> Actualizar LCD
  else if (cmd.startsWith("SET_SENSITIVITY:")) {
    sensibilidadCajero = constrain(cmd.substring(16).toInt(), 0, 100);
    String nivel = (sensibilidadCajero <= 33) ? "Baja" : ((sensibilidadCajero <= 66) ? "Media" : "Alta");
    mostrarLcd2Lineas("Sensibilidad ATM", nivel + " (" + String(sensibilidadCajero) + "%)");
    enviarTelemetria("SENS:SENSITIVITY:" + String(sensibilidadCajero));
  }
  // Orden: Emitir Alerta -> Alternar 2 pines como sirena y girar servo a la izquierda (0°) indicando cierre de sesión
  else if (cmd == "EMIT_ALERT") {
    sirenaActiva = true;
    estadoSirena = true;
    ultimoParpadeoMs = millis();
    digitalWrite(SIREN_PIN_1, HIGH);
    digitalWrite(SIREN_PIN_2, LOW);
    miServo.write(POS_ALERTA); // Giro a la izquierda (0°)
    mostrarLcd2Lineas("ALERTA SIRENA   ", "Sesion Cerrada  ");
    enviarTelemetria(F("SENS:SERVO:STATE:0"));
    enviarTelemetria(F("SENS:SIREN:1"));
    enviarTelemetria(F("SENS:PINS:1:0"));
  }
  // Orden: Detener sirena de 2 pines
  else if (cmd == "STOP_ALERT") {
    sirenaActiva = false;
    digitalWrite(SIREN_PIN_1, LOW);
    digitalWrite(SIREN_PIN_2, LOW);
    enviarTelemetria(F("SENS:SIREN:0"));
    enviarTelemetria(F("SENS:PINS:0:0"));
  }
  // Orden: Cierre de sesión -> Servo a la izquierda (0°) y mensaje en LCD
  else if (cmd == "SESSION_CLOSED") {
    sirenaActiva = false;
    digitalWrite(SIREN_PIN_1, LOW);
    digitalWrite(SIREN_PIN_2, LOW);
    miServo.write(POS_ALERTA);
    mostrarLcd2Lineas("  BANCO INACAP  ", "Sesion Cerrada  ");
    enviarTelemetria(F("SENS:SERVO:STATE:0"));
    enviarTelemetria(F("SENS:SIREN:0"));
    enviarTelemetria(F("SENS:PINS:0:0"));
  }
  // Orden: Control individual de los 2 pines digitales (SET_PIN:1:1, SET_PIN:2:0)
  else if (cmd.startsWith("SET_PIN:")) {
    sirenaActiva = false;
    int pinNum = cmd.substring(8, 9).toInt();
    int pinVal = cmd.substring(10).toInt();
    if (pinNum == 1) digitalWrite(SIREN_PIN_1, pinVal ? HIGH : LOW);
    if (pinNum == 2) digitalWrite(SIREN_PIN_2, pinVal ? HIGH : LOW);
    String p1 = digitalRead(SIREN_PIN_1) == HIGH ? "1" : "0";
    String p2 = digitalRead(SIREN_PIN_2) == HIGH ? "1" : "0";
    enviarTelemetria("SENS:PINS:" + p1 + ":" + p2);
  }
  // Orden: Volver a reposo (90°)
  else if (cmd == "SERVO_IDLE") {
    miServo.write(POS_CENTRO);
    enviarTelemetria(F("SENS:SERVO:STATE:90"));
    mostrarInicio();
  }
  // Orden: Posición de alerta (0°)
  else if (cmd == "SERVO_ALERT") {
    miServo.write(POS_ALERTA);
    enviarTelemetria(F("SENS:SERVO:STATE:0"));
    mostrarLcd("Alerta Seguridad");
  }
  // Orden: Bloqueo de emergencia remoto desde la app
  else if (cmd == "LOCK_SYSTEM") {
    sistemaBloqueado = true;
    miServo.write(POS_ALERTA);
    mostrarLcd("SISTEMA BLOQUEO ");
    enviarTelemetria(F("SENS:ATM:BLOCKED"));
  }
  // Orden: Desbloqueo y reinicio del cajero
  else if (cmd == "RESET_SYSTEM") {
    sirenaActiva = false;
    digitalWrite(SIREN_PIN_1, LOW);
    digitalWrite(SIREN_PIN_2, LOW);
    sistemaBloqueado = false;
    tarjetaDetectada = false;
    claveIngresada = "";
    intentosFallidos = 0;
    miServo.write(POS_CENTRO);
    mostrarInicio();
    enviarTelemetria(F("SENS:SIREN:0"));
    enviarTelemetria(F("SENS:PINS:0:0"));
    enviarTelemetria(F("SENS:ATM:RESET"));
    enviarTelemetria(F("SENS:SERVO:STATE:90"));
  }
  // Orden: Retiro móvil autorizado desde la app sin tarjeta física
  else if (cmd == "AUTH_WITHDRAW") {
    mostrarLcd("Retiro Movil OK ");
    miServo.write(POS_DERECHA);
    enviarTelemetria(F("SENS:SERVO:STATE:180"));
    delay(3500);

    miServo.write(POS_CENTRO);
    enviarTelemetria(F("SENS:SERVO:STATE:90"));
    mostrarInicio();
  }
  // Orden: Ajuste de ángulo libre mediante Slider (Criterio 2.1.1.2)
  else if (cmd.startsWith("SERVO_ANGLE:")) {
    int angulo = cmd.substring(12).toInt();
    angulo = constrain(angulo, 0, 180);
    miServo.write(angulo);
    enviarTelemetria("SENS:SERVO:STATE:" + String(angulo));
    mostrarLcd("Servo: " + String(angulo) + " deg   ");
  }
  // Orden: Ping de verificación de estabilidad inalámbrica (Criterio 2.1.4.8)
  else if (cmd.startsWith("PING:")) {
    String seq = cmd.substring(5);
    enviarTelemetria("SENS:PONG:" + seq);
  }
}

// Procesa cada dígito del PIN manteniendo BANCO INACAP en fila 0
void procesarTecla(char tecla) {
  if (tecla == '*') {
    claveIngresada = "";
    mostrarLcd("PIN:            ");
    enviarTelemetria(F("SENS:KEYPAD:CLEAR"));
    return;
  }

  if (isDigit(tecla) && claveIngresada.length() < 4) {
    claveIngresada += tecla;
    String pinMask = "PIN: ";
    for (int i = 0; i < claveIngresada.length(); i++) {
      pinMask += "*";
    }
    mostrarLcd(pinMask);

    // Enviamos el evento a la app
    enviarTelemetria("SENS:KEYPAD:DIGIT:" + String(tecla));

    // Cuando completa los 4 dígitos verificamos
    if (claveIngresada.length() == 4) {
      delay(400);
      evaluarPin();
    }
  }
}

// Verifica si la clave ingresada es la correcta manteniendo BANCO INACAP en fila 0
void evaluarPin() {
  if (claveIngresada == CLAVE_CORRECTA) {
    // Clave correcta: abrir compuerta y avisar a la app
    mostrarLcd("Clave Correcta! ");
    delay(1000);
    mostrarLcd("Dispensando...  ");

    enviarTelemetria(F("SENS:ATM:AUTH_SUCCESS"));
    enviarTelemetria(F("SENS:SERVO:STATE:180"));

    miServo.write(POS_DERECHA); // Giro a 180°
    delay(3000);

    miServo.write(POS_CENTRO);  // Reposo a 90°
    enviarTelemetria(F("SENS:SERVO:STATE:90"));

    tarjetaDetectada = false;
    claveIngresada = "";
    intentosFallidos = 0;
    mostrarInicio();

  } else {
    // Clave incorrecta: sumar intento y mover servo a 0° de alerta
    intentosFallidos++;
    miServo.write(POS_ALERTA);
    enviarTelemetria(F("SENS:SERVO:STATE:0"));

    if (intentosFallidos < MAX_INTENTOS) {
      mostrarLcd("Error: " + String(intentosFallidos) + "/" + String(MAX_INTENTOS) + " PIN ");
      enviarTelemetria("SENS:ATM:ATTEMPT:" + String(intentosFallidos));

      delay(2000);
      miServo.write(POS_CENTRO);
      enviarTelemetria(F("SENS:SERVO:STATE:90"));

      claveIngresada = "";
      mostrarLcd("PIN:            ");
    } else {
      // Si se equivoca 3 veces bloqueamos el cajero
      sistemaBloqueado = true;
      mostrarLcd("TARJETA BLOQUEO ");
      enviarTelemetria(F("SENS:ATM:BLOCKED"));
    }
  }
}

// Pantalla de inicio del cajero
void mostrarInicio() {
  mostrarLcd("Inserte Tarjeta ");
}
