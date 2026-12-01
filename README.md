# Cajero Automático Seguro IoT

**Integrantes:** Sophia Caro - Ximena Ortiz (Grupo 2 Estudiantes)  
**Sección:** IEI-N4-C1  
**Asignatura:** TI3042 - Aplicaciones Móviles para IoT (INACAP)  
**Evaluación:** Sumativa Unidad 3 - Integración de Smart Devices con Aplicaciones Externas (35%)

---

## 1. Descripción del Proyecto y Retroalimentación Implementada

En este proyecto se desarrolló una solución integral de Internet de las Cosas (IoT) y ciberseguridad industrial para un prototipo de Cajero Automático Seguro. La solución integra una aplicación móvil Android nativa desarrollada en Kotlin y Jetpack Compose (Material Design 3), comunicada con un sistema embebido basado en ESP32 (Wi-Fi integrado + módulo Bluetooth HC-05, lector RFID-RC522, pantalla LCD 16x2, teclado matricial 4x4, servomotor SG90 y 2 pines de sirena).

### Mejoras Incorporadas según Retroalimentación Docente:
1. **Base de Datos SQLite Real (AtmDatabaseHelper.kt):**
   - Implementación de motor SQLite nativo (cajero_seguro_iot.db) para persistencia de credenciales hasheadas con SHA-256 + Salt y registro de eventos de auditoría (audit_logs).
2. **Control de Acceso con Roles Requeridos:**
   - Diferenciación estricta entre ADMIN (Supervisor / Administrador) y USUARIO FINAL (Cliente / Operador).
3. **Seguridad en Login con Bloqueo de 3 Intentos:**
   - La aplicación bloquea la cuenta tras 3 intentos fallidos consecutivos de contraseña.
   - Diálogo modal interactivo para Desbloqueo Administrativo y Recuperación/Restablecimiento de Contraseña autorizado por un ADMIN.
4. **Modelo Híbrido Inalámbrico (Bluetooth HC-05 + Wi-Fi ESP32):**
   - Canal Bluetooth Classic SPP (HC-05): Para operación presencial in situ (red PAN, <10m, bajo consumo).
   - Canal Wi-Fi IP (ESP32): Para el rol de Supervisor Remoto, permitiendo telemetría en tiempo real y comandos remotos vía HTTP/Sockets.
   - Sketch dedicado en arduino/CajeroSeguroIoT_ESP32_WiFi.ino.
5. **Evaluación Cuantitativa de Estabilidad:**
   - Medición de latencia RTT real de respuestas del hardware y socket sin retardos artificiales, con evidencia persistida en SQLite.

---

## 2. Módulos de la Aplicación Android

1. **Pantalla de Inicio de Sesión (LoginScreen.kt):**
   - Autenticación real contra SQLite validando hash SHA-256 + Salt.
   - Selector de roles: ADMIN y USUARIO FINAL.
   - Contador de intentos restantes y bloqueo automático tras 3 fallos.
   - Modal de desbloqueo administrativo y recuperación de contraseña.

2. **Pantalla de Conexión Híbrida (ConnectionScreen.kt):**
   - Canal 1: Escaneo y socket RFCOMM hacia módulo Bluetooth HC-05 (Operador Local).
   - Canal 2: Enlace TCP/IP hacia Gateway Wi-Fi ESP32 con IP y puerto configurable (Supervisor Remoto).
   - Estado de enlace dinámico: Desconectado, Bluetooth, Wi-Fi ESP32 o Híbrido simultáneo.
   - Modo Simulación interactivo para pruebas desacopladas de hardware.

3. **Pantalla de Monitoreo / Sensores (SensorReadingScreen.kt):**
   - Lectura en tiempo real del lector RFID RC522 (UID de tarjeta).
   - Lectura del teclado matricial 4x4 (ocultando PIN con asteriscos ****).
   - Réplica virtual de la pantalla LCD 16x2.
   - Registro de telemetría en vivo con marcas de tiempo.

4. **Pantalla de Activador / Actuadores (ActuatorWritingScreen.kt):**
   - Control analógico del servomotor SG90 mediante Slider interactivo (0° a 180°).
   - Posiciones predefinidas por RadioButtons: 180° (Dispensar), 90° (Reposo), 0° (Alerta).
   - Switch de Bloqueo de Emergencia en tiempo real.
   - Autorización de retiro móvil sin tarjeta física.
   - Consola de comandos hacia Arduino y ESP32.

5. **Pantalla de Interconexión y Estabilidad (InterconnectionScreen.kt):**
   - Demostración de topología multi-dispositivo (Terminal Local HC-05 + Supervisor Remoto Wi-Fi ESP32).
   - Prueba cuantitativa de RTT (Round-Trip Time) y tasa de pérdida de paquetes con registro en base de datos.
   - Matriz de desempeño en 4 escenarios de operación continua.

6. **Pantalla de Seguridad ISO 27400 (SecurityIsoScreen.kt):**
   - Demostración en vivo de hash SHA-256 + Salt y tramas con Checksum XOR.
   - Matriz de mitigación de 4 brechas críticas (Skimming, Sniffing, Fuerza Bruta y Replay Attacks).
   - Bitácora de auditoría persistente almacenada en SQLite (TABLE audit_logs).

---

## 3. Conexiones de Hardware

### 1. Arduino Uno (Controlador de Periféricos y Bluetooth HC-05):
* **Bluetooth HC-05:** Pines A0 (RX en Arduino) y A1 (TX en Arduino) mediante SoftwareSerial.
* **Lector RFID RC522:** Bus SPI (Pin 10 SDA, Pin 13 SCK, Pin 11 MOSI, Pin 12 MISO, Pin 9 RST, VCC a 3.3V).
* **Servomotor SG90:** Pin digital 8 (PWM).
* **Pantalla LCD 16x2:** Pines digitales 2 al 7.
* **Teclado Matricial 4x4:** Pines digitales y analógicos de entrada.

### 2. ESP32 (Controlador Principal Wi-Fi + Periféricos):
* **Modo AP Wi-Fi:** SSID ESP32_CAJERO_GATEWAY | IP por defecto: 192.168.4.1.
* **Servidor Web HTTP:** Puerto 80 (endpoints `/telemetry`, `/command`, `/ping`).
* **Bluetooth HC-05 en UART2:** GPIO 16 (RX2) y GPIO 17 (TX2) a 9600 baudios.
* **Lector RFID-RC522 (SPI):** SS GPIO 5, RST GPIO 22, SCK GPIO 18, MISO GPIO 19, MOSI GPIO 23.
* **Pantalla LCD 16x2:** RS GPIO 13, E GPIO 21, D4 GPIO 14, D5 GPIO 27, D6 GPIO 26, D7 GPIO 25.
* **Servomotor SG90:** GPIO 4 (PWM LEDC).
* **2 Pines de Sirena:** GPIO 2 y GPIO 15.

---

## 4. Instrucciones de Ejecución

1. **Instalación directa en teléfono Android:**
   - Instalar el archivo universal CajeroSeguroIoT.apk disponible en el repositorio y en el Escritorio.
   - Compatible con Android 7.0 (API 24) hasta Android 14/15 (API 34) en procesadores ARM y x86.

2. **Ejecución desde Android Studio:**
   - Abrir la carpeta del proyecto en Android Studio.
   - Sincronizar Gradle y presionar Run (Shift + F10) en un emulador o dispositivo físico.

3. **Credenciales preconfiguradas en SQLite:**
   - **ADMIN:** Usuario admin | Clave 1234
   - **ADMIN:** Usuario sophia | Clave 1234
   - **ADMIN:** Usuario ximena | Clave 1234
   - **USUARIO FINAL:** Usuario usuario | Clave 1234
   - **USUARIO FINAL:** Usuario cliente | Clave 1234
