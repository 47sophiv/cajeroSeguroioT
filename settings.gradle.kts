pluginManagement {
    repositories {
        google {
            content {
                includeGroupByRegex("com\\.android.*")
                includeGroupByRegex("com\\.google.*")
                includeGroupByRegex("androidx.*")
            }
        }
        mavenCentral()
        gradlePluginPortal()
    }
}
plugins {
    id("org.gradle.toolchains.foojay-resolver-convention") version "1.0.0"
}
dependencyResolutionManagement {
    repositoriesMode.set(RepositoriesMode.FAIL_ON_PROJECT_REPOS)
    repositories {
        google()
        mavenCentral()
    }
}

rootProject.name = "CajeroSeguroIoT"
include(":app")

// Redirigir directorio build fuera de OneDrive para evitar bloqueos de archivos en Windows
val localBuildRoot = java.io.File(System.getProperty("user.home"), ".android_builds/cajeroSeguroIoT")
gradle.beforeProject {
    val subDir = if (this == rootProject) "root" else name
    layout.buildDirectory.set(java.io.File(localBuildRoot, subDir))
}
