package com.inacap.cajeroseguroiot.screens

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.text.input.VisualTransformation
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.inacap.cajeroseguroiot.bluetooth.BluetoothConnectionManager
import com.inacap.cajeroseguroiot.database.AtmDatabaseHelper
import com.inacap.cajeroseguroiot.ui.theme.*

/**
 * Pantalla de Login conectada a Base de Datos SQLite (Criterios 2.1.1.3, 2.1.2.7 y 2.1.3.8).
 * - Autenticación con hash criptográfico SHA-256 + Salt almacenado en SQLite.
 * - Roles estrictos solicitados: ADMIN y USUARIO FINAL.
 * - Bloqueo de cuenta tras 3 intentos fallidos consecutivos.
 * - Modal interactivo de Desbloqueo Administrativo y Recuperación de Contraseña.
 */
@Composable
fun LoginScreen(
    btManager: BluetoothConnectionManager,
    onLoginSuccess: (username: String, role: String) -> Unit
) {
    val context = LocalContext.current
    val dbHelper = remember { AtmDatabaseHelper.getInstance(context) }

    var username by remember { mutableStateOf("") }
    var password by remember { mutableStateOf("") }
    var passwordVisible by remember { mutableStateOf(false) }
    var selectedRole by remember { mutableStateOf("ADMIN") } // Roles: ADMIN | USUARIO FINAL
    var rememberSession by remember { mutableStateOf(true) }
    var errorMessage by remember { mutableStateOf<String?>(null) }
    var successMessage by remember { mutableStateOf<String?>(null) }
    var showUnlockDialog by remember { mutableStateOf(false) }
    var accountLockedUser by remember { mutableStateOf("") }

    // Diálogo de Desbloqueo Administrativo y Recuperación de Clave (Criterio 2.1.2.7)
    if (showUnlockDialog) {
        var adminUser by remember { mutableStateOf("admin") }
        var adminPass by remember { mutableStateOf("") }
        var targetUser by remember { mutableStateOf(if (accountLockedUser.isNotEmpty()) accountLockedUser else username) }
        var newPassword by remember { mutableStateOf("") }
        var dialogFeedback by remember { mutableStateOf<String?>(null) }
        var isDialogSuccess by remember { mutableStateOf(false) }

        AlertDialog(
            onDismissRequest = { showUnlockDialog = false },
            title = {
                Text(
                    text = "Desbloqueo y Recuperación",
                    fontWeight = FontWeight.Bold,
                    style = MaterialTheme.typography.titleMedium
                )
            },
            text = {
                Column(
                    modifier = Modifier
                        .fillMaxWidth()
                        .verticalScroll(rememberScrollState()),
                    verticalArrangement = Arrangement.spacedBy(10.dp)
                ) {
                    Text(
                        text = "Ingrese credenciales de un ADMINISTRADOR para autorizar el desbloqueo o restablecer contraseña en SQLite.",
                        style = MaterialTheme.typography.bodySmall,
                        color = TextSecondary
                    )

                    OutlinedTextField(
                        value = targetUser,
                        onValueChange = { targetUser = it },
                        label = { Text("Usuario a desbloquear") },
                        singleLine = true,
                        modifier = Modifier.fillMaxWidth()
                    )

                    OutlinedTextField(
                        value = adminUser,
                        onValueChange = { adminUser = it },
                        label = { Text("Usuario Administrador") },
                        singleLine = true,
                        modifier = Modifier.fillMaxWidth()
                    )

                    OutlinedTextField(
                        value = adminPass,
                        onValueChange = { adminPass = it },
                        label = { Text("Contraseña de Administrador") },
                        visualTransformation = PasswordVisualTransformation(),
                        keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Password),
                        singleLine = true,
                        modifier = Modifier.fillMaxWidth()
                    )

                    Divider(modifier = Modifier.padding(vertical = 4.dp))

                    Text(
                        text = "Opcional: Restablecer nueva clave de usuario",
                        style = MaterialTheme.typography.labelMedium,
                        fontWeight = FontWeight.SemiBold
                    )

                    OutlinedTextField(
                        value = newPassword,
                        onValueChange = { newPassword = it },
                        label = { Text("Nueva Clave (opcional)") },
                        placeholder = { Text("Mínimo 4 caracteres") },
                        visualTransformation = PasswordVisualTransformation(),
                        keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Password),
                        singleLine = true,
                        modifier = Modifier.fillMaxWidth()
                    )

                    if (dialogFeedback != null) {
                        Surface(
                            color = if (isDialogSuccess) BankSuccess.copy(alpha = 0.15f) else BankAlert.copy(alpha = 0.15f),
                            shape = RoundedCornerShape(8.dp),
                            modifier = Modifier.fillMaxWidth()
                        ) {
                            Text(
                                text = dialogFeedback ?: "",
                                color = if (isDialogSuccess) BankSuccess else BankAlert,
                                style = MaterialTheme.typography.bodySmall,
                                fontWeight = FontWeight.Bold,
                                modifier = Modifier.padding(8.dp),
                                textAlign = TextAlign.Center
                            )
                        }
                    }
                }
            },
            confirmButton = {
                Button(
                    onClick = {
                        if (newPassword.isNotEmpty()) {
                            // Recuperación con nueva clave
                            val (ok, msg) = dbHelper.recoverPasswordWithAdmin(
                                targetUser,
                                newPassword,
                                adminUser,
                                adminPass
                            )
                            isDialogSuccess = ok
                            dialogFeedback = msg
                            if (ok) {
                                errorMessage = null
                                successMessage = msg
                            }
                        } else {
                            // Solo desbloqueo administrativo
                            val (ok, msg) = dbHelper.unlockAccountWithAdmin(
                                targetUser,
                                adminUser,
                                adminPass
                            )
                            isDialogSuccess = ok
                            dialogFeedback = msg
                            if (ok) {
                                errorMessage = null
                                successMessage = msg
                            }
                        }
                    },
                    colors = ButtonDefaults.buttonColors(containerColor = BankPrimary)
                ) {
                    Text(if (newPassword.isNotEmpty()) "Restablecer Clave" else "Desbloquear Cuenta")
                }
            },
            dismissButton = {
                TextButton(onClick = { showUnlockDialog = false }) {
                    Text("Cerrar")
                }
            }
        )
    }

    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(MaterialTheme.colorScheme.background)
            .padding(20.dp),
        contentAlignment = Alignment.Center
    ) {
        Card(
            modifier = Modifier
                .fillMaxWidth()
                .verticalScroll(rememberScrollState()),
            shape = RoundedCornerShape(20.dp),
            colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surface),
            elevation = CardDefaults.cardElevation(defaultElevation = 6.dp)
        ) {
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(24.dp),
                horizontalAlignment = Alignment.CenterHorizontally
            ) {
                // Etiqueta del sistema
                Surface(
                    color = BankPrimary.copy(alpha = 0.12f),
                    shape = RoundedCornerShape(12.dp)
                ) {
                    Text(
                        text = "SISTEMA SEGURO IOT • SQLITE ACTIVE",
                        color = BankPrimary,
                        fontWeight = FontWeight.Bold,
                        fontSize = 11.sp,
                        modifier = Modifier.padding(horizontal = 12.dp, vertical = 6.dp)
                    )
                }

                Spacer(modifier = Modifier.height(10.dp))

                Text(
                    text = "Iniciar Sesión",
                    style = MaterialTheme.typography.headlineMedium,
                    fontWeight = FontWeight.Bold,
                    color = MaterialTheme.colorScheme.onSurface
                )

                Text(
                    text = "Autenticación persistente con SQLite y Hashes SHA-256",
                    style = MaterialTheme.typography.bodySmall,
                    color = TextSecondary,
                    textAlign = TextAlign.Center
                )

                Spacer(modifier = Modifier.height(20.dp))

                // Campo Usuario
                OutlinedTextField(
                    value = username,
                    onValueChange = {
                        username = it
                        errorMessage = null
                        successMessage = null
                    },
                    label = { Text("Usuario") },
                    placeholder = { Text("Ej: admin o usuario") },
                    singleLine = true,
                    modifier = Modifier.fillMaxWidth(),
                    shape = RoundedCornerShape(10.dp)
                )

                Spacer(modifier = Modifier.height(14.dp))

                // Campo Contraseña con máscara
                OutlinedTextField(
                    value = password,
                    onValueChange = {
                        password = it
                        errorMessage = null
                        successMessage = null
                    },
                    label = { Text("Contraseña") },
                    placeholder = { Text("PIN / Clave de acceso") },
                    singleLine = true,
                    visualTransformation = if (passwordVisible) VisualTransformation.None else PasswordVisualTransformation(),
                    keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Password),
                    trailingIcon = {
                        TextButton(onClick = { passwordVisible = !passwordVisible }) {
                            Text(
                                text = if (passwordVisible) "Ocultar" else "Ver",
                                style = MaterialTheme.typography.labelSmall
                            )
                        }
                    },
                    modifier = Modifier.fillMaxWidth(),
                    shape = RoundedCornerShape(10.dp)
                )

                Spacer(modifier = Modifier.height(16.dp))

                // Selección estricta de Roles requerida por el docente: ADMIN | USUARIO FINAL
                Text(
                    text = "Rol en el Sistema (Requerimiento docente):",
                    style = MaterialTheme.typography.labelMedium,
                    fontWeight = FontWeight.SemiBold,
                    modifier = Modifier.fillMaxWidth()
                )

                Spacer(modifier = Modifier.height(4.dp))

                Row(
                    modifier = Modifier.fillMaxWidth(),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    RadioButton(
                        selected = selectedRole == "ADMIN",
                        onClick = { selectedRole = "ADMIN" }
                    )
                    Text(
                        text = "ADMIN (Supervisor / Administrador)",
                        style = MaterialTheme.typography.bodyMedium,
                        modifier = Modifier.weight(1f)
                    )
                }

                Row(
                    modifier = Modifier.fillMaxWidth(),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    RadioButton(
                        selected = selectedRole == "USUARIO FINAL",
                        onClick = { selectedRole = "USUARIO FINAL" }
                    )
                    Text(
                        text = "USUARIO FINAL (Cliente / Operador)",
                        style = MaterialTheme.typography.bodyMedium,
                        modifier = Modifier.weight(1f)
                    )
                }

                Spacer(modifier = Modifier.height(8.dp))

                // Switch de recordar credenciales
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.SpaceBetween,
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Text(
                        text = "Recordar credenciales",
                        style = MaterialTheme.typography.bodySmall,
                        color = TextSecondary
                    )
                    Switch(
                        checked = rememberSession,
                        onCheckedChange = { rememberSession = it }
                    )
                }

                // Mensaje de éxito
                if (successMessage != null) {
                    Spacer(modifier = Modifier.height(10.dp))
                    Surface(
                        color = BankSuccess.copy(alpha = 0.15f),
                        shape = RoundedCornerShape(10.dp),
                        modifier = Modifier.fillMaxWidth()
                    ) {
                        Text(
                            text = successMessage ?: "",
                            color = BankSuccess,
                            style = MaterialTheme.typography.bodySmall,
                            fontWeight = FontWeight.Bold,
                            textAlign = TextAlign.Center,
                            modifier = Modifier.padding(10.dp)
                        )
                    }
                }

                // Mensaje de error
                if (errorMessage != null) {
                    Spacer(modifier = Modifier.height(10.dp))
                    Surface(
                        color = BankAlert.copy(alpha = 0.15f),
                        shape = RoundedCornerShape(10.dp),
                        modifier = Modifier.fillMaxWidth()
                    ) {
                        Text(
                            text = errorMessage ?: "",
                            color = BankAlert,
                            style = MaterialTheme.typography.bodySmall,
                            fontWeight = FontWeight.Bold,
                            textAlign = TextAlign.Center,
                            modifier = Modifier.padding(10.dp)
                        )
                    }
                }

                Spacer(modifier = Modifier.height(16.dp))

                // Botón Iniciar Sesión con validación SQLite
                Button(
                    onClick = {
                        val userTrim = username.trim()
                        val passTrim = password.trim()
                        successMessage = null

                        if (userTrim.isEmpty() || passTrim.isEmpty()) {
                            errorMessage = "⚠️ Debe ingresar usuario y contraseña."
                        } else if (passTrim.length < 4) {
                            errorMessage = "⚠️ La contraseña debe tener al menos 4 caracteres."
                        } else {
                            // Autenticación real contra SQLite y validación de hash + salt
                            when (val result = dbHelper.authenticate(userTrim, passTrim, selectedRole)) {
                                is AtmDatabaseHelper.AuthResult.Success -> {
                                    errorMessage = null
                                    btManager.currentRole.value = result.role
                                    // Requerimiento: una vez ingresado el usuario el servomotor se tiene que mover
                                    btManager.triggerServoMovement("Ingreso de usuario '${result.username}' (Rol: ${result.role})")
                                    onLoginSuccess(result.username, result.role)
                                }
                                is AtmDatabaseHelper.AuthResult.InvalidPassword -> {
                                    errorMessage = "⚠️ Contraseña incorrecta. Le quedan ${result.remainingAttempts} intento(s) antes del bloqueo."
                                }
                                is AtmDatabaseHelper.AuthResult.AccountLocked -> {
                                    accountLockedUser = result.username
                                    errorMessage = result.message
                                }
                                is AtmDatabaseHelper.AuthResult.UserNotFound -> {
                                    errorMessage = "⛔ Usuario '$userTrim' no registrado en la base de datos SQLite."
                                }
                                is AtmDatabaseHelper.AuthResult.RoleMismatch -> {
                                    errorMessage = "⚠️ ${result.requiredRole}"
                                }
                            }
                        }
                    },
                    modifier = Modifier
                        .fillMaxWidth()
                        .height(48.dp),
                    colors = ButtonDefaults.buttonColors(containerColor = BankPrimary),
                    shape = RoundedCornerShape(10.dp)
                ) {
                    Text(
                        text = "Ingresar a la Aplicación",
                        fontSize = 15.sp,
                        fontWeight = FontWeight.Bold
                    )
                }

                Spacer(modifier = Modifier.height(10.dp))

                // Botón de Desbloqueo Administrativo / Recuperación (Criterio 2.1.2.7)
                OutlinedButton(
                    onClick = { showUnlockDialog = true },
                    modifier = Modifier.fillMaxWidth(),
                    shape = RoundedCornerShape(10.dp)
                ) {
                    Text(
                        text = "🔓 Desbloqueo Administrativo / Recuperar Clave",
                        fontSize = 12.sp,
                        fontWeight = FontWeight.SemiBold
                    )
                }

                Spacer(modifier = Modifier.height(12.dp))

                Text(
                    text = "Usuarios SQLite: admin (ADMIN, 1234) | usuario (USUARIO FINAL, 1234)",
                    style = MaterialTheme.typography.labelSmall,
                    color = TextSecondary,
                    textAlign = TextAlign.Center
                )
            }
        }
    }
}
