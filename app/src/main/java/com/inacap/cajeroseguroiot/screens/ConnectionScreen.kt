package com.inacap.cajeroseguroiot.screens

import android.annotation.SuppressLint
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.inacap.cajeroseguroiot.bluetooth.BluetoothConnectionManager
import com.inacap.cajeroseguroiot.bluetooth.ConnectionStatus
import com.inacap.cajeroseguroiot.ui.theme.*

@SuppressLint("MissingPermission")
@Composable
fun ConnectionScreen(
    btManager: BluetoothConnectionManager,
    onRequestPermissions: () -> Unit
) {
    val status = btManager.connectionStatus.value
    val connectedDevice = btManager.connectedDeviceName.value
    val isWifi = btManager.isWifiConnected.value
    var inputIp by remember { mutableStateOf(btManager.esp32IpAddress.value) }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(16.dp)
    ) {
        // 1. Tarjeta Principal de Estado de Enlace Híbrido (Criterios 2.1.2.5 y 2.1.4.13)
        Card(
            modifier = Modifier.fillMaxWidth(),
            shape = RoundedCornerShape(16.dp),
            colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surface)
        ) {
            Column(modifier = Modifier.padding(16.dp)) {
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.SpaceBetween,
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Text(
                        text = "Estado de Enlace IoT (ESP32)",
                        style = MaterialTheme.typography.titleLarge,
                        color = MaterialTheme.colorScheme.onSurface
                    )
                    // Indicador luminoso de estado
                    val (statusColor, statusText) = when (status) {
                        ConnectionStatus.CONNECTED_HYBRID -> Pair(BankSuccess, "HÍBRIDO (BT + WI-FI)")
                        ConnectionStatus.CONNECTED_WIFI_ESP32 -> Pair(BankAccentTeal, "WI-FI ESP32")
                        ConnectionStatus.CONNECTED_BLUETOOTH -> Pair(BankSuccess, "BLUETOOTH HC-05")
                        ConnectionStatus.CONNECTED_SIMULATOR -> Pair(BankWarning, "MODO SIMULADOR")
                        ConnectionStatus.CONNECTING -> Pair(BankWarning, "CONECTANDO...")
                        ConnectionStatus.DISCONNECTED -> Pair(BankAlert, "DESCONECTADO")
                    }
                    Surface(
                        color = statusColor.copy(alpha = 0.2f),
                        shape = RoundedCornerShape(20.dp)
                    ) {
                        Row(
                            verticalAlignment = Alignment.CenterVertically,
                            modifier = Modifier.padding(horizontal = 10.dp, vertical = 4.dp)
                        ) {
                            Box(
                                modifier = Modifier
                                    .size(8.dp)
                                    .clip(CircleShape)
                                    .background(statusColor)
                            )
                            Spacer(modifier = Modifier.width(6.dp))
                            Text(
                                text = statusText,
                                style = MaterialTheme.typography.labelMedium,
                                color = statusColor,
                                fontWeight = FontWeight.Bold
                            )
                        }
                    }
                }

                Spacer(modifier = Modifier.height(10.dp))

                Text(
                    text = "Enlace activo: $connectedDevice",
                    style = MaterialTheme.typography.bodyLarge,
                    color = TextSecondary
                )

                Spacer(modifier = Modifier.height(14.dp))

                Row(modifier = Modifier.fillMaxWidth()) {
                    if (status != ConnectionStatus.DISCONNECTED) {
                        Button(
                            onClick = {
                                btManager.disconnect()
                                btManager.disconnectWifi()
                            },
                            colors = ButtonDefaults.buttonColors(containerColor = BankAlert),
                            modifier = Modifier.weight(1f)
                        ) {
                            Text("Desconectar Todo")
                        }
                        Spacer(modifier = Modifier.width(8.dp))
                        OutlinedButton(
                            onClick = { btManager.simulateLinkDropAndReconnect() },
                            modifier = Modifier.weight(1f)
                        ) {
                            Text("Simular Caída", fontSize = 12.sp)
                        }
                    } else {
                        Button(
                            onClick = {
                                onRequestPermissions()
                                btManager.refreshPairedDevices()
                            },
                            colors = ButtonDefaults.buttonColors(containerColor = BankPrimary),
                            modifier = Modifier.weight(1f)
                        ) {
                            Text("Buscar Bluetooth")
                        }
                    }

                    Spacer(modifier = Modifier.width(8.dp))

                    OutlinedButton(
                        onClick = { btManager.startSimulatorMode() },
                        modifier = Modifier.weight(1f)
                    ) {
                        Text("Simulador ESP32")
                    }
                }
            }
        }

        Spacer(modifier = Modifier.height(14.dp))

        // Réplica en vivo de Pantalla LCD 16x2 para confirmar mensajes al conectar BT / Wi-Fi
        Card(
            modifier = Modifier
                .fillMaxWidth()
                .border(2.dp, Color(0xFF22C55E), RoundedCornerShape(12.dp)),
            shape = RoundedCornerShape(12.dp),
            colors = CardDefaults.cardColors(containerColor = Color(0xFF064E3B))
        ) {
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(14.dp)
            ) {
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.SpaceBetween
                ) {
                    Text(
                        text = "DISPLAY LCD 16x2",
                        color = Color(0xFF86EFAC),
                        style = MaterialTheme.typography.labelSmall,
                        fontFamily = FontFamily.Monospace
                    )
                    Text(
                        text = "SERVO: ${btManager.servoAngle.intValue}°",
                        color = Color(0xFF86EFAC),
                        style = MaterialTheme.typography.labelSmall,
                        fontFamily = FontFamily.Monospace
                    )
                }
                Spacer(modifier = Modifier.height(6.dp))
                Text(
                    text = btManager.lcdLine1.value.padEnd(16, ' '),
                    color = Color(0xFFF0FDF4),
                    fontSize = 18.sp,
                    fontFamily = FontFamily.Monospace,
                    fontWeight = FontWeight.Bold
                )
                Text(
                    text = btManager.lcdLine2.value.padEnd(16, ' '),
                    color = Color(0xFFBBF7D0),
                    fontSize = 18.sp,
                    fontFamily = FontFamily.Monospace,
                    fontWeight = FontWeight.Bold
                )
            }
        }

        Spacer(modifier = Modifier.height(14.dp))

        // 2. Canal Wi-Fi ESP32 para Supervisor Remoto (Requerimiento docente estricto)
        Card(
            modifier = Modifier.fillMaxWidth(),
            shape = RoundedCornerShape(16.dp),
            colors = CardDefaults.cardColors(
                containerColor = if (isWifi) BankAccentTeal.copy(alpha = 0.08f) else MaterialTheme.colorScheme.surface
            )
        ) {
            Column(modifier = Modifier.padding(16.dp)) {
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.SpaceBetween,
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Column {
                        Text(
                            text = "Canal Wi-Fi: ESP32 Gateway",
                            style = MaterialTheme.typography.titleMedium,
                            fontWeight = FontWeight.Bold
                        )
                        Text(
                            text = "Conexión Wi-Fi TCP/IP directa hacia placa ESP32 (Puerto 80)",
                            style = MaterialTheme.typography.bodySmall,
                            color = TextSecondary
                        )
                    }
                    Surface(
                        color = if (isWifi) BankSuccess.copy(alpha = 0.2f) else BankAlert.copy(alpha = 0.2f),
                        shape = RoundedCornerShape(8.dp)
                    ) {
                        Text(
                            text = when {
                                isWifi && btManager.isEsp32HardwareReachable.value -> "ESP32 ACTIVO"
                                isWifi -> "SIMULADO"
                                else -> "STANDBY"
                            },
                            color = if (isWifi) BankSuccess else BankAlert,
                            fontWeight = FontWeight.Bold,
                            fontSize = 11.sp,
                            modifier = Modifier.padding(horizontal = 8.dp, vertical = 3.dp)
                        )
                    }
                }

                Spacer(modifier = Modifier.height(12.dp))

                OutlinedTextField(
                    value = inputIp,
                    onValueChange = { inputIp = it },
                    label = { Text("Dirección IP ESP32 Gateway") },
                    placeholder = { Text("Ej: 192.168.4.1 o 192.168.1.100") },
                    singleLine = true,
                    modifier = Modifier.fillMaxWidth(),
                    shape = RoundedCornerShape(10.dp)
                )

                Spacer(modifier = Modifier.height(8.dp))

                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.SpaceBetween
                ) {
                    Text(
                        text = "SSID: ${btManager.esp32Ssid.value} | Puerto: ${btManager.esp32Port.intValue}",
                        style = MaterialTheme.typography.labelSmall,
                        color = TextSecondary
                    )
                    Text(
                        text = "Señal: ${btManager.wifiSignalRssi.value}",
                        style = MaterialTheme.typography.labelSmall,
                        color = BankSuccess
                    )
                }

                Spacer(modifier = Modifier.height(12.dp))

                Row(modifier = Modifier.fillMaxWidth()) {
                    if (!isWifi) {
                        Button(
                            onClick = { btManager.connectWifiEsp32(inputIp) },
                            colors = ButtonDefaults.buttonColors(containerColor = BankAccentTeal),
                            modifier = Modifier.weight(1f),
                            shape = RoundedCornerShape(8.dp)
                        ) {
                            Text("Conectar Wi-Fi ESP32")
                        }
                    } else {
                        OutlinedButton(
                            onClick = { btManager.disconnectWifi() },
                            modifier = Modifier.weight(1f),
                            shape = RoundedCornerShape(8.dp)
                        ) {
                            Text("Desconectar Wi-Fi")
                        }
                    }
                }
            }
        }

        Spacer(modifier = Modifier.height(18.dp))

        // 3. Canal Bluetooth HC-05 (Operador Local en el Cajero)
        Text(
            text = "Canal Bluetooth: HC-05 conectado a ESP32",
            style = MaterialTheme.typography.titleMedium,
            fontWeight = FontWeight.Bold,
            color = MaterialTheme.colorScheme.onBackground
        )
        Text(
            text = "Módulo HC-05 en UART2 del ESP32 (GPIO 16/17 - 9600 baudios)",
            style = MaterialTheme.typography.bodyMedium,
            color = TextSecondary
        )

        Spacer(modifier = Modifier.height(10.dp))

        Button(
            onClick = {
                onRequestPermissions()
                btManager.connectToEsp32Bluetooth("CajeroESP32")
            },
            colors = ButtonDefaults.buttonColors(containerColor = BankPrimary),
            modifier = Modifier.fillMaxWidth(),
            shape = RoundedCornerShape(10.dp)
        ) {
            Text("Conectar directo a CajeroESP32 (Bluetooth SPP)")
        }

        Spacer(modifier = Modifier.height(10.dp))

        if (btManager.pairedDevices.isEmpty()) {
            Card(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(vertical = 8.dp),
                shape = RoundedCornerShape(12.dp)
            ) {
                Column(
                    modifier = Modifier.padding(16.dp),
                    horizontalAlignment = Alignment.CenterHorizontally
                ) {
                    Text(
                        text = "No se detectan dispositivos Bluetooth emparejados.",
                        style = MaterialTheme.typography.bodyMedium,
                        color = TextSecondary
                    )
                    Spacer(modifier = Modifier.height(6.dp))
                    Text(
                        text = "Vincule el módulo HC-05 del ESP32 en Ajustes o use 'Simulador ESP32'.",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                }
            }
        } else {
            Column(
                modifier = Modifier.fillMaxWidth(),
                verticalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                btManager.pairedDevices.forEach { device ->
                    Card(
                        modifier = Modifier
                            .fillMaxWidth()
                            .clickable { btManager.connectToDevice(device) },
                        shape = RoundedCornerShape(12.dp),
                        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surface)
                    ) {
                        Row(
                            modifier = Modifier
                                .fillMaxWidth()
                                .padding(14.dp),
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.SpaceBetween
                        ) {
                            Column {
                                Text(
                                    text = device.name ?: "Dispositivo HC-05",
                                    style = MaterialTheme.typography.titleMedium,
                                    fontWeight = FontWeight.Bold
                                )
                                Text(
                                    text = device.address,
                                    style = MaterialTheme.typography.bodyMedium,
                                    color = TextSecondary
                                )
                            }
                            Button(
                                onClick = { btManager.connectToDevice(device) },
                                colors = ButtonDefaults.buttonColors(containerColor = BankPrimary)
                            ) {
                                Text("Conectar")
                            }
                        }
                    }
                }
            }
        }
    }
}
