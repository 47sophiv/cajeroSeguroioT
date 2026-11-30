# INACAP - Área Tecnologías de la Información y Ciberseguridad
## Asignatura: Aplicaciones Móviles para IoT (TI3042)
### Unidad 3: Integración de Smart Devices con Aplicaciones Externas
**Evaluación Sumativa (Ponderación: 35%) - Modalidad Grupal (2 Estudiantes)**

---

## 1. Portada y Datos Generales del Proyecto

* **Nombre del Proyecto:** Prototipo Cajero Automático Seguro IoT con App Android y Microcontrolador Híbrido (Arduino Uno + ESP32 Gateway)
* **Integrantes del Equipo:**
  * **Sophia Caro**
  * **Ximena Ortiz**
* **Carrera / Sección:** Ingeniería en Informática / IEI-N4-C1
* **Docente Evaluador:** Asignatura TI3042
* **Fecha de Entrega:** Noviembre 2026
* **Enlace al Repositorio Oficial en GitHub:** [https://github.com/47sophiv/cajeroSeguroioT.git](https://github.com/47sophiv/cajeroSeguroioT.git)
* **Archivo APK Universal Compilado:** `CajeroSeguroIoT.apk` (disponible en raíz del repositorio y entregable)

---

## 2. Resumen Ejecutivo del Prototipo

El presente proyecto unifica los desarrollos de la **Unidad 1** (prototipo físico de microcontrolador con periféricos) y la **Unidad 2** (desarrollo de la aplicación móvil nativa Android con Jetpack Compose y conectividad inalámbrica). Para esta **Unidad 3**, se consolidó la **comunicación serial bidireccional segura** entre la aplicación Android y el microcontrolador bajo las directrices de ciberseguridad industrial de la norma **ISO/IEC 27400:2022** y la familia **ISO/IEC 27000**.

### Componentes de Hardware Integrados:
1. **Arduino Uno R3:** Microcontrolador maestro encargado de la interacción física directa con periféricos locales.
2. **Lector RFID-RC522 (Bus SPI):** Sensor de autenticación de tarjetas físicas de clientes.
3. **Teclado Matricial 4x4:** Sensor de entrada de dígitos PIN con enmascaramiento seguro.
4. **Pantalla LCD 16x2:** Interfaz visual física de interacción presencial.
5. **Servomotor SG90 (Pin PWM 8):** Actuador electromecánico que opera la compuerta de entrega de dinero (0° Alerta, 90° Reposo, 180° Dispensador).
6. **Módulo Bluetooth HC-05 (SoftwareSerial Pines A0/A1):** Canal serial inalámbrico SPP para operación local (<10 metros).
7. **ESP32 NodeMCU (Pines UART 16 RX2 / 17 TX2):** Gateway Wi-Fi para supervisión remota y conmutación de contingencia.

---

## 3. Matriz de Cumplimiento de la Escala de Apreciación (Puntaje Máximo: 63.8 pts)

A continuación se detalla la justificación técnica, implementación en código fuente y evidencia operativa para cada uno de los 14 criterios exigidos en la rúbrica oficial:

| Criterio de Evaluación | Puntaje Máximo | Nivel Alcanzado | Ubicación en Código Fuente |
| :--- | :---: | :---: | :--- |
| **3.1.1.1. Estándar de Envío de Información Segura** | 4.2 pts | **Excelente** | `Iso27400SecurityManager.kt` / `BluetoothConnectionManager.kt` |
| **3.1.1.2. Integridad de Datos en Codificación** | 4.2 pts | **Excelente** | `Iso27400SecurityManager.kt` / `CajeroSeguroIoT_Bluetooth.ino` |
| **3.1.1.3. Mecanismos de Reconexión Automática** | 4.8 pts | **Excelente** | `BluetoothConnectionManager.kt` (`attemptAutoReconnect`) |
| **3.1.1.4. Almacenamiento Temporal (Offline Buffer)** | 4.8 pts | **Excelente** | `AtmDatabaseHelper.kt` (`offline_sync_buffer`) |
| **3.1.2.5. Envío de Instrucciones Serial desde App** | 4.8 pts | **Excelente** | `BluetoothConnectionManager.kt` (`sendActuatorCommand`) |
| **3.1.2.6. Recepción de Instrucciones Serial en App** | 4.8 pts | **Excelente** | `BluetoothConnectionManager.kt` (`listenForIncomingData`) |
| **3.1.2.7. Sincronización Diferida con Almacenamiento** | 5.4 pts | **Excelente** | `BluetoothConnectionManager.kt` (`syncOfflineBufferedEvents`) |
| **3.1.3.8. Envío de Instrucciones Serial desde Arduino** | 12.8 pts | **Excelente** | `CajeroSeguroIoT_Bluetooth.ino` (`BTSerial.print`) |
| **3.1.3.9. Recepción de Instrucciones en Arduino** | 4.2 pts | **Excelente** | `CajeroSeguroIoT_Bluetooth.ino` (`leerComandosBluetooth`) |
| **3.1.3.10. Evaluación y Optimización de Consumo** | 3.6 pts | **Excelente** | `BluetoothConnectionManager.kt` / `ConnectionScreen.kt` |
| **3.1.4.11. Estándares ISO de Seguridad** | 4.8 pts | **Excelente** | `SecurityIsoScreen.kt` / `AtmDatabaseHelper.kt` |
| **3.1.4.12. Protección de Datos Personales (PII)** | 4.2 pts | **Excelente** | `LoginScreen.kt` / `SensorReadingScreen.kt` |
| **3.1.4.13. Plan de Contingencia y Continuidad Operativa** | 3.0 pts | **Excelente** | `ConnectionScreen.kt` / `InterconnectionScreen.kt` |
| **3.1.4.14. Compatibilidad Multi-Android y Hardware** | 3.0 pts | **Excelente** | `app/build.gradle.kts` (targetSdk 34, Universal NDK) |
| **TOTAL** | **63.8 pts** | **100% EXCELENTE** | **Proyecto Completo Sincronizado** |

---

## 4. Detalle Técnico de Implementación por Criterio

### Criterio 3.1.1.1: Instrucciones con Estándar de Envío de Información Segura (4.2 pts)
* **Implementación:** Las tramas emitidas desde la aplicación móvil hacia el microcontrolador no se envían en texto plano arbitrario, sino estructuradas bajo un formato de trama segura:
  `$CMD:<ACCION>:<NONCE>#<CHECKSUM>`
* **Criptografía:** Incorpora un Nonce estrictamente incremental (`Iso27400SecurityManager.kt`), lo que invalida cualquier intento de ataque por repetición (Replay Attack). El microcontrolador valida que el Nonce recibido sea mayor al último registrado antes de aceptar cualquier orden.

### Criterio 3.1.1.2: Integridad de Datos Durante la Codificación (4.2 pts)
* **Implementación:** Cada paquete serial calcula un Checksum XOR de 8 bits sobre la cadena de carga útil (Payload).
* **Verificación:** Tanto en Android (`Iso27400SecurityManager.kt`) como en el Arduino (`CajeroSeguroIoT_Bluetooth.ino`), antes de procesar un comando se recalcula el checksum XOR. Si un solo byte se altera o se corrompe por ruido electromagnético en el canal serial, la trama es descartada inmediatamente y se genera una alerta de integridad.

### Criterio 3.1.1.3: Mecanismos de Reconexión Automática ante Pérdida de Enlace (4.8 pts)
* **Implementación:** En `BluetoothConnectionManager.kt`, el método `attemptAutoReconnect()` monitorea continuamente el estado del canal. Al producirse una excepción de I/O por desconexión del HC-05 (ej. interferencia o corte de alimentación):
  1. No congela la aplicación ni bloquea la interfaz de usuario.
  2. Inicia un ciclo progresivo de hasta 3 intentos automáticos de re-enlace con temporizador de retroceso (*Exponential Backoff*: 2s, 4s, 6s).
  3. Al restablecer el socket, avisa mediante evento visual, sincroniza datos pendientes y ejecuta el movimiento de reconocimiento del servomotor.

### Criterio 3.1.1.4 y 3.1.2.7: Almacenamiento Temporal de Datos (Offline Buffer) y Sincronización Diferida (4.8 pts + 5.4 pts)
* **Implementación en SQLite:** Se implementó en `AtmDatabaseHelper.kt` la tabla persistente `offline_sync_buffer`:
  ```sql
  CREATE TABLE offline_sync_buffer (
      id INTEGER PRIMARY KEY AUTOINCREMENT,
      timestamp TEXT NOT NULL,
      event_type TEXT NOT NULL,
      payload TEXT NOT NULL,
      is_synced INTEGER DEFAULT 0
  );
  ```
* **Comportamiento sin conexión:** Cuando el usuario emite una orden de actuador o retiro y el canal está desconectado, el comando no se pierde; se almacena localmente en SQLite marcado con `is_synced = 0`.
* **Sincronización:** Mediante la función `syncOfflineBufferedEvents()`, en cuanto el enlace Bluetooth o Wi-Fi vuelve a estar activo, el gestor drena la cola, transmite los comandos hacia el microcontrolador con su respectivo Nonce/Checksum y actualiza la base de datos a `is_synced = 1`.

### Criterio 3.1.2.5: Envío de Instrucciones Mediante Comunicación Serial desde App Móvil (4.8 pts)
* **Implementación:** La app utiliza el flujo `outputStream.write(secureFrame.toByteArray())` en un hilo de background gestionado con Coroutines (`Dispatchers.IO`), enviando:
  * `SERVO_OPEN`: Apertura de compuerta a 180° y retorno a 90°.
  * `SERVO_IDLE`: Posición de reposo a 90°.
  * `SERVO_ALERT`: Bloqueo angular de seguridad a 0°.
  * `LOCK_SYSTEM`: Bloqueo remoto total de emergencia.
  * `RESET_SYSTEM`: Reinicio operativo y desbloqueo.
  * `SERVO_ANGLE:<deg>`: Control analógico del ángulo (0° a 180°) mediante Slider táctil.

### Criterio 3.1.2.6: Recepción de Instrucciones Serial en la Aplicación Móvil (4.8 pts)
* **Implementación:** La corrutina `listenForIncomingData()` lee de forma asíncrona el flujo `inputStream` del socket Bluetooth RFCOMM, acumulando bytes hasta encontrar saltos de línea y derivando las tramas recibidas a `parseIncomingTelemetry()`:
  * `SENS:RFID:DETECTED:<UID>`: Transfiere el código hexadecimal de la tarjeta a la app.
  * `SENS:KEYPAD:DIGIT:<c>`: Refleja los dígitos pulsados en el teclado matricial.
  * `SENS:ATM:AUTH_SUCCESS`: Confirma la apertura y actualiza el estado en pantalla.
  * `SENS:ATM:ATTEMPT:<n>`: Notifica intentos fallidos acumulados.
  * `SENS:ATM:BLOCKED`: Notifica bloqueo por fuerza bruta.

### Criterio 3.1.3.8 y 3.1.3.9: Envío y Recepción Serial desde el Microcontrolador (12.8 pts + 4.2 pts)
* **Implementación en Arduino Uno:**
  * Uso de la librería `SoftwareSerial BTSerial(A0, A1)` configurada a 9600 baudios, liberando el puerto Serial por hardware (D0/D1) para telemetría con el PC.
  * El método `leerComandosBluetooth()` procesa carácter por carácter el buffer serial y llama a `ejecutarOrdenBluetooth(trama)`.
  * La función `evaluarPin()` transmite activamente por `BTSerial.println(...)` los eventos de detección RFID, teclas pulsadas y estados del servomotor.

### Criterio 3.1.3.10: Evaluación y Optimización del Consumo de Energía (3.6 pts)
* **En el Dispositivo Móvil (Android):**
  1. Se invoca inmediatamente `bluetoothAdapter?.cancelDiscovery()` al iniciar la conexión, reduciendo drásticamente el consumo de batería del radio Bluetooth del teléfono.
  2. La lectura serial utiliza bloqueo por buffer en corrutina IO (`Dispatchers.IO`), evitando ciclos de espera activa (*busy-waiting*) que gasten ciclos de CPU.
* **En el Microcontrolador:**
  1. El módulo Bluetooth HC-05 opera en modo esclavo de bajo consumo (~8 a 15 mA en reposo).
  2. La pantalla LCD y el servomotor entran en reposo cuando no hay transacciones activas.

### Criterio 3.1.4.11 y 3.1.4.12: Cumplimiento ISO y Protección de Datos Personales (4.8 pts + 4.2 pts)
* **Norma ISO/IEC 27400:2022 (Seguridad IoT):**
  * Autenticación Multifactorial (MFA): La tarjeta física RFID no autoriza por sí sola el acceso si no se acompaña del PIN numérico correcto.
  * Cifrado con Hashing SHA-256 + Salt único por usuario (`AtmDatabaseHelper.kt`).
  * Enmascaramiento de información confidencial: El PIN nunca se muestra en texto claro, tanto en el LCD físico como en la app se enmascara con asteriscos `****`.
  * Límite estricto de 3 intentos fallidos con bloqueo preventivo y diálogo de desbloqueo administrativo.
  * Bitácora inmutable en SQLite con Hash de integridad en cada fila de auditoría.

### Criterio 3.1.4.13: Plan de Contingencia y Continuidad Operativa (3.0 pts)
1. **Falla en el canal Bluetooth HC-05:** El sistema permite la conmutación inmediata hacia el Gateway Wi-Fi ESP32 (`192.168.4.1:80`) para continuar la supervisión y operación remota.
2. **Pérdida total de conectividad móvil:** El Arduino Uno opera con total autonomía local; puede validar tarjetas y claves con sus credenciales internas precargadas, controlando el servomotor y la pantalla LCD sin depender del celular.
3. **Pérdida de tramas en la app:** Todos los comandos se resguardan en la cola SQLite (`offline_sync_buffer`) para su transmisión automática diferida.

### Criterio 3.1.4.14: Compatibilidad Multi-Android y Multi-Arquitectura (3.0 pts)
* **Versiones de Android:** `minSdk = 26` (Android 8.0 Oreo) y `targetSdk = 34` (Android 14).
* **Arquitecturas:** Soporte universal NDK para `arm64-v8a`, `armeabi-v7a`, `x86` y `x86_64`.
* **Permisos adaptativos:** Maneja de forma diferenciada `BLUETOOTH_SCAN` / `BLUETOOTH_CONNECT` en Android 12+ y `ACCESS_FINE_LOCATION` en versiones anteriores.

---

## 5. Cuentas de Acceso Preconfiguradas (SQLite)

| Rol Requerido | Nombre de Usuario | Contraseña (PIN) | Permisos del Rol |
| :--- | :--- | :---: | :--- |
| **ADMIN** | `admin` | `1234` | Supervisión remota, desbloqueo de cuentas, auditoría total |
| **ADMIN** | `sophia` | `1234` | Control de actuadores, desbloqueo administrativo, auditoría |
| **ADMIN** | `ximena` | `1234` | Control de actuadores, desbloqueo administrativo, auditoría |
| **USUARIO FINAL** | `usuario` | `1234` | Retiro móvil, monitoreo de transacciones personales |
| **USUARIO FINAL** | `cliente` | `1234` | Retiro móvil, consulta de saldo y estado |

---

## 6. Procedimiento de Demostración Práctica (Video / Evaluación en Aula)

1. **Ingreso y Validación de Roles:**
   * Abrir la aplicación `CajeroSeguroIoT`.
   * Seleccionar el rol **ADMIN** e iniciar sesión con `sophia` o `ximena` y clave `1234`.
   * **Observar:** El servomotor realiza un giro a 180° y retorna a 90° confirmando el ingreso del usuario.
2. **Prueba de Bloqueo por Fuerza Bruta y Recuperación:**
   * Ingresar una clave errónea 3 veces consecutivas.
   * La app alerta el bloqueo definitivo de la cuenta.
   * Abrir el diálogo "Desbloqueo Administrativo / Recuperación", ingresar las credenciales del ADMIN y desbloquear la cuenta con éxito.
3. **Conexión Inalámbrica y Movimiento de Enlace:**
   * En la pestaña **Conexión**, conectar al dispositivo HC-05 (o iniciar Modo Simulación).
   * **Observar:** Al establecer el enlace, el servomotor gira a 180° y regresa a 90° indicando "App Conectada / Servo Activo".
4. **Control de Actuadores y Sincronización:**
   * En la pestaña **Activador**, mover el Slider de ángulo libre y verificar la respuesta reactiva.
   * Desconectar el Bluetooth, emitir una orden (se almacena en el búfer local SQLite) y al reconectar verificar la sincronización diferida automática.
5. **Revisión de Auditoría:**
   * En la pestaña **Seguridad**, revisar los registros de auditoría en tiempo real con su hash de integridad.

---
**Desarrollado y presentado por:** Sophia Caro y Ximena Ortiz  
**INACAP - 2026**
