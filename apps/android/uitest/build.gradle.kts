// The app driven from outside it, a program of its own (it lives on while the app is put away): tools/lab/android-app.sh,
// android-away.sh.
plugins { alias(libs.plugins.android.test) }

android {
    namespace = "best.yai.yremote.uitest"
    compileSdk { version = release(37) { minorApiLevel = 1 } }
    targetProjectPath = ":app"
    experimentalProperties["android.experimental.self-instrumenting"] = true
    defaultConfig {
        minSdk = 26
        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"
    }
    buildTypes { create("lab") { signingConfig = signingConfigs.getByName("debug"); isDebuggable = true; matchingFallbacks += "release" } }
}

kotlin { jvmToolchain(21) }

dependencies {
    implementation(libs.androidx.test.ext)
    implementation(libs.androidx.test.runner)
    implementation(libs.uiautomator)
}
