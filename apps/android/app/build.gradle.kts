// The app: Kotlin and Compose for the screens and the system's interfaces only (docs/design/mobile.md).
plugins {
    alias(libs.plugins.android.application)
    alias(libs.plugins.kotlin.compose)
}

// tools/build-phone.sh android's
val engineOut = rootDir.resolve("../../build-phone/out/android")

// Release signing from the environment; none set, the release build is unsigned.
val keystore = System.getenv("YREMOTE_ANDROID_KEYSTORE")?.takeIf { it.isNotEmpty() }

android {
    namespace = "best.yai.yremote"
    compileSdk { version = release(37) { minorApiLevel = 1 } }
    ndkVersion = "28.2.13676358"

    defaultConfig {
        applicationId = "best.yai.yremote"
        minSdk = 26
        targetSdk = 36
        versionCode = 101
        versionName = "0.1.1"
        ndk { abiFilters += listOf("arm64-v8a", "x86_64") }
        externalNativeBuild { cmake { arguments += listOf("-DENGINE=${engineOut.absolutePath}", "-DCMAKE_BUILD_TYPE=RelWithDebInfo") } }
        buildConfigField("boolean", "LAB", "false")
    }
    externalNativeBuild { cmake { path = file("src/main/c/CMakeLists.txt") } }
    signingConfigs {
        if (keystore != null) create("release") {
            storeFile = file(keystore)
            storePassword = System.getenv("YREMOTE_ANDROID_KEYSTORE_PASSWORD")
            keyAlias = System.getenv("YREMOTE_ANDROID_KEY_ALIAS")
            keyPassword = System.getenv("YREMOTE_ANDROID_KEY_PASSWORD")
        }
    }
    buildTypes {
        debug { buildConfigField("boolean", "LAB", "true") }
        release {
            if (keystore != null) signingConfig = signingConfigs.getByName("release")
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"))
        }
        // the release as it is, for the tests and the measuring run: it takes their arguments (Auto.kt), and the debug key signs it
        create("lab") {
            initWith(getByName("release"))
            signingConfig = signingConfigs.getByName("debug")
            buildConfigField("boolean", "LAB", "true")
            matchingFallbacks += "release"
        }
    }
    buildFeatures {
        compose = true
        buildConfig = true
    }
    androidResources { localeFilters += listOf("en", "zh") }
    packaging { jniLibs { useLegacyPackaging = false } }
}

// (the licences' text, the whole project's, among the assets)
abstract class Licenses : DefaultTask() {
    @get:InputFile abstract val from: RegularFileProperty
    @get:OutputDirectory abstract val into: DirectoryProperty
    @TaskAction fun copy() { from.get().asFile.copyTo(into.get().asFile.resolve("THIRD-PARTY-LICENSES.txt"), true) }
}
val licenses = tasks.register<Licenses>("licenses") { from.set(rootDir.resolve("../../THIRD-PARTY-LICENSES.txt")) }
androidComponents { onVariants { it.sources.assets?.addGeneratedSourceDirectory(licenses, Licenses::into) } }

kotlin { jvmToolchain(21) }

dependencies {
    implementation(project(":yremote-screen"))
    implementation(project(":yremote-files"))
    implementation(platform(libs.compose.bom))
    implementation(libs.compose.ui)
    implementation(libs.compose.material3)
    implementation(libs.compose.icons)
    implementation(libs.core.ktx)
    implementation(libs.activity.compose)
    implementation(libs.lifecycle.runtime.compose)
    implementation(libs.termlib)
    implementation(libs.camera.camera2)
    implementation(libs.camera.lifecycle)
    implementation(libs.camera.view)
    implementation(libs.zxing.core)
}
