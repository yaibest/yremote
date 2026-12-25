// The Android app (docs/design/mobile.md): engine (the C library and its bridge), screen (the picture, a module that knows
// nothing of this app: ycode's phone app is to have it too), app; uitest drives the app from outside it. Versions in
// gradle/libs.versions.toml, their checksums in gradle/verification-metadata.xml.
//   tools/build-phone.sh android && (cd apps/android && ./gradlew :app:assembleDebug)
pluginManagement {
    repositories {
        google()
        mavenCentral()
        gradlePluginPortal()
    }
}
dependencyResolutionManagement {
    repositoriesMode.set(RepositoriesMode.FAIL_ON_PROJECT_REPOS)
    repositories {
        google()
        mavenCentral()
    }
}
rootProject.name = "yremote"
include(":engine", ":screen", ":app", ":uitest")
