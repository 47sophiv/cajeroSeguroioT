package com.inacap.cajeroseguroiot.database

import android.content.ContentValues
import android.content.Context
import android.database.sqlite.SQLiteDatabase
import android.database.sqlite.SQLiteOpenHelper
import com.inacap.cajeroseguroiot.security.Iso27400SecurityManager
import java.security.MessageDigest
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/**
 * Base de Datos SQLite para autenticación y persistencia de eventos (Criterios 2.1.1.3 y 2.1.3.8).
 * Almacena de forma persistente los usuarios con contraseñas hasheadas (SHA-256 + Salt),
 * el control de intentos fallidos, estado de bloqueo de cuentas y la bitácora de auditoría ISO 27400.
 */
class AtmDatabaseHelper(context: Context) : SQLiteOpenHelper(context, DATABASE_NAME, null, DATABASE_VERSION) {

    companion object {
        const val DATABASE_NAME = "cajero_seguro_iot.db"
        const val DATABASE_VERSION = 1

        // Tabla Usuarios
        const val TABLE_USERS = "users"
        const val COL_ID = "id"
        const val COL_USERNAME = "username"
        const val COL_PASSWORD_HASH = "password_hash"
        const val COL_SALT = "salt"
        const val COL_ROLE = "role" // "ADMIN" o "USUARIO FINAL"
        const val COL_FAILED_ATTEMPTS = "failed_attempts"
        const val COL_IS_LOCKED = "is_locked"

        // Tabla Auditoría
        const val TABLE_AUDIT = "audit_logs"
        const val COL_AUDIT_ID = "id"
        const val COL_TIMESTAMP = "timestamp"
        const val COL_EVENT_TYPE = "event_type"
        const val COL_DETAILS = "details"
        const val COL_INTEGRITY_HASH = "integrity_hash"

        // Tabla Almacenamiento Temporal Offline (Criterios 3.1.1.4 y 3.1.2.7)
        const val TABLE_OFFLINE_BUFFER = "offline_sync_buffer"
        const val COL_OFFLINE_ID = "id"
        const val COL_OFFLINE_TIMESTAMP = "timestamp"
        const val COL_OFFLINE_TYPE = "event_type"
        const val COL_OFFLINE_PAYLOAD = "payload"
        const val COL_OFFLINE_SYNCED = "is_synced"

        private var instance: AtmDatabaseHelper? = null

        @Synchronized
        fun getInstance(context: Context): AtmDatabaseHelper {
            if (instance == null) {
                instance = AtmDatabaseHelper(context.applicationContext)
            }
            return instance!!
        }
    }

    sealed class AuthResult {
        data class Success(val username: String, val role: String) : AuthResult()
        data class InvalidPassword(val remainingAttempts: Int) : AuthResult()
        data class AccountLocked(val username: String, val message: String) : AuthResult()
        object UserNotFound : AuthResult()
        data class RoleMismatch(val requiredRole: String) : AuthResult()
    }

    override fun onCreate(db: SQLiteDatabase) {
        // Crear tabla de usuarios
        val createUsersTable = """
            CREATE TABLE $TABLE_USERS (
                $COL_ID INTEGER PRIMARY KEY AUTOINCREMENT,
                $COL_USERNAME TEXT UNIQUE NOT NULL,
                $COL_PASSWORD_HASH TEXT NOT NULL,
                $COL_SALT TEXT NOT NULL,
                $COL_ROLE TEXT NOT NULL,
                $COL_FAILED_ATTEMPTS INTEGER DEFAULT 0,
                $COL_IS_LOCKED INTEGER DEFAULT 0
            )
        """.trimIndent()
        db.execSQL(createUsersTable)

        // Crear tabla de bitácora de eventos
        val createAuditTable = """
            CREATE TABLE $TABLE_AUDIT (
                $COL_AUDIT_ID INTEGER PRIMARY KEY AUTOINCREMENT,
                $COL_TIMESTAMP TEXT NOT NULL,
                $COL_EVENT_TYPE TEXT NOT NULL,
                $COL_DETAILS TEXT NOT NULL,
                $COL_INTEGRITY_HASH TEXT NOT NULL
            )
        """.trimIndent()
        db.execSQL(createAuditTable)

        // Crear tabla de almacenamiento temporal para sincronización diferida (Criterios 3.1.1.4 y 3.1.2.7)
        val createOfflineTable = """
            CREATE TABLE IF NOT EXISTS $TABLE_OFFLINE_BUFFER (
                $COL_OFFLINE_ID INTEGER PRIMARY KEY AUTOINCREMENT,
                $COL_OFFLINE_TIMESTAMP TEXT NOT NULL,
                $COL_OFFLINE_TYPE TEXT NOT NULL,
                $COL_OFFLINE_PAYLOAD TEXT NOT NULL,
                $COL_OFFLINE_SYNCED INTEGER DEFAULT 0
            )
        """.trimIndent()
        db.execSQL(createOfflineTable)

        // Insertar usuarios iniciales por defecto (Requerimiento docente: ADMIN y USUARIO FINAL)
        insertInitialUser(db, "admin", "1234", "ADMIN")
        insertInitialUser(db, "sophia", "1234", "ADMIN")
        insertInitialUser(db, "ximena", "1234", "ADMIN")
        insertInitialUser(db, "usuario", "1234", "USUARIO FINAL")
        insertInitialUser(db, "cliente", "1234", "USUARIO FINAL")

        // Registrar evento inicial de creación de base de datos
        insertAuditInternal(
            db,
            "DB_INIT",
            "Base de datos SQLite inicializada con éxito y usuarios precargados."
        )
    }

    override fun onUpgrade(db: SQLiteDatabase, oldVersion: Int, newVersion: Int) {
        db.execSQL("DROP TABLE IF EXISTS $TABLE_USERS")
        db.execSQL("DROP TABLE IF EXISTS $TABLE_AUDIT")
        onCreate(db)
    }

    private fun insertInitialUser(db: SQLiteDatabase, username: String, pin: String, role: String) {
        val salt = "SALT_" + username.uppercase() + "_2026"
        val hash = hashWithSalt(pin, salt)
        val values = ContentValues().apply {
            put(COL_USERNAME, username.lowercase())
            put(COL_PASSWORD_HASH, hash)
            put(COL_SALT, salt)
            put(COL_ROLE, role)
            put(COL_FAILED_ATTEMPTS, 0)
            put(COL_IS_LOCKED, 0)
        }
        db.insert(TABLE_USERS, null, values)
    }

    fun hashWithSalt(pin: String, salt: String): String {
        val input = pin + salt
        val bytes = MessageDigest.getInstance("SHA-256").digest(input.toByteArray(Charsets.UTF_8))
        return bytes.joinToString("") { "%02x".format(it) }
    }

    /**
     * Valida credenciales contra SQLite aplicando límite de 3 intentos y bloqueo (Criterio 2.1.2.7).
     */
    fun authenticate(usernameInput: String, passwordInput: String, roleSelected: String): AuthResult {
        val db = writableDatabase
        val usernameNorm = usernameInput.trim().lowercase()
        val query = "SELECT * FROM $TABLE_USERS WHERE $COL_USERNAME = ?"
        val cursor = db.rawQuery(query, arrayOf(usernameNorm))

        if (!cursor.moveToFirst()) {
            cursor.close()
            insertAudit("LOGIN_FAIL_USER", "Intento de inicio de sesión con usuario inexistente: $usernameNorm")
            return AuthResult.UserNotFound
        }

        val storedHash = cursor.getString(cursor.getColumnIndexOrThrow(COL_PASSWORD_HASH))
        val salt = cursor.getString(cursor.getColumnIndexOrThrow(COL_SALT))
        val role = cursor.getString(cursor.getColumnIndexOrThrow(COL_ROLE))
        var failedAttempts = cursor.getInt(cursor.getColumnIndexOrThrow(COL_FAILED_ATTEMPTS))
        val isLocked = cursor.getInt(cursor.getColumnIndexOrThrow(COL_IS_LOCKED)) == 1

        cursor.close()

        // 1. Si la cuenta ya está bloqueada
        if (isLocked) {
            insertAudit("LOGIN_BLOCKED", "Intento de acceso a cuenta bloqueada: $usernameNorm")
            return AuthResult.AccountLocked(
                usernameNorm,
                "La cuenta '$usernameNorm' está BLOQUEADA por seguridad (3 intentos fallidos). Requiere desbloqueo administrativo."
            )
        }

        // 2. Si el rol no coincide con el asignado
        if (!role.equals(roleSelected, ignoreCase = true)) {
            insertAudit("ROLE_MISMATCH", "El usuario $usernameNorm intentó ingresar como $roleSelected siendo $role")
            return AuthResult.RoleMismatch("Este usuario está registrado con el rol: $role")
        }

        // 3. Verificar Hash SHA-256 + Salt
        val inputHash = hashWithSalt(passwordInput.trim(), salt)
        if (inputHash == storedHash) {
            // Éxito: reinicia contador de fallos
            val values = ContentValues().apply {
                put(COL_FAILED_ATTEMPTS, 0)
                put(COL_IS_LOCKED, 0)
            }
            db.update(TABLE_USERS, values, "$COL_USERNAME = ?", arrayOf(usernameNorm))
            insertAudit("LOGIN_SUCCESS", "Inicio de sesión exitoso: $usernameNorm ($role)")
            return AuthResult.Success(usernameNorm, role)
        } else {
            // Contraseña incorrecta: incrementar intentos fallidos
            failedAttempts++
            if (failedAttempts >= 3) {
                // Bloqueo inmediato al tercer intento
                val values = ContentValues().apply {
                    put(COL_FAILED_ATTEMPTS, failedAttempts)
                    put(COL_IS_LOCKED, 1)
                }
                db.update(TABLE_USERS, values, "$COL_USERNAME = ?", arrayOf(usernameNorm))
                insertAudit("ACCOUNT_LOCKED", "Cuenta $usernameNorm BLOQUEADA tras 3 intentos fallidos de login.")
                return AuthResult.AccountLocked(
                    usernameNorm,
                    "⚠️ Has superado el límite de 3 intentos fallidos. Tu cuenta ha sido BLOQUEADA. Solicita desbloqueo administrativo."
                )
            } else {
                val values = ContentValues().apply {
                    put(COL_FAILED_ATTEMPTS, failedAttempts)
                }
                db.update(TABLE_USERS, values, "$COL_USERNAME = ?", arrayOf(usernameNorm))
                val remaining = 3 - failedAttempts
                insertAudit("LOGIN_FAIL_PASS", "Contraseña errónea para $usernameNorm. Intento $failedAttempts/3")
                return AuthResult.InvalidPassword(remaining)
            }
        }
    }

    /**
     * Desbloqueo administrativo de una cuenta bloqueada (Requerimiento Criterio 2.1.2.7 y 2.1.3.10)
     */
    fun unlockAccountWithAdmin(targetUsername: String, adminUsername: String, adminPass: String): Pair<Boolean, String> {
        val db = writableDatabase
        val adminNorm = adminUsername.trim().lowercase()
        val targetNorm = targetUsername.trim().lowercase()

        // Verificar que quien desbloquea es ADMIN legítimo
        val queryAdmin = "SELECT * FROM $TABLE_USERS WHERE $COL_USERNAME = ? AND $COL_ROLE = 'ADMIN'"
        val cursor = db.rawQuery(queryAdmin, arrayOf(adminNorm))

        if (!cursor.moveToFirst()) {
            cursor.close()
            return Pair(false, "El usuario administrador indicado no existe o no tiene permisos ADMIN.")
        }

        val adminHash = cursor.getString(cursor.getColumnIndexOrThrow(COL_PASSWORD_HASH))
        val adminSalt = cursor.getString(cursor.getColumnIndexOrThrow(COL_SALT))
        cursor.close()

        val checkHash = hashWithSalt(adminPass.trim(), adminSalt)
        if (checkHash != adminHash) {
            insertAudit("ADMIN_AUTH_FAIL", "Fallo al validar credenciales de administrador para desbloquear a $targetNorm")
            return Pair(false, "Contraseña de administrador incorrecta.")
        }

        // Desbloquear al usuario destino
        val values = ContentValues().apply {
            put(COL_FAILED_ATTEMPTS, 0)
            put(COL_IS_LOCKED, 0)
        }
        val affected = db.update(TABLE_USERS, values, "$COL_USERNAME = ?", arrayOf(targetNorm))
        return if (affected > 0) {
            insertAudit("ADMIN_UNLOCK", "Cuenta $targetNorm desbloqueada exitosamente por el administrador $adminNorm.")
            Pair(true, "Cuenta '$targetNorm' desbloqueada exitosamente. Ahora puede iniciar sesión.")
        } else {
            Pair(false, "No se encontró el usuario a desbloquear ($targetNorm).")
        }
    }

    /**
     * Recuperación o cambio de contraseña autorizado por Administrador
     */
    fun recoverPasswordWithAdmin(targetUsername: String, newPin: String, adminUsername: String, adminPass: String): Pair<Boolean, String> {
        if (newPin.trim().length < 4) {
            return Pair(false, "La nueva contraseña debe tener al menos 4 caracteres.")
        }
        val (ok, msg) = unlockAccountWithAdmin(targetUsername, adminUsername, adminPass)
        if (!ok) return Pair(false, msg)

        val db = writableDatabase
        val targetNorm = targetUsername.trim().lowercase()
        val newSalt = "SALT_" + targetNorm.uppercase() + "_RECOVERED"
        val newHash = hashWithSalt(newPin.trim(), newSalt)

        val values = ContentValues().apply {
            put(COL_PASSWORD_HASH, newHash)
            put(COL_SALT, newSalt)
            put(COL_FAILED_ATTEMPTS, 0)
            put(COL_IS_LOCKED, 0)
        }
        db.update(TABLE_USERS, values, "$COL_USERNAME = ?", arrayOf(targetNorm))
        insertAudit("PASS_RECOVERED", "Contraseña restablecida para $targetNorm con autorización de $adminUsername.")
        return Pair(true, "Contraseña actualizada exitosamente. Nueva clave asignada para '$targetNorm'.")
    }

    fun isUserLocked(username: String): Boolean {
        val db = readableDatabase
        val cursor = db.rawQuery("SELECT $COL_IS_LOCKED FROM $TABLE_USERS WHERE $COL_USERNAME = ?", arrayOf(username.trim().lowercase()))
        var locked = false
        if (cursor.moveToFirst()) {
            locked = cursor.getInt(0) == 1
        }
        cursor.close()
        return locked
    }

    fun insertAudit(type: String, details: String) {
        val db = writableDatabase
        insertAuditInternal(db, type, details)
    }

    private fun insertAuditInternal(db: SQLiteDatabase, type: String, details: String) {
        val time = SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.getDefault()).format(Date())
        val hash = hashWithSalt("$time:$type:$details", "AUDIT_SALT").take(8).uppercase()
        val values = ContentValues().apply {
            put(COL_TIMESTAMP, time)
            put(COL_EVENT_TYPE, type)
            put(COL_DETAILS, details)
            put(COL_INTEGRITY_HASH, hash)
        }
        db.insert(TABLE_AUDIT, null, values)

        // Sincronizar también con la lista en memoria para la UI en vivo
        Iso27400SecurityManager.auditLogs.add(0, Iso27400SecurityManager.AuditLogEntry(time, type, details, hash))
        if (Iso27400SecurityManager.auditLogs.size > 50) {
            Iso27400SecurityManager.auditLogs.removeAt(Iso27400SecurityManager.auditLogs.lastIndex)
        }
    }

    fun getAuditLogsList(): List<Iso27400SecurityManager.AuditLogEntry> {
        val list = mutableListOf<Iso27400SecurityManager.AuditLogEntry>()
        val db = readableDatabase
        val cursor = db.rawQuery("SELECT * FROM $TABLE_AUDIT ORDER BY $COL_AUDIT_ID DESC LIMIT 50", null)
        while (cursor.moveToNext()) {
            list.add(
                Iso27400SecurityManager.AuditLogEntry(
                    timestamp = cursor.getString(cursor.getColumnIndexOrThrow(COL_TIMESTAMP)),
                    eventType = cursor.getString(cursor.getColumnIndexOrThrow(COL_EVENT_TYPE)),
                    details = cursor.getString(cursor.getColumnIndexOrThrow(COL_DETAILS)),
                    integrityHash = cursor.getString(cursor.getColumnIndexOrThrow(COL_INTEGRITY_HASH))
                )
            )
        }
        cursor.close()
        return list
    }

    /**
     * Almacenamiento temporal de datos (Offline Buffer) - Criterios 3.1.1.4 y 3.1.2.7.
     * Encola eventos cuando no hay conexión para sincronizarlos al restablecer el enlace.
     */
    fun bufferOfflineEvent(eventType: String, payload: String): Long {
        val db = writableDatabase
        val time = SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.getDefault()).format(Date())
        val values = ContentValues().apply {
            put(COL_OFFLINE_TIMESTAMP, time)
            put(COL_OFFLINE_TYPE, eventType)
            put(COL_OFFLINE_PAYLOAD, payload)
            put(COL_OFFLINE_SYNCED, 0)
        }
        val id = db.insert(TABLE_OFFLINE_BUFFER, null, values)
        insertAudit("OFFLINE_BUFFER", "Evento guardado en búfer local (ID: $id, Tipo: $eventType)")
        return id
    }

    fun getPendingOfflineEvents(): List<Triple<Int, String, String>> {
        val list = mutableListOf<Triple<Int, String, String>>()
        val db = readableDatabase
        val cursor = db.rawQuery("SELECT $COL_OFFLINE_ID, $COL_OFFLINE_TYPE, $COL_OFFLINE_PAYLOAD FROM $TABLE_OFFLINE_BUFFER WHERE $COL_OFFLINE_SYNCED = 0 ORDER BY $COL_OFFLINE_ID ASC", null)
        cursor.use {
            while (it.moveToNext()) {
                list.add(Triple(it.getInt(0), it.getString(1), it.getString(2)))
            }
        }
        return list
    }

    fun markEventsAsSynced(ids: List<Int>): Int {
        if (ids.isEmpty()) return 0
        val db = writableDatabase
        val values = ContentValues().apply {
            put(COL_OFFLINE_SYNCED, 1)
        }
        val placeholders = ids.joinToString(",") { "?" }
        val args = ids.map { it.toString() }.toTypedArray()
        val count = db.update(TABLE_OFFLINE_BUFFER, values, "$COL_OFFLINE_ID IN ($placeholders)", args)
        insertAudit("OFFLINE_SYNC", "$count evento(s) sincronizados con éxito hacia el dispositivo IoT / almacenamiento.")
        return count
    }

    fun getPendingOfflineCount(): Int {
        val db = readableDatabase
        val cursor = db.rawQuery("SELECT COUNT(*) FROM $TABLE_OFFLINE_BUFFER WHERE $COL_OFFLINE_SYNCED = 0", null)
        cursor.use {
            if (it.moveToFirst()) return it.getInt(0)
        }
        return 0
    }
}
