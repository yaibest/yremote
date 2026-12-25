// The engine: libyremote's viewer (build-phone/out/android, from tools/build-phone.sh android), the bridge to it and the
// picture's painter (src/main/c), and Engine, the one object Kotlin reaches them by.
plugins { alias(libs.plugins.android.library) }

val engineOut = rootDir.resolve("../../build-phone/out/android")

android {
    namespace = "best.yai.yremote.engine"
    compileSdk { version = release(37) { minorApiLevel = 1 } }
    ndkVersion = "28.2.13676358"
    defaultConfig {
        minSdk = 26
        consumerProguardFiles("consumer-rules.pro")
        ndk { abiFilters += listOf("arm64-v8a", "x86_64") }
        externalNativeBuild { cmake { arguments += listOf("-DENGINE=${engineOut.absolutePath}", "-DCMAKE_BUILD_TYPE=RelWithDebInfo") } }
    }
    externalNativeBuild { cmake { path = file("src/main/c/CMakeLists.txt") } }
}

kotlin { jvmToolchain(21) }
