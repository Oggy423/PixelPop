import org.jetbrains.compose.desktop.application.dsl.TargetFormat

plugins {
    alias(libs.plugins.kotlinMultiplatform)
    alias(libs.plugins.androidApplication)
    alias(libs.plugins.composeMultiplatform)
    alias(libs.plugins.composeCompiler)
}

kotlin {
    androidTarget()
    jvm("desktop")

    sourceSets {
        commonMain.dependencies {
            implementation(compose.runtime)
            implementation(compose.foundation)
            implementation(compose.material3)
            implementation(compose.ui)
        }
        androidMain.dependencies {
            implementation(libs.androidx.activity.compose)
        }
        val desktopMain by getting {
            dependencies {
                implementation(compose.desktop.currentOs)
            }
        }
    }
}

android {
    namespace = "dev.pixelpop.app"
    compileSdk = 36

    defaultConfig {
        applicationId = "dev.pixelpop.app"
        minSdk = 24
        targetSdk = 36
    }
}

compose.desktop {
    application {
        mainClass = "dev.pixelpop.app.MainKt"
        nativeDistributions {
            targetFormats(TargetFormat.Msi)
            packageName = "PixelPop"
            packageVersion = "0.1.0"
            description = "PixelPop game library"
            vendor = "PixelPop contributors"
        }
    }
}
